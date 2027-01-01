// SPDX-License-Identifier: BSD-2-Clause-Patent
// The battery of the tb321fu: PMIC_RTR_ADSP_APPS is shared with other devices. Handle only this
// tablet's battery and USB-online replies, one request in flight.
// From github.com/Nothing1024/y700-gen3-macos (package/Tb321fuBattery.cpp). Left out here: the charger details, which were made up.
// The one thing that is set is whether the battery charges (Tb321fuBatteryGet.h), for a charge limit and passthrough: both off until somebody
// chooses them (kern.tb321fu_charge_limit, kern.tb321fu_charge_bypass, System Settings by way of Tb321fuSmc.cpp). When: Tb321fuChargeLimit.h.
// That project pauses with number 0x18 of the group 0x31; this tablet's firmware does not pause with it but writes a limit into the power chip,
// where it stays, so it is not used here.
#include <IOKit/IOService.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/pwr_mgt/IOPM.h>
#include <IOKit/pwr_mgt/IOPMPowerSource.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <libkern/c++/OSMetaClass.h>
#include <kern/thread.h>
#include <mach/kmod.h>
#include <kern/clock.h>
#include <sys/sysctl.h>
#include <string.h>
extern "C" kmod_info_t g_kernel_kmod_info;
extern "C" int tb321fu_battery_centi;   // the battery's temperature in hundredths of a degree, 0 before the first reading
int tb321fu_battery_centi;
extern "C" void tb321fu_battery_static_init(void) __asm__("__GLOBAL__sub_I_Tb321fuBattery.cpp");
#include <pexpert/pexpert.h>
#include "ShengAdsp.h"
#include "Tb321fuBatteryGet.h"
#include "Tb321fuPower.h"
#include "Tb321fuChargeLimit.h"
#include "Tb321fuChargeWatch.h"
#include <IOKit/IOMessage.h>
#include <IOKit/IOKitKeysPrivate.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <kern/sched_prim.h>
extern "C" void tb321fu_smc_start(void);                                    // Tb321fuSmc.cpp
extern "C" void tb321fu_charge_macos_set(uint32_t percent,uint32_t flags);
extern "C" uint32_t tb321fu_charge_macos(void);
extern "C" bool tb321fu_battery_cable(void);

namespace {
struct Stats {
    int stage,percent,published;
    unsigned up,down,rounds,sent,accepted,timeout,errors,ignored,lost,late;
    Tb321fuBatteryReading last;
    unsigned samples,online,charging,full,cableChanges,statusChanges,failedPublications;
    unsigned temperatures;
    int32_t lowTemp,highTemp;
};
bool temperatureValid(const Tb321fuBatteryReading &r) {
    // Firmware and IOPM use hundredths of a degree. This is a telemetry
    // plausibility filter only, never a charging or thermal policy.
    return (r.valid&(1u<<TbTemperature)) && r.values[TbTemperature]>=-4000 &&
           r.values[TbTemperature]<=9000;
}
void observe(Stats &s,const Tb321fuBatteryReading &r,bool previous) {
    ++s.samples;
    if (r.values[TbOnline]) ++s.online;
    if (r.values[TbStatus]==1) ++s.charging;
    if (r.values[TbStatus]==4) ++s.full;
    if (previous) {
        if (r.values[TbOnline]!=s.last.values[TbOnline]) ++s.cableChanges;
        if (r.values[TbStatus]!=s.last.values[TbStatus]) ++s.statusChanges;
    }
    if (temperatureValid(r)) {
        const auto temp=r.values[TbTemperature];
        if (!s.temperatures || temp<s.lowTemp) s.lowTemp=temp;
        if (!s.temperatures || temp>s.highTemp) s.highTemp=temp;
        ++s.temperatures;
    }
}
Stats counts;
unsigned mode;
ShengAdspChannel *channel;
IOSimpleLock *guard;
unsigned generation,wanted;
bool linked;
int response;
int32_t answer;
void onState(void *,int up) {
    IOSimpleLockLock(guard);
    linked=up!=0;
    ++generation;
    if (linked) ++counts.up;
    else ++counts.down;
    wanted=TbFields;
    IOSimpleLockUnlock(guard);
}
// The type-C sockets (UCSI), on the same channel with another owner number. Only questions: what is plugged in. UCSI's own rules want
// its notices switched on before it answers and every answer acknowledged; nothing here changes power, roles or charging.
enum : uint32_t { UcsiOwner=32779u, UcsiRead=0x11u, UcsiWrite=0x12u, UcsiSpace=528u };
uint32_t ucsiNews=1;            // a notice that no question of ours caused
uint32_t ucsiSeen,ucsiBytes=48,ucsiWords[8];   // under guard: answers so far, the buffer's size; version, state, -, -, the message
void ucsiMessage(const uint8_t *message,uint32_t size) {
    const uint32_t what=tb321fu_battery_word(message+8);
    if (what==UcsiRead && (size==12+48+4 || size==12+UcsiSpace+4)) {
        ucsiBytes=size-16;
        for (unsigned i=0;i<8;++i) ucsiWords[i]=tb321fu_battery_word(message+12+4*i);
        ucsiSeen+=0x10000;
    } else if (what==UcsiWrite) ucsiSeen++;
    else if (what==0x13u) ucsiNews=1;
}
bool ucsiSend(uint32_t what,uint32_t control) {
    static uint8_t frame[12+UcsiSpace+4];
    memset(frame,0,sizeof frame);
    const uint32_t head[3]={UcsiOwner,1u,what};
    memcpy(frame,head,sizeof head);
    memcpy(frame+12+8,&control,sizeof control);
    IOSimpleLockLock(guard);
    const uint32_t before=ucsiSeen,size=what==UcsiRead?12:12+ucsiBytes+4;
    const bool up=linked;
    IOSimpleLockUnlock(guard);
    if (!up || sheng_adsp_send(channel,frame,size)) return false;
    for (unsigned i=0;i<100;++i) {
        IOSleep(5);
        IOSimpleLockLock(guard);
        const uint32_t now=ucsiSeen;
        IOSimpleLockUnlock(guard);
        if (what==UcsiRead ? now>>16!=before>>16 : (now&0xffff)!=(before&0xffff)) return true;
    }
    return false;
}
// One command and its acknowledgement. words: the first two of the answer, then the state word. -1 no answer, 0 refused, 1 answered
uint32_t ucsiState(void) {
    IOSimpleLockLock(guard);
    const uint32_t state=ucsiWords[1];
    IOSimpleLockUnlock(guard);
    return state;
}
void ucsiThanks(uint32_t state) {   // and for a change of a socket, when it told of one
    (void)ucsiSend(UcsiWrite,0x04u|1u<<17|((state>>1&0x7fu)?1u<<16:0));
}
// An acknowledgement that got lost, in a sleep for one, leaves the manager waiting for it: it takes no question then, and shows the old answer.
void ucsiOwed(void) {
    static uint32_t told;
    if (!(ucsiState()&1u<<31)) return;
    IOSleep(20);
    if (!ucsiSend(UcsiRead,0) || !(ucsiState()&1u<<31)) return;
    const uint32_t before=ucsiState();
    ucsiThanks(before);
    IOSleep(20);
    (void)ucsiSend(UcsiRead,0);
    if (told<8) {
        ++told;
        printf("tb321fu usb: type-C manager: an answer was never acknowledged, state %#x, now %#x\n",before,ucsiState());
    }
}
int ucsiAsk(uint32_t control,uint32_t words[3]) {
    if (!ucsiSend(UcsiRead,0)) return -1;
    ucsiOwed();
    if (!ucsiSend(UcsiWrite,control)) return -1;
    for (unsigned i=0;i<50;++i) {
        if (!ucsiSend(UcsiRead,0)) return -1;
        IOSimpleLockLock(guard);
        const uint32_t state=ucsiWords[1];
        words[0]=ucsiWords[4];words[1]=ucsiWords[5];words[2]=state;
        IOSimpleLockUnlock(guard);
        if (!(state&1u<<28) && (state&1u<<31)) {
            ucsiThanks(state);
            return state&(1u<<30|1u<<25)?0:1;
        }
        IOSleep(20);
    }
    return -1;
}

void onMessage(void *,const uint8_t *message,uint32_t size) {
    if (size>=12 && tb321fu_battery_word(message)==UcsiOwner) {
        IOSimpleLockLock(guard);
        ucsiMessage(message,size);
        IOSimpleLockUnlock(guard);
        return;
    }
    int32_t value=0;
    IOSimpleLockLock(guard);
    int result=tb321fu_battery_answer(&value,wanted,message,size);
    if (linked && result && !response) {
        answer=value;
        response=result;
        ++counts.accepted;
    } else ++counts.ignored;
    IOSimpleLockUnlock(guard);
}

// One message and its answer; the only place that sends to the charger's firmware. The battery's thread alone calls it.
enum { Gone=-2, Refused=-1, Silent=0, Answered=1 };
int exchange(const uint8_t (&frame)[TbMessage],unsigned epoch,unsigned index,int32_t *value) {
    if (!tb321fu_battery_may_send(frame,sizeof frame)) return Gone;
    IOSimpleLockLock(guard);
    if (generation!=epoch || !linked) {
        IOSimpleLockUnlock(guard);
        return Gone;
    }
    response=0;wanted=index;
    IOSimpleLockUnlock(guard);
    int rc=sheng_adsp_send(channel,frame,sizeof frame);
    if (rc) {
        IOSimpleLockLock(guard);
        ++counts.lost;wanted=TbFields;
        IOSimpleLockUnlock(guard);
        return Gone;
    }
    IOSimpleLockLock(guard);
    ++counts.sent;
    IOSimpleLockUnlock(guard);
    for (unsigned i=0;i<200;++i) {
        IOSleep(5);
        IOSimpleLockLock(guard);
        if (!linked || generation!=epoch || response || i==199) {
            int result=Gone;
            wanted=TbFields;
            if (!linked || generation!=epoch) ++counts.late;
            else if (response==1) {*value=answer;result=Answered;}
            else if (response<0) {++counts.errors;result=Refused;}
            else {++counts.timeout;result=Silent;}
            IOSimpleLockUnlock(guard);
            return result;
        }
        IOSimpleLockUnlock(guard);
    }
    return Gone;
}
bool query(Tb321fuBatteryReading &reading,unsigned epoch,unsigned index) {
    uint8_t frame[TbMessage];
    int32_t value=0;
    if (tb321fu_battery_get(frame,index)!=sizeof frame) return false;
    const int result=exchange(frame,epoch,index,&value);
    if (result==Answered) {reading.values[index]=value;reading.valid|=1u<<index;}
    return result!=Gone;
}

} // namespace

// macOS 27.3 powerd polls AppleSmartBatteryPack -> AppleSmartBatteryBank every 250 ms
// while a bank child is absent (_readPackAndBankBatteryData). Publish a single-bank pack.
class AppleSmartBatteryPack : public IOService {
    OSDeclareDefaultStructors(AppleSmartBatteryPack)
};
OSDefineMetaClassAndStructors(AppleSmartBatteryPack, IOService)

class AppleSmartBatteryBank : public IOService {
    OSDeclareDefaultStructors(AppleSmartBatteryBank)
};
OSDefineMetaClassAndStructors(AppleSmartBatteryBank, IOService)

// The factory data of a Mac. This tablet has none, but libMobileGestalt waits 5 s for the service in every process that asks for a serial number or the
// like: AirDrop's, Bluetooth's, Control Center's. An empty one answers at once that there is nothing.
class AppleDiagnosticDataAccessReadOnly : public IOService {
    OSDeclareDefaultStructors(AppleDiagnosticDataAccessReadOnly)
};
OSDefineMetaClassAndStructors(AppleDiagnosticDataAccessReadOnly, IOService)

class Tb321fuBattery final : public IOPMPowerSource {
    OSDeclareDefaultStructors(Tb321fuBattery)
    bool registrationRequested=false,reasons=false;
    AppleSmartBatteryPack *pack=nullptr;
    AppleSmartBatteryBank *bank=nullptr;
    void updatePackAndBank(const Tb321fuBatteryReading &r,unsigned percent,unsigned mv,
                           uint32_t designMah,uint32_t fullMah,uint32_t rawCurMah,
                           int ma,bool full) {
        OSDictionary *bd=OSDictionary::withCapacity(16);
        if (!bd) return;
        auto setU32=[&](const char *k,uint32_t v){
            if (OSNumber *n=OSNumber::withNumber(v,32)){bd->setObject(k,n);n->release();}
        };
        auto setI64=[&](const char *k,int64_t v){
            if (OSNumber *n=OSNumber::withNumber(static_cast<uint64_t>(v),64)){bd->setObject(k,n);n->release();}
        };
        const int64_t dK=temperatureValid(r)?static_cast<int64_t>((r.values[TbTemperature]+27315)/10):3000;
        setI64("Temperature",dK);
        setI64("VirtualTemperature",dK);
        setU32("Voltage",mv);
        setU32("StateOfCharge",percent);
        setU32("DesignCapacity",designMah);
        setU32("FullChargeCapacity",fullMah);
        setU32("MaxCapacity",fullMah);
        setU32("RemainingCapacity",rawCurMah);
        setU32("NominalChargeCapacity",fullMah);
        setU32("AppleRawCurrentCapacity",rawCurMah);
        setU32("AppleRawMaxCapacity",fullMah);
        setU32("AvgTimeToEmpty",65535u);
        setI64("AverageCurrent",ma);
        setI64("InstantAmperage",ma);
        setU32("FullyCharged",full?1u:0u);
        if ((r.valid&(1u<<TbCycleCount)) && r.values[TbCycleCount]>=0)
            setU32("CycleCount",static_cast<uint32_t>(r.values[TbCycleCount]));
        if (OSString *sn=OSString::withCString("TB321FU-PACK0")) {
            bd->setObject("Serial",sn);
            setProperty("Serial",sn);
            sn->release();
        }
        setProperty("BatteryData",bd);
        setProperty("built-in",kOSBooleanTrue);
        setProperty("TelemetryValid",kOSBooleanTrue);
        setProperty("DeviceName","tb321fu-battmgr");
        setProperty("Manufacturer","Lenovo");
        if (pack && bank) {
            pack->setProperty("BatteryData",bd);
            bank->setProperty("BatteryData",bd);
        } else {
            AppleSmartBatteryPack *p=OSTypeAlloc(AppleSmartBatteryPack);
            AppleSmartBatteryBank *b=OSTypeAlloc(AppleSmartBatteryBank);
            if (p && p->init() && b && b->init() &&
                p->setProperty("ID",static_cast<uint64_t>(0),32) &&
                p->setProperty("BankCount",static_cast<uint64_t>(1),32) &&
                p->setProperty("BatteryData",bd) &&
                // The gauge itself gives NominalChargeCapacity: macOS takes the health from it instead of learning one of its own.
                p->setProperty("FeatureFlags",static_cast<uint64_t>(0x400),32) &&
                b->setProperty("ID",static_cast<uint64_t>(0),32) &&
                b->setProperty("BatteryData",bd) &&
                p->attach(this)) {
                if (b->attach(p)) {
                    pack=p;
                    bank=b;
                    pack->registerService(kIOServiceSynchronous);
                    bank->registerService(kIOServiceSynchronous);
                } else {
                    p->detach(this);
                    OSSafeReleaseNULL(b);
                    OSSafeReleaseNULL(p);
                }
            } else {
                OSSafeReleaseNULL(b);
                OSSafeReleaseNULL(p);
            }
        }
        bd->release();
    }
public:
    void free() override {
        OSSafeReleaseNULL(bank);
        OSSafeReleaseNULL(pack);
        IOPMPowerSource::free();
    }
private:

    bool matches(const char *key,unsigned value) {
        auto *n=OSDynamicCast(OSNumber,getProperty(key));
        return n && n->unsigned32BitValue()==value;
    }
    bool temperature(const Tb321fuBatteryReading &r) {
        if (!temperatureValid(r)) {
            // Do not leave a previous reading visible when a GET was lost.
            if (properties->getObject(kIOPMPSBatteryTemperatureKey) ||
                getProperty(kIOPMPSBatteryTemperatureKey)) {
                properties->removeObject(kIOPMPSBatteryTemperatureKey);
                removeProperty(kIOPMPSBatteryTemperatureKey);
                settingsChangedSinceUpdate=true;
            }
            return true;
        }
        const auto *key=OSSymbol::withCString(kIOPMPSBatteryTemperatureKey);
        // macOS powerd / System Settings expects deci-Kelvin (centi-C + 27315) / 10.
        const uint32_t tempVal=static_cast<uint32_t>((r.values[TbTemperature]+27315)/10);
        auto *n=OSNumber::withNumber(tempVal,32);
        const bool ok=key && n;
        if (ok) setPSProperty(key,n);
        if (n) n->release();
        if (key) key->release();
        return ok;
    }
public:
    // Why macOS sees a cable and no charging. Nothing is said about it before the limit or passthrough was used for the first time.
    void chargerData(tb321fu_charge::Hold hold) {
        if (hold!=tb321fu_charge::kCharge) reasons=true;
        if (!reasons) return;
        OSDictionary *d=OSDictionary::withCapacity(1);
        OSNumber *n=OSNumber::withNumber(static_cast<uint64_t>(hold==tb321fu_charge::kLimit?tb321fu_charge::kReasonLimit:0),64);
        const OSSymbol *key=OSSymbol::withCString("ChargerData");
        if (d && n && key && d->setObject("NotChargingReason",n)) setPSProperty(key,d);
        OSSafeReleaseNULL(key);
        OSSafeReleaseNULL(n);
        OSSafeReleaseNULL(d);
    }
    bool publish(const Tb321fuBatteryReading &r,unsigned percent,tb321fu_charge::Hold hold) {
        const bool online=r.values[TbOnline]==1;
        const bool charging=r.values[TbStatus]==1;
        const bool full=r.values[TbStatus]==4;
        const unsigned mv=static_cast<unsigned>(r.values[TbVoltage]/1000);
        setBatteryInstalled(r.values[TbPresent]==1);
        setExternalConnected(online);
        setIsCharging(charging);
        setCurrentCapacity(percent);
        setMaxCapacity(100);
        setVoltage(mv);
        setTimeRemaining(0xffff);
        setExternalChargeCapable(online);
        setProperty("AppleRawExternalConnected",online?kOSBooleanTrue:kOSBooleanFalse);
        const uint32_t designMah=((r.valid&(1u<<TbDesignCap)) && r.values[TbDesignCap]>1000000)
            ? static_cast<uint32_t>(r.values[TbDesignCap]/1000) : 6550u;
        const uint32_t fullMah=((r.valid&(1u<<TbFullCap)) && r.values[TbFullCap]>1000000)
            ? static_cast<uint32_t>(r.values[TbFullCap]/1000) : designMah;
        const uint32_t rawCurMah=(fullMah*percent)/100u;
        setProperty("DesignCapacity",designMah,32);
        if ((r.valid&(1u<<TbCycleCount)) && r.values[TbCycleCount]>=0)
            setCycleCount(static_cast<unsigned>(r.values[TbCycleCount]));
        int ma=0;
        if (r.valid&(1u<<TbCurrent)) {
            ma=-static_cast<int>(r.values[TbCurrent]/1000);   // the gauge: positive leaves the battery; macOS: negative does
            setAmperage(ma);
            setProperty("InstantAmperage",static_cast<uint64_t>(static_cast<int64_t>(ma)),64);
        }
        setProperty("AppleRawCurrentCapacity",rawCurMah,32);
        setProperty("AppleRawMaxCapacity",fullMah,32);
        setProperty("NominalChargeCapacity",fullMah,32);
        updatePackAndBank(r,percent,mv,designMah,fullMah,rawCurMah,ma,full);
        setAdapterInfo(online?1:0);
        chargerData(online?hold:tb321fu_charge::kCharge);
        const OSSymbol *key=OSSymbol::withCString(kIOPMFullyChargedKey);
        if (!key) return false;
        setPSProperty(key,full?kOSBooleanTrue:kOSBooleanFalse);
        key->release();
        if (!temperature(r)) return false;
        updateStatus();
        // Check the registry that clients read. Force a fresh copy next poll
        // after a failed update even if no input values change in between.
        if (!matches(kIOPMPSCurrentCapacityKey,percent) || !matches(kIOPMPSMaxCapacityKey,100) ||
            !matches(kIOPMPSVoltageKey,mv) ||
            getProperty(kIOPMPSBatteryInstalledKey)!=kOSBooleanTrue ||
            getProperty(kIOPMPSExternalConnectedKey)!=(online?kOSBooleanTrue:kOSBooleanFalse) ||
            getProperty(kIOPMPSIsChargingKey)!=(charging?kOSBooleanTrue:kOSBooleanFalse) ||
            getProperty(kIOPMFullyChargedKey)!=(full?kOSBooleanTrue:kOSBooleanFalse) ||
            (temperatureValid(r) ? !matches(kIOPMPSBatteryTemperatureKey,
                                            static_cast<uint32_t>((r.values[TbTemperature]+27315)/10))
                                 : getProperty(kIOPMPSBatteryTemperatureKey)!=nullptr)) {
            settingsChangedSinceUpdate=true;
            return false;
        }
        if (!registrationRequested) {
            registerService(kIOServiceSynchronous);
            registrationRequested=true;
        }
        return (getState()&kIOServiceRegisteredState)!=0;
    }
};
OSDefineMetaClassAndStructors(Tb321fuBattery,IOPMPowerSource)

namespace {
// kern.tb321fu_power: what the port takes in and the battery gives or gets. Reading it makes the readings come each second for the next minute.
volatile uint64_t gAsked;
uint64_t continuousMs() {
    uint64_t ns=0;
    absolutetime_to_nanoseconds(mach_continuous_time(),&ns);
    return ns/NSEC_PER_MSEC;
}
int powerSysctl(struct sysctl_oid *,void *,int,struct sysctl_req *request) {
    __atomic_store_n(&gAsked,continuousMs()+1,__ATOMIC_RELAXED);
    IOSimpleLockLock(guard);
    const Stats s=counts;
    IOSimpleLockUnlock(guard);
    const auto *v=s.last.values;
    const int64_t in=int64_t(v[TbUsbVoltage]/1000)*(v[TbUsbCurrent]/1000)/1000,out=int64_t(v[TbVoltage]/1000)*(v[TbCurrent]/1000)/1000;   // the gauge counts what leaves the battery as positive
    char text[256];
    snprintf(text,sizeof text,"round %u, port %d mV %d mA %lld mW, battery %d mV %d mA %lld mW out, sum %lld mW, charge %d uAh, %d per 10000, online %d, valid %x",
             s.rounds,v[TbUsbVoltage]/1000,v[TbUsbCurrent]/1000,in,v[TbVoltage]/1000,v[TbCurrent]/1000,out,in+out,v[TbChargeCounter],v[TbCapacity],v[TbOnline],s.last.valid);
    return SYSCTL_OUT(request,text,strlen(text)+1);
}
struct sysctl_oid gPowerOid;
void powerPublish() {
    gPowerOid.oid_parent=&sysctl__kern_children;
    gPowerOid.oid_number=OID_AUTO;
    gPowerOid.oid_kind=int(CTLTYPE_STRING|CTLFLAG_RD|CTLFLAG_LOCKED|CTLFLAG_OID2);
    gPowerOid.oid_name="tb321fu_power";
    gPowerOid.oid_handler=powerSysctl;
    gPowerOid.oid_fmt="A";
    gPowerOid.oid_descr="power taken in and given out just now";
    gPowerOid.oid_version=SYSCTL_OID_VERSION;
    sysctl_register_oid(&gPowerOid);
}
// ---- The charge limit and passthrough ----
// The battery's thread decides and sends; everybody else leaves a wish and wakes it.
volatile uint32_t gOwnLimit,gMacLimit,gBypass,gKeepAsleep=1; // gMacLimit: percent, flags << 8, as macOS wrote it last
volatile uint32_t gNews,gGoing,gGoingDone;                   // gGoing: tb321fu_charge::Going; gGoingDone: the thread has done what that needs
volatile uint64_t gGoingSince;
volatile uint32_t gOwed;                                      // a pause was sent and may be in force
bool gNotices;                                                // sleep and restart are told: before that nothing is paused
tb321fu_charge::Rules gRules;
tb321fu_charge::Switch gSwitch;
volatile uint32_t gWatching=tb321fu_charge::kLooks;       // tb321fu_charge::Way; the boot argument tb-charge-watch=0 leaves a limit not reached yet alone in a sleep
volatile uint32_t gScreen;                                    // the screen came on again
tb321fu_charge::Watch gWatch;
tb321fu_charge::Level gLevel;
struct {tb321fu_charge::Hold hold;tb321fu_charge::Switch is;int applied;unsigned blind;} gShown;   // under guard, for the report
struct {tb321fu_charge::Plan plan;unsigned sleeps,looks,words;int64_t learned;} gPlanned;   // the same

void chargeNews() {
    __atomic_store_n(&gNews,1u,__ATOMIC_SEQ_CST);
    thread_wakeup((event_t)&gNews);
}
void chargeRest(unsigned ms) {
    assert_wait_timeout((event_t)&gNews,THREAD_UNINT,ms,NSEC_PER_MSEC);
    if (__atomic_load_n(&gNews,__ATOMIC_SEQ_CST)) clear_wait(current_thread(),THREAD_AWAKENED);
    thread_block(THREAD_CONTINUE_NULL);
}
uint64_t uptimeMs() {
    uint64_t ns=0;
    absolutetime_to_nanoseconds(mach_absolute_time(),&ns);
    return ns/NSEC_PER_MSEC;
}
tb321fu_charge::Wishes chargeWishes() {
    if (!gNotices) return {};
    return {__atomic_load_n(&gOwnLimit,__ATOMIC_RELAXED),__atomic_load_n(&gMacLimit,__ATOMIC_RELAXED)&0xffu,
            __atomic_load_n(&gBypass,__ATOMIC_RELAXED)!=0,__atomic_load_n(&gKeepAsleep,__ATOMIC_RELAXED)!=0};
}
// Whether the next sleep has to be watched: then macOS waits for the battery's thread.
bool chargeWatched() {
    const tb321fu_charge::Wishes w=chargeWishes();
    return __atomic_load_n(&gWatching,__ATOMIC_RELAXED) && w.keepAsleep && tb321fu_charge::inForce(w);
}
int chargeApplied(unsigned epoch) {
    uint8_t frame[TbMessage];
    int32_t value=0;
    if (tb321fu_battery_ask(frame,TbChargeState,0)!=sizeof frame) return -1;
    return exchange(frame,epoch,TbChargeState,&value)==Answered && (value==0 || value==1)?value:-1;
}
void chargeSay(tb321fu_charge::Switch::Say say,int percent) {
    using tb321fu_charge::Switch;
    static bool charged;                                      // the first "charging" is the start's own, nobody needs to read it
    const char *why=gRules.hold()==tb321fu_charge::kLimit?"limit":"passthrough";
    if (say==Switch::kSayPaused) printf("tb321fu battery: charge paused at %d %%, %s\n",percent,why);
    if (say==Switch::kSayCharging && charged) printf("tb321fu battery: charge resumed at %d %%\n",percent);
    if (say==Switch::kSayGaveUp)
        printf("tb321fu battery: charge: the firmware does not %s: sent %u, acknowledged %u, refused %u, lost %u\n",gSwitch.pause?"pause":"resume",
               gSwitch.sent,gSwitch.acknowledged,gSwitch.refused,gSwitch.lost);
    if (say==Switch::kSayPaused || say==Switch::kSayCharging) charged=true;
}
// Sends what is due. true: something was sent.
bool chargeSend(unsigned epoch,int percent,uint64_t now) {
    const int value=gSwitch.due(now);
    uint8_t frame[TbMessage];
    int32_t echo=0;
    if (value<0 || tb321fu_battery_ask(frame,TbChargeSwitch,static_cast<uint32_t>(value))!=sizeof frame) return false;
    gSwitch.sending(value);
    if (gSwitch.mayPause) __atomic_store_n(&gOwed,1u,__ATOMIC_SEQ_CST);   // before it is on its way
    const int result=exchange(frame,epoch,TbChargeSwitch,&echo);
    chargeSay(gSwitch.answered(value,result==Gone?0:result,continuousMs()),percent);
    return true;
}
void chargeShow(int applied) {
    IOSimpleLockLock(guard);
    gShown={gRules.hold(),gSwitch,applied,gRules.blind};
    IOSimpleLockUnlock(guard);
    __atomic_store_n(&gOwed,gSwitch.mayPause?1u:0u,__ATOMIC_SEQ_CST);
}
tb321fu_charge::Hold chargeRound(const Tb321fuBatteryReading &r,int percent,unsigned epoch) {
    static bool cable;
    static int applied=-1;
    __atomic_store_n(&gNews,0u,__ATOMIC_SEQ_CST);
    // A sleep that was called off without a word: 90 s of running time are longer than any way into one.
    if (__atomic_load_n(&gGoing,__ATOMIC_SEQ_CST)==tb321fu_charge::kSleeps && uptimeMs()-__atomic_load_n(&gGoingSince,__ATOMIC_RELAXED)>90000)
        __atomic_store_n(&gGoing,uint32_t(tb321fu_charge::kStays),__ATOMIC_SEQ_CST);
    const bool online=percent>=0 && r.values[TbOnline]==1;
    if (percent>=0 && online!=cable) {cable=online;gSwitch.news();}
    const auto *v=r.values;
    gLevel={percent>=0,online,v[TbCapacity],v[TbChargeCounter],r.valid&(1u<<TbFullCap)?v[TbFullCap]:0,r.valid&(1u<<TbCurrent)?v[TbCurrent]:0,continuousMs()};
    if (r.valid&(1u<<TbChargeCounter)) gWatch.read(gLevel,tb321fu_sleep_count());
    const tb321fu_charge::Seen seen={percent>=0,online,percent};
    const tb321fu_charge::Hold hold=gRules.decide(chargeWishes(),seen,static_cast<tb321fu_charge::Going>(__atomic_load_n(&gGoing,__ATOMIC_SEQ_CST)));
    gSwitch.want(hold!=tb321fu_charge::kCharge);
    if (!chargeSend(epoch,percent,continuousMs()) && gSwitch.curious()) {   // right after a change it still says the old state
        applied=chargeApplied(epoch);
        chargeSay(gSwitch.applied(applied,online,continuousMs()),percent);
    }
    if (!gSwitch.curious()) applied=-1;
    chargeShow(applied);
    return gSwitch.have==tb321fu_charge::Switch::kPaused?hold:tb321fu_charge::kCharge;
}
// Into a sleep a pause goes along unless the rules say no; before a restart charging is on again first, also until the firmware has done it, for whatever starts next.
void chargeGoing(unsigned epoch) {
    const auto going=static_cast<tb321fu_charge::Going>(__atomic_load_n(&gGoing,__ATOMIC_SEQ_CST));
    if (going==tb321fu_charge::kStays || __atomic_load_n(&gGoingDone,__ATOMIC_SEQ_CST)) return;
    const tb321fu_charge::Wishes wishes=chargeWishes();
    const uint32_t way=__atomic_load_n(&gWatching,__ATOMIC_RELAXED);
    tb321fu_charge::Hold hold=gRules.decide(wishes,{},going);
    tb321fu_charge::Plan plan={};
    if (going==tb321fu_charge::kSleeps) {
        plan=gWatch.plan(way,wishes,hold,gLevel,continuousMs());
        if (plan.rest && hold==tb321fu_charge::kCharge) hold=gRules.rest(tb321fu_charge::inForce(wishes));
    }
    gSwitch.want(hold!=tb321fu_charge::kCharge);
    if (way && gSwitch.pause && !gSwitch.right()) {          // it begins here, or was not confirmed yet since the wake
        gSwitch.news();
        for (unsigned n=0;n<3 && !gSwitch.right();++n) {
            gSwitch.next=0;
            (void)chargeSend(epoch,gRules.last,continuousMs());
        }
        chargeShow(-1);
    }
    if (gSwitch.pause && gSwitch.have==tb321fu_charge::Switch::kPaused) printf("tb321fu battery: charge stays paused in the sleep, %d %%\n",gRules.last);
    if (!gSwitch.pause && gSwitch.mayPause) {
        gSwitch.news();
        for (unsigned n=0;n<3 && !gSwitch.right();++n) {
            gSwitch.next=0;
            (void)chargeSend(epoch,counts.percent,continuousMs());
        }
        int applied=-1;
        for (unsigned n=0;going==tb321fu_charge::kEnds && n<20 && applied!=1;++n) {IOSleep(200);applied=chargeApplied(epoch);}
        printf("tb321fu battery: charge before %s: %s%s\n",going==tb321fu_charge::kEnds?"the end":"a sleep",
               gSwitch.right()?"on":"NOT confirmed",applied==1?", done by the firmware":"");
        chargeShow(applied);
    }
    if (way && going==tb321fu_charge::kSleeps) {
        if (gSwitch.mayPause && !gSwitch.right() && gWatch.early<gWatch.kEarly && !(plan.look && plan.look<gWatch.gap())) plan.look=gWatch.gap();   // not confirmed: see to it soon
        if (plan.look || plan.word || plan.rest)
            printf("tb321fu battery: charge asleep: %d per 10000, cable %d, %s, next look %s%u s%s\n",gLevel.level,gLevel.online,plan.rest?"rests":"goes on",
                   plan.look?"in ":"never, ",plan.look,plan.word?", or when its processor calls":"");
        IOSimpleLockLock(guard);
        gPlanned={plan,gPlanned.sleeps+1,gWatch.looks,gWatch.words,gWatch.learned};
        IOSimpleLockUnlock(guard);
    }
    if (__atomic_load_n(&gGoing,__ATOMIC_SEQ_CST)==uint32_t(going)) {
        tb321fu_sleep_look(plan.look,plan.word);
        __atomic_store_n(&gGoingDone,1u,__ATOMIC_SEQ_CST);
    }   // else there is more to do
}
bool chargeUrgent() {
    return __atomic_load_n(&gGoing,__ATOMIC_SEQ_CST)!=tb321fu_charge::kStays && !__atomic_load_n(&gGoingDone,__ATOMIC_SEQ_CST);
}
void chargeTell(tb321fu_charge::Going going,unsigned wait) {
    __atomic_store_n(&gGoingSince,uptimeMs(),__ATOMIC_RELAXED);
    __atomic_store_n(&gGoingDone,0u,__ATOMIC_SEQ_CST);
    // Until the thread has said it better, or should it not come to that: a look in half an hour while the charger is in.
    if (going!=tb321fu_charge::kStays) tb321fu_sleep_look(going==tb321fu_charge::kSleeps && chargeWatched() && tb321fu_battery_cable()?1800:0,false);
    __atomic_store_n(&gGoing,uint32_t(going),__ATOMIC_SEQ_CST);
    chargeNews();
    if (going==tb321fu_charge::kStays) return;
    const bool owed=__atomic_load_n(&gOwed,__ATOMIC_SEQ_CST)!=0 || (going==tb321fu_charge::kSleeps && chargeWatched());   // else nobody waits
    for (unsigned ms=0;owed && ms<wait && !__atomic_load_n(&gGoingDone,__ATOMIC_SEQ_CST);ms+=10) IOSleep(10);
}
volatile uint32_t gWoken;
IOReturn chargeNotice(void *,void *,natural_t message,IOService *,void *argument,vm_size_t) {
    if (message==kIOMessageSystemWillPowerOff || message==kIOMessageSystemWillRestart) {
        chargeTell(tb321fu_charge::kEnds,8000);
        return kIOReturnSuccess;
    }
    if (message!=kIOMessageSystemCapabilityChange || !argument) return kIOReturnUnsupported;
    auto *change=static_cast<IOPMSystemCapabilityChangeParameters *>(argument);
    const bool from=change->fromCapabilities&kIOPMSystemCapabilityCPU,to=change->toCapabilities&kIOPMSystemCapabilityCPU;
    if ((change->changeFlags&kIOPMSystemCapabilityWillChange) && from && !to) chargeTell(tb321fu_charge::kSleeps,3500);
    if ((change->changeFlags&kIOPMSystemCapabilityDidChange) && !from && to) {
        __atomic_store_n(&gWoken,1u,__ATOMIC_SEQ_CST);
        chargeTell(tb321fu_charge::kStays,0);
    }
    if ((change->changeFlags&kIOPMSystemCapabilityDidChange) && !(change->fromCapabilities&kIOPMSystemCapabilityGraphics) &&
        (change->toCapabilities&kIOPMSystemCapabilityGraphics)) __atomic_store_n(&gScreen,1u,__ATOMIC_SEQ_CST);
    change->maxWaitForReply=0;
    return kIOReturnSuccess;
}

int chargeSet(volatile uint32_t *setting,int value) {
    if (value<0 || (setting==&gOwnLimit?!tb321fu_charge::validOwn(static_cast<uint32_t>(value)):setting==&gWatching?!tb321fu_charge::validWay(static_cast<uint32_t>(value)):value>1)) return EINVAL;
    __atomic_store_n(setting,static_cast<uint32_t>(value),__ATOMIC_RELAXED);
    printf("tb321fu battery: charge %s set to %d\n",setting==&gOwnLimit?"limit":setting==&gBypass?"passthrough":setting==&gWatching?"watch in a sleep":"pause in a sleep",value);
    chargeNews();
    return 0;
}
// Root, or whoever is logged in at the screen: these switches only let charging rest, and the rules above end that. CTLFLAG_ANYBODY leaves it to this.
bool chargeMayWrite() {
    return IOUserClient::clientHasPrivilege(current_task(),kIOClientPrivilegeAdministrator)==kIOReturnSuccess ||
           IOUserClient::clientHasPrivilege(current_task(),kIOClientPrivilegeConsoleUser)==kIOReturnSuccess;
}
int chargeSysctl(struct sysctl_oid *,void *what,int,struct sysctl_req *request) {
    auto *setting=static_cast<volatile uint32_t *>(what);
    int value=static_cast<int>(__atomic_load_n(setting,__ATOMIC_RELAXED)),changed=0;
    if (request->newptr && !chargeMayWrite()) return EPERM;
    const int error=sysctl_io_number(request,value,sizeof value,&value,&changed);
    return error || !changed?error:chargeSet(setting,value);
}
int chargeStateSysctl(struct sysctl_oid *,void *,int,struct sysctl_req *request) {
    static const char *const holds[]={"no","limit","passthrough"},*const known[]={"unknown","charging","paused"};
    IOSimpleLockLock(guard);
    const auto s=gShown;
    const auto p=gPlanned;
    const Tb321fuBatteryReading r=counts.last;
    const int percent=counts.percent;
    IOSimpleLockUnlock(guard);
    const uint32_t own=gOwnLimit,mac=gMacLimit;
    char text[600];
    snprintf(text,sizeof text,"limit %u (own %u, macOS %u flags %#x), passthrough %u, keep asleep %u; hold %s, confirmed %s, firmware %s%s%s; sent %u acknowledged %u "
             "refused %u lost %u; %d %%, status %d, online %d, battery %d mA out, port %d mV %d mA, %d cC; "
             "watch %u: sleeps %u, the last %s, look after %u s, word %d; since the screen was on %u looks %u words, %d mA learned",
             tb321fu_charge::inForce({own,mac&0xffu,false,false}),own,mac&0xffu,mac>>8,gBypass,gKeepAsleep,holds[s.hold],known[s.is.have],
             s.applied<0?"not asked":s.applied?"charging":"paused",s.is.gaveUp?", GAVE UP":"",s.blind?", no reading":"",
             s.is.sent,s.is.acknowledged,s.is.refused,s.is.lost,percent,r.values[TbStatus],r.values[TbOnline],r.values[TbCurrent]/1000,
             r.values[TbUsbVoltage]/1000,r.values[TbUsbCurrent]/1000,r.values[TbTemperature],
             gWatching,p.sleeps,p.plan.rest?"rested":"charged",p.plan.look,p.plan.word,p.looks,p.words,static_cast<int>(p.learned/1000));
    return SYSCTL_OUT(request,text,strlen(text)+1);
}
void chargePublish() {
    static struct sysctl_oid oids[5];
    static const struct {const char *name;volatile uint32_t *value;const char *text;} all[5]={
        {"tb321fu_charge_limit",&gOwnLimit,"charging stops at this percentage, 50 to 95; 0 off"},
        {"tb321fu_charge_bypass",&gBypass,"1: run from the charger, the battery rests"},
        {"tb321fu_charge_asleep",&gKeepAsleep,"1: a pause stays in a sleep, from 20 % up; 0: charging goes on there"},
        {"tb321fu_charge_watch",&gWatching,"a limit not reached yet, in a sleep: 0 not watched, 1 looks while it charges, 2 also when the battery's processor calls"},
        {"tb321fu_charge",nullptr,"the charge limit and passthrough just now"}};
    for (unsigned i=0;i<5;++i) {
        struct sysctl_oid &o=oids[i];
        const bool text=!all[i].value;
        o.oid_parent=&sysctl__kern_children;
        o.oid_number=OID_AUTO;
        o.oid_kind=int((text?CTLTYPE_STRING|CTLFLAG_RD:CTLTYPE_INT|CTLFLAG_RW|CTLFLAG_ANYBODY)|CTLFLAG_LOCKED|CTLFLAG_OID2);
        o.oid_arg1=const_cast<uint32_t *>(all[i].value);
        o.oid_name=all[i].name;
        o.oid_handler=text?chargeStateSysctl:chargeSysctl;
        o.oid_fmt=text?"A":"I";
        o.oid_descr=all[i].text;
        o.oid_version=SYSCTL_OID_VERSION;
        sysctl_register_oid(&o);
    }
}
// What a sleep used, from the last reading before it to the first one after it.
void sleepUse(const Tb321fuBatteryReading &r) {
    static struct {uint64_t at;int32_t charge,capacity,online;uint32_t sleeps;bool known;} before;
    const uint64_t now=continuousMs();
    const uint32_t sleeps=tb321fu_sleep_count();
    const bool good=(r.valid&(1u<<TbChargeCounter)) && (r.valid&(1u<<TbCapacity));
    if (before.known && good && sleeps!=before.sleeps && now>before.at) {
        const int64_t used=int64_t(before.charge)-r.values[TbChargeCounter],s=int64_t(now-before.at)/1000;
        printf("tb321fu battery: over a sleep: %lld s, %lld uAh used, %lld mA on average, %d to %d per 10000, cable %d %d\n",s,used,
               s?used*36/10/s:0,before.capacity,r.values[TbCapacity],before.online,r.values[TbOnline]);
    }
    before={now,r.values[TbChargeCounter],r.values[TbCapacity],r.values[TbOnline],sleeps,good};
}
void batteryWorker(void *,wait_result_t) {
    thread_set_thread_name(current_thread(),"tb321fu-battery");
    Tb321fuBattery *source=nullptr;
    unsigned consecutive=0,seen=0;
    for (;;) {
        if (mode==2 && !gNotices) gNotices=IOService::getPMRootDomain() && registerPrioritySleepWakeInterest(chargeNotice,nullptr,nullptr);
        IOSimpleLockLock(guard);
        const bool up=linked;
        const unsigned epoch=generation;
        IOSimpleLockUnlock(guard);
        if (!up) {IOSleep(500);continue;}
        if (epoch!=seen) {consecutive=0;seen=epoch;gSwitch.forget();}
        if (__atomic_exchange_n(&gWoken,0u,__ATOMIC_SEQ_CST)) {
            gWatch.woke(static_cast<tb321fu_charge::Ended>(tb321fu_sleep_looked()),continuousMs());
            if (gSwitch.curious()) gSwitch.forget();   // said once more after a sleep
        }
        if (__atomic_exchange_n(&gScreen,0u,__ATOMIC_SEQ_CST)) gWatch.full();
        if (mode==2) chargeGoing(epoch);
        Tb321fuBatteryReading reading={};
        for (unsigned k=0;k<TbFields && !chargeUrgent();++k)
            if (!query(reading,epoch,k)) break;
        if (chargeUrgent() || __atomic_load_n(&gWoken,__ATOMIC_SEQ_CST)) continue;   // partly from before a sleep: read it all again
        const int percent=tb321fu_battery_percent(&reading);
        IOSimpleLockLock(guard);
        if (!linked || generation!=epoch) {IOSimpleLockUnlock(guard);continue;}
        ++counts.rounds;
        if (percent>=0) observe(counts,reading,consecutive>0);
        counts.last=reading;
        counts.percent=percent;
        counts.stage=percent>=0?3:-3;
        IOSimpleLockUnlock(guard);
        consecutive=percent>=0?consecutive+1:0;
        const tb321fu_charge::Hold hold=mode==2?chargeRound(reading,percent,epoch):tb321fu_charge::kCharge;
        if (mode==2 && consecutive>=2) {
            if (!source) {
                source=OSTypeAlloc(Tb321fuBattery);
                IOService *provider=IOService::getPlatform();
                if (!source || !provider || !source->init() || !source->attach(provider)) {
                    OSSafeReleaseNULL(source);
                } else if (!source->start(provider)) {
                    source->detach(provider);
                    OSSafeReleaseNULL(source);
                } else source->setName("TB321FU Battery");
            }
            if (reading.valid&(1u<<TbTemperature)) __atomic_store_n(&tb321fu_battery_centi,static_cast<int>(reading.values[TbTemperature]),__ATOMIC_RELAXED);
            bool published=source && source->publish(reading,static_cast<unsigned>(percent),hold);
            IOSimpleLockLock(guard);
            if (published) ++counts.published;
            else ++counts.failedPublications;
            counts.stage=published?4:-4;
            IOSimpleLockUnlock(guard);
            // A registry failure must not permanently stop the GET worker.
        }
        sleepUse(reading);
        for (unsigned n=0;n<9;++n) {
            const uint64_t asked=__atomic_load_n(&gAsked,__ATOMIC_RELAXED);
            chargeRest(1000);
            if (asked && continuousMs()-asked<60000) break;
            if (mode==2 && (__atomic_load_n(&gNews,__ATOMIC_SEQ_CST) || __atomic_load_n(&gWoken,__ATOMIC_SEQ_CST) || gSwitch.due(continuousMs())>=0)) break;
        }
    }
    (void)thread_terminate(current_thread());
}
}
static void batteryReport(void);
static void reportWorker(void *,wait_result_t) {
    thread_set_thread_name(current_thread(),"tb321fu-battery-report");
    for (unsigned n=0;;++n) {
        IOSleep(n<3?20000:300000);
        batteryReport();
    }
}

// For package/usb, one caller at a time.
extern "C" bool tb321fu_socket_state(unsigned socket,uint32_t words[3]) {
    static bool noticed;
    if (!guard || !channel || socket<1 || socket>2) return false;
    if (!noticed) {
        noticed=true;
        uint32_t first[3]={};
        const int rc=ucsiAsk(0x05u|1u<<16|1u<<27|1u<<30|1u<<31,first);   // notices: command done, another partner, plugged in or out, error
        IOSimpleLockLock(guard);
        const uint32_t version=ucsiWords[0],bytes=ucsiBytes;
        IOSimpleLockUnlock(guard);
        printf("tb321fu usb: type-C manager: version %#x, %u bytes, notices %d, state %#x\n",version&0xffff,bytes,rc,first[2]);
    }
    static unsigned silent,told;
    const int rc=ucsiAsk(0x12u|socket<<16,words);
    if (rc>=0) silent=0;
    else if (++silent>=4) {          // two rounds without an answer: switch its notices on once more
        silent=0;
        noticed=false;
        if (told<8) {++told;printf("tb321fu usb: type-C manager: no answer, asked for its notices again\n");}
    }
    return rc==1;
}
// The limit of System Settings. Tb321fuSmc.cpp has checked who asks and for what; it may come before there is a battery.
extern "C" void tb321fu_charge_macos_set(uint32_t percent,uint32_t flags) {
    if (!tb321fu_charge::validMacos(percent)) return;
    const uint32_t now=percent|(flags&0xffu)<<8;
    if (__atomic_exchange_n(&gMacLimit,now,__ATOMIC_SEQ_CST)!=now) printf("tb321fu battery: charge limit of macOS %u %%, flags %#x\n",percent,flags&0xffu);
    chargeNews();
}
// From the computer at the other end of the cable (Tb321fuExtras.c): 0 the limit, 1 passthrough, 2 a pause stays in a sleep, 3 the limit is watched there.
extern "C" int tb321fu_charge_set(uint32_t which,int32_t value) {
    volatile uint32_t *const all[]={&gOwnLimit,&gBypass,&gKeepAsleep,&gWatching};
    return which>3?EINVAL:mode!=2 || !channel?ENXIO:chargeSet(all[which],value);
}
extern "C" uint32_t tb321fu_charge_macos(void) {return __atomic_load_n(&gMacLimit,__ATOMIC_SEQ_CST);}
extern "C" bool tb321fu_battery_cable(void) {
    if (!guard) return false;
    IOSimpleLockLock(guard);
    const bool on=(counts.last.valid&(1u<<TbOnline)) && counts.last.values[TbOnline]>0;
    IOSimpleLockUnlock(guard);
    return on;
}
// Our own questions make notices too: the caller drops those by asking once more right after its questions.
extern "C" bool tb321fu_socket_news(void) {
    if (!guard) return false;
    IOSimpleLockLock(guard);
    const uint32_t news=ucsiNews;
    ucsiNews=0;
    IOSimpleLockUnlock(guard);
    return news!=0;
}

// Before the sound driver returns: the link to the audio DSP takes new channels from then on.
extern "C" void native_tb321fu_battery_start(void) {
    PE_parse_boot_argn("tb321fu-battery",&mode,sizeof(mode));   // 1 = only read and log, 2 = also tell macOS
    if (mode!=1 && mode!=2) return;
    uint32_t way=0;
    if (PE_parse_boot_argn("tb-charge-watch",&way,sizeof(way)) && tb321fu_charge::validWay(way)) gWatching=way;
    void *mod=OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!mod) return;
    tb321fu_battery_static_init();
    const kern_return_t made=OSMetaClass::postModLoad(mod);
    if (made) {printf("tb321fu battery: metaclass registration %#x\n",made);return;}
    IOService *platform=IOService::getPlatform();
    AppleDiagnosticDataAccessReadOnly *factory=OSTypeAlloc(AppleDiagnosticDataAccessReadOnly);
    if (platform && factory && factory->init() && factory->attach(platform)) factory->registerService();
    else OSSafeReleaseNULL(factory);
    guard=IOSimpleLockAlloc();
    if (!guard) return;
    counts.stage=-1;counts.percent=-1;
    wanted=TbFields;
    static const ShengAdspClient client={onState,onMessage};
    channel=sheng_adsp_channel("PMIC_RTR_ADSP_APPS",1024,4,0,&client,nullptr);
    if (!channel) {printf("tb321fu battery: no link to the audio DSP\n");return;}
    counts.stage=2;
    powerPublish();
    if (mode==2) {chargePublish();tb321fu_smc_start();}
    thread_t thread=nullptr;
    if (kernel_thread_start(batteryWorker,nullptr,&thread)!=KERN_SUCCESS) {counts.stage=-2;return;}
    thread_deallocate(thread);
    if (kernel_thread_start(reportWorker,nullptr,&thread)==KERN_SUCCESS) thread_deallocate(thread);
}

static void batteryReport(void) {
    IOSimpleLockLock(guard);
    const Stats s=counts;
    IOSimpleLockUnlock(guard);
    const auto *v=s.last.values;
    printf("tb321fu battery: stage %d percent %d status %d online %d present %d, %d mV %d mA %d cC, cycles %d design %d full %d mAh, "
           "valid %x\n",s.stage,s.percent,v[TbStatus],v[TbOnline],v[TbPresent],v[TbVoltage]/1000,v[TbCurrent]/1000,
           v[TbTemperature],v[TbCycleCount],v[TbDesignCap]/1000,v[TbFullCap]/1000,s.last.valid);
    printf("tb321fu battery: up %u down %u rounds %u sent %u replies %u timeout %u error %u ignored %u lost %u late %u published %d "
           "failed %u\n",s.up,s.down,s.rounds,s.sent,s.accepted,s.timeout,s.errors,s.ignored,s.lost,s.late,s.published,
           s.failedPublications);
    IOSimpleLockLock(guard);
    const auto shown=gShown;
    IOSimpleLockUnlock(guard);
    if (shown.is.mayPause || shown.is.refused || shown.is.lost || gOwnLimit || gBypass || gMacLimit)
        printf("tb321fu battery: charge limit %u macOS %u passthrough %u, hold %d confirmed %d firmware %d, sent %u acknowledged %u refused %u lost %u%s\n",
               gOwnLimit,gMacLimit&0xffu,gBypass,int(shown.hold),int(shown.is.have),shown.applied,shown.is.sent,shown.is.acknowledged,shown.is.refused,
               shown.is.lost,shown.is.gaveUp?", GAVE UP":"");
}

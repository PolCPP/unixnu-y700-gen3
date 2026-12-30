// SPDX-License-Identifier: BSD-2-Clause-Patent
// The battery of the tb321fu, read only: PMIC_RTR_ADSP_APPS is shared with other devices. Handle only this
// tablet's battery and USB-online GET replies, one request in flight.
// From github.com/Nothing1024/y700-gen3-macos (package/Tb321fuBattery.cpp). Left out here: every request that
// changes the charger (the charge limit), the stand-in AppleSMC and the charger details, which were made up.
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
    Tb321fuBatteryReading reading={};
    IOSimpleLockLock(guard);
    int result=tb321fu_battery_receive(&reading,wanted,message,size);
    if (linked && result && !response) {
        answer=reading.values[wanted];
        response=result;
        ++counts.accepted;
    } else ++counts.ignored;
    IOSimpleLockUnlock(guard);
}

bool query(Tb321fuBatteryReading &reading,unsigned epoch,unsigned index) {
    uint8_t frame[TbMessage];
    if (tb321fu_battery_get(frame,index)!=sizeof frame) return false;
    IOSimpleLockLock(guard);
    if (generation!=epoch || !linked) {
        IOSimpleLockUnlock(guard);
        return false;
    }
    response=0;wanted=index;
    IOSimpleLockUnlock(guard);
    int rc=sheng_adsp_send(channel,frame,sizeof frame);
    if (rc) {
        IOSimpleLockLock(guard);
        ++counts.lost;wanted=TbFields;
        IOSimpleLockUnlock(guard);
        return false;
    }
    IOSimpleLockLock(guard);
    ++counts.sent;
    IOSimpleLockUnlock(guard);
    for (unsigned i=0;i<200;++i) {
        IOSleep(5);
        IOSimpleLockLock(guard);
        if (!linked || generation!=epoch || response || i==199) {
            bool same=linked && generation==epoch;
            wanted=TbFields;
            if (!same) ++counts.late;
            else if (response==1) {
                reading.values[index]=answer;
                reading.valid|=1u<<index;
            } else if (response<0) ++counts.errors;
            else ++counts.timeout;
            IOSimpleLockUnlock(guard);
            return same;
        }
        IOSimpleLockUnlock(guard);
    }
    return false;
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
    bool registrationRequested=false;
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
    bool publish(const Tb321fuBatteryReading &r,unsigned percent) {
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
        IOSimpleLockLock(guard);
        const bool up=linked;
        const unsigned epoch=generation;
        IOSimpleLockUnlock(guard);
        if (!up) {IOSleep(500);continue;}
        if (epoch!=seen) {consecutive=0;seen=epoch;}
        Tb321fuBatteryReading reading={};
        for (unsigned k=0;k<TbFields;++k)
            if (!query(reading,epoch,k)) break;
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
            bool published=source && source->publish(reading,static_cast<unsigned>(percent));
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
            IOSleep(1000);
            if (asked && continuousMs()-asked<60000) break;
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
}

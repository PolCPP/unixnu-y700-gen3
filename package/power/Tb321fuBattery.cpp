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
#include <string.h>
extern "C" kmod_info_t g_kernel_kmod_info;
extern "C" int tb321fu_battery_centi;   // the battery's temperature in hundredths of a degree, 0 before the first reading
int tb321fu_battery_centi;
extern "C" void tb321fu_battery_static_init(void) __asm__("__GLOBAL__sub_I_Tb321fuBattery.cpp");
#include <pexpert/pexpert.h>
#include "ShengAdsp.h"
#include "Tb321fuBatteryGet.h"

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
void onMessage(void *,const uint8_t *message,uint32_t size) {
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
            ma=static_cast<int>(r.values[TbCurrent]/1000);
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
        IOSleep(10000);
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

// Before the sound driver returns: the link to the audio DSP takes new channels from then on.
extern "C" void native_tb321fu_battery_start(void) {
    PE_parse_boot_argn("tb321fu-battery",&mode,sizeof(mode));   // 1 = only read and log, 2 = also tell macOS
    if (mode!=1 && mode!=2) return;
    void *mod=OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!mod) return;
    tb321fu_battery_static_init();
    const kern_return_t made=OSMetaClass::postModLoad(mod);
    if (made) {printf("tb321fu battery: metaclass registration %#x\n",made);return;}
    guard=IOSimpleLockAlloc();
    if (!guard) return;
    counts.stage=-1;counts.percent=-1;
    wanted=TbFields;
    static const ShengAdspClient client={onState,onMessage};
    channel=sheng_adsp_channel("PMIC_RTR_ADSP_APPS",1024,4,0,&client,nullptr);
    if (!channel) {printf("tb321fu battery: no link to the audio DSP\n");return;}
    counts.stage=2;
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

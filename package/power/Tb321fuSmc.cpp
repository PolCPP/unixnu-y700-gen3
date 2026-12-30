// SPDX-License-Identifier: BSD-2-Clause-Patent
// A stand-in for Apple's SMC chip with one key, so that the charge limit of System Settings > Battery reaches the battery driver. What it answers, to
// whom, and where that is from: Tb321fuSmcKeys.h. macOS keeps the limit itself and its powerd writes it again after every start.
// Apple's own driver of that name is not part of this kernel (the "!com.apple.driver.AppleSMC" in patches/unixnu/credential-manager-roots.patch).
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <libkern/c++/OSMetaClass.h>
#include <mach/kmod.h>
#include "Tb321fuSmcKeys.h"

extern "C" {
extern kmod_info_t g_kernel_kmod_info;
void tb321fu_smc_static_init(void) __asm__("__GLOBAL__sub_I_Tb321fuSmc.cpp");
void tb321fu_smc_start(void);
void tb321fu_charge_macos_set(uint32_t percent, uint32_t flags);   // Tb321fuBattery.cpp
uint32_t tb321fu_charge_macos(void);
}

class AppleSMC : public IOService {
    OSDeclareDefaultStructors(AppleSMC)
};
OSDefineMetaClassAndStructors(AppleSMC, IOService)

class AppleSMCClient : public IOUserClient {
    OSDeclareDefaultStructors(AppleSMCClient)
    bool mayWrite;

    static bool holds(task_t task, const char *right) {
        OSObject *value = copyClientEntitlement(task, right);
        const bool yes = value == kOSBooleanTrue;
        OSSafeReleaseNULL(value);
        return yes;
    }
    static IOReturn nothing(OSObject *, void *, IOExternalMethodArguments *) { return kIOReturnSuccess; }
    static IOReturn key(OSObject *target, void *, IOExternalMethodArguments *a) {
        uint32_t limit = tb321fu_charge_macos();
        const tb321fu_smc::Done done = tb321fu_smc::call(static_cast<const uint8_t *>(a->structureInput), a->structureInputSize,
            static_cast<uint8_t *>(a->structureOutput), a->structureOutputSize, limit, static_cast<AppleSMCClient *>(target)->mayWrite);
        if (done == tb321fu_smc::kNotACall) return kIOReturnBadArgument;
        if (done == tb321fu_smc::kWritten) tb321fu_charge_macos_set(limit & 0xff, limit >> 8);
        return kIOReturnSuccess;
    }

public:
    bool initWithTask(task_t owner, void *token, UInt32 kind) override {
        mayWrite = holds(owner, "com.apple.private.iokit.soc-limit");
        if (!tb321fu_smc::mayOpen(kind, mayWrite, holds(owner, "com.apple.private.applesmc.user-access")) || !IOUserClient::initWithTask(owner, token, kind)) return false;
        setProperty("IOUserClientDefaultLocking", kOSBooleanTrue);
        return true;
    }
    bool start(IOService *provider) override { return OSDynamicCast(AppleSMC, provider) && IOUserClient::start(provider); }
    IOReturn clientClose() override {
        if (getProvider()) terminate();
        return kIOReturnSuccess;
    }
    IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args, IOExternalMethodDispatch *, OSObject *, void *) override {
        static const IOExternalMethodDispatch all[3] = {
            {&AppleSMCClient::nothing, 0, 0, 0, 0},      // open
            {&AppleSMCClient::nothing, 0, 0, 0, 0},      // close
            {&AppleSMCClient::key, 0, kIOUCVariableStructureSize, 0, kIOUCVariableStructureSize}};
        if (selector >= 3) return kIOReturnUnsupported;
        return IOUserClient::externalMethod(selector, args, const_cast<IOExternalMethodDispatch *>(&all[selector]), this, nullptr);
    }
};
OSDefineMetaClassAndStructors(AppleSMCClient, IOUserClient)

// With "usb-c-smc-pwr" in the device tree's product node Apple's USB drivers take any AppleSMC for Apple's own class; ours has none.
extern "C" void tb321fu_smc_start(void) {
    IORegistryEntry *product = IORegistryEntry::fromPath("/product", gIODTPlane);
    const bool taken = product && product->getProperty("usb-c-smc-pwr");
    OSSafeReleaseNULL(product);
    IOService *platform = IOService::getPlatform();
    void *module = taken || !platform ? nullptr : OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    const char *trouble = taken ? "the USB drivers would use it" : "no module";
    if (module) {
        tb321fu_smc_static_init();
        const kern_return_t made = OSMetaClass::postModLoad(module);
        AppleSMC *smc = made ? nullptr : OSTypeAlloc(AppleSMC);
        trouble = made ? "its classes were refused" : "not attached";
        if (smc && smc->init() && smc->attach(platform)) {
            smc->setProperty("IOUserClientClass", "AppleSMCClient");
            smc->registerService();
            trouble = nullptr;
        }
        OSSafeReleaseNULL(smc);
    }
    printf("tb321fu battery: charge limit of System Settings %s%s\n", trouble ? "NOT offered: " : "offered", trouble ?: "");
}

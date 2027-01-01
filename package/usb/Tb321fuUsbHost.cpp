// SPDX-License-Identifier: BSD-2-Clause-Patent
// USB 2 accessories: the one USB controller (DesignWare DWC3, usb@a600000) as a host, driven by macOS's own AppleUSBXHCI. Entered only from
// the switch, only when the console held the controller (so power, clocks, PHY and DMA route are known good), and left the same way.
//
// Written for this tablet. That this chip works so, and which properties AppleUSBXHCI wants from its nub, was learnt from the behaviour of
// limingerf/UniXNU-tb710fu; none of its code is here. Register facts: Linux (dwc3, arm-smmu), the xHCI specification, this tablet's tree.
//
// Never touched here: charging, the 5 V supply, the role of the type-C port. The audio DSP's firmware owns all of them (UCSI over PMIC
// GLINK) and turns the 5 V on by itself when an accessory is plugged in.
#include <IOKit/IOCatalogue.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <kern/thread.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSMetaClass.h>
#include <libkern/c++/OSUnserialize.h>
#include <mach/kmod.h>
#include <ptrauth.h>
#include <string.h>
#include "Tb321fuUsb.h"
#include "Tb321fuXhciAbi.h"

extern "C" kmod_info_t g_kernel_kmod_info;
extern "C" uint64_t kvtophys(vm_offset_t);
extern "C" boolean_t ml_set_interrupts_enabled(boolean_t);
extern "C" int armcpu_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *);
extern "C" int armcpu_spi_mask(uint32_t, bool);
extern "C" void tb321fu_usb_static_init(void) __asm__("__GLOBAL__sub_I_Tb321fuUsbHost.cpp");   // held back by the build script (SERVICES)

class Tb321fuUsbNub;
namespace {
constexpr uint64_t kController = 0xa600000, kSmmu = 0x15000000;
constexpr uint32_t kIntid = 32 + 133, kSources = 3;          // the core's one line; AppleUSBXHCI asks for three event rings
// DWC3, from the controller's base
constexpr uint32_t kSbusCfg0 = 0xc100, kGctl = 0xc110, kGsts = 0xc118, kGsnpsid = 0xc120, kVersion = 0xc1a0, kU2Phy = 0xc200,
                   kU3Pipe = 0xc2c0, kHsPhy = 0xf8810, kSsPhy = 0xf8830;
constexpr uint32_t kRoleMask = 3u << 12, kRoleHost = 1u << 12, kCoreReset = 1u << 11, kU2Sleep = 1u << 6 | 1u << 8, kU3Sleep = 1u << 17 | 1u << 27,
                   kCoherent = 0xbbbbu << 16;
// one SMMU context bank, from its page
constexpr uint32_t kCbControl = 0, kCbTcr2 = 0x10, kCbTable0 = 0x20, kCbTable1 = 0x28, kCbTcr = 0x30, kCbAttr0 = 0x38, kCbAttr1 = 0x3c, kCbFault = 0x58,
                   kCbDropAsid = 0x610, kCbSync = 0x7f0, kCbSyncing = 0x7f4;
constexpr uint32_t kKept[] = {kCbTcr2, kCbTcr, kCbTable0, kCbTable0 + 4, kCbTable1, kCbTable1 + 4, kCbAttr0, kCbAttr1};
constexpr uint32_t kUsbCommand = 0, kUsbStatus = 4, kPending = 3;

Registers gRegs, gMmu;
uint32_t gBank;                                              // our context bank, an offset in the SMMU
uint32_t gBankKept[sizeof(kKept) / sizeof(kKept[0])], gBankControl;
uint32_t gCoreKept[3];                                       // bus configuration, both PHY words
HostWord gWords[kHostWords];                                 // what a host wants besides
uint32_t gWordsKept[kHostWords], gWordCount;
bool gBare;                                                  // host mode without a driver
bool gMapped, gTaken;                                        // the bank holds our map; gCoreKept holds the core's words
alignas(4096) uint64_t gMap[512];
uint32_t gOperational, gRuntime;                             // offsets of the xHCI register groups
IOService *gHost;                                            // the running AppleUSBXHCI
IOPMDriverAssertionID gAwake;

// ---- the nub AppleUSBXHCI sits on: its registers and its interrupts ----
struct Source {
    IOInterruptAction action;
    OSObject *target;
    void *context;
    uint32_t on, busy, count;
};
Source gSources[kSources];
Tb321fuUsbNub *gNub;
uint32_t gServing;                                           // the registers may be read and events handed on
bool gAttached;
uint32_t gLine, gIdle, gStorm, gWoken;                       // gWoken: how often the fast port was taken out of its sleep

// One event ring, from the interrupt or from the polling thread, whoever is first; interrupts are off.
bool serve(unsigned index)
{
    Source &s = gSources[index];
    if (!__atomic_load_n(&s.on, __ATOMIC_ACQUIRE) || (gRegs.read(gRuntime + 0x20 * (index + 1)) & kPending) != kPending) return false;
    if (__atomic_exchange_n(&s.busy, 1u, __ATOMIC_ACQ_REL)) return true;
    if (__atomic_load_n(&s.on, __ATOMIC_SEQ_CST) && s.action) {
        s.count++;
        s.action(s.target, s.context, reinterpret_cast<IOService *>(gNub), static_cast<int>(index));
    }
    __atomic_store_n(&s.busy, 0u, __ATOMIC_RELEASE);
    return true;
}

void lineIrq(void *)
{
    gLine = gLine + 1;
    const bool serving = __atomic_load_n(&gServing, __ATOMIC_ACQUIRE) != 0;
    const bool ours = serving && serve(0);
    if (ours) gIdle = 0;
    else if (serving && ++gIdle >= 1000) __atomic_store_n(&gStorm, 1u, __ATOMIC_RELAXED);   // not our interrupt: the polling thread goes on alone
    if (serving && !__atomic_load_n(&gStorm, __ATOMIC_RELAXED) && __atomic_load_n(&gSources[0].on, __ATOMIC_SEQ_CST)) return;
    (void)armcpu_spi_mask(kIntid, true);   // the ring waits for its work loop; enabling it opens the line again
    if (serving && !__atomic_load_n(&gStorm, __ATOMIC_RELAXED) && __atomic_load_n(&gSources[0].on, __ATOMIC_SEQ_CST)) (void)armcpu_spi_mask(kIntid, false);
}

// Only ring 0 has a wire. The others are looked at every millisecond while something is plugged in.
void poller(void *, wait_result_t)
{
    thread_set_thread_name(current_thread(), "tb321fu-usb-poll");
    for (;;) {
        bool busy = false;
        if (__atomic_load_n(&gServing, __ATOMIC_ACQUIRE)) {
            // The kernel's own way: it wants IRQ, FIQ and SError masked together, and AppleUSBXHCI's action wakes threads.
            const boolean_t before = ml_set_interrupts_enabled(FALSE);
            if (__atomic_load_n(&gServing, __ATOMIC_SEQ_CST)) {
                __atomic_fetch_add(&gServing, 2u, __ATOMIC_ACQ_REL);   // a leaving host waits for this
                if (__atomic_load_n(&gServing, __ATOMIC_SEQ_CST) & 1u) {
                    const uint32_t slow = gRegs.read(gOperational + kPortBase), fast = gRegs.read(gOperational + kPortBase + 16);
                    busy = usbConnected(slow) || usbConnected(fast);
                    if (usbConnected(fast) && (fast >> 5 & 15) == 3) {   // asleep: nothing here would wake it (the keyeast tablet's lesson)
                        gRegs.write(gOperational + kPortBase + 16, (fast & 0x0e00c200u) | 1u << 16);
                        gWoken = gWoken + 1;
                    }
                    for (unsigned i = 0; i < kSources; ++i) (void)serve(i);
                }
                __atomic_fetch_sub(&gServing, 2u, __ATOMIC_ACQ_REL);
            }
            (void)ml_set_interrupts_enabled(before);
        }
        IOSleep(busy ? 1 : 20);
    }
}

}  // namespace

class Tb321fuUsbNub : public IOService {
    OSDeclareDefaultStructors(Tb321fuUsbNub)
public:
    static void give(void *object) { OSObject::operator delete(object, tb321fu_xhci::kSize); }
    static bool good(int source) { return source >= 0 && static_cast<unsigned>(source) < kSources; }
    IOReturn getInterruptType(int source, int *type) override
    {
        if (!good(source) || !type) return kIOReturnNoInterrupt;
        *type = kIOInterruptTypeLevel;
        return kIOReturnSuccess;
    }
    IOReturn registerInterrupt(int source, OSObject *target, IOInterruptAction action, void *context) override
    {
        if (!good(source) || !action) return kIOReturnNoInterrupt;
        Source &s = gSources[source];
        if (s.action) return kIOReturnNoResources;
        s.target = target;
        s.context = context;
        __asm__ volatile("dmb ish" ::: "memory");
        s.action = action;
        return kIOReturnSuccess;
    }
    IOReturn unregisterInterrupt(int source) override
    {
        if (!good(source)) return kIOReturnNoInterrupt;
        (void)disableInterrupt(source);
        while (__atomic_load_n(&gSources[source].busy, __ATOMIC_ACQUIRE)) IODelay(1);
        gSources[source].action = nullptr;
        return kIOReturnSuccess;
    }
    IOReturn enableInterrupt(int source) override
    {
        if (!good(source) || !gSources[source].action) return kIOReturnNoInterrupt;
        __atomic_store_n(&gSources[source].on, 1u, __ATOMIC_SEQ_CST);
        if (source == 0 && gAttached && !__atomic_load_n(&gStorm, __ATOMIC_RELAXED)) (void)armcpu_spi_mask(kIntid, false);
        return kIOReturnSuccess;
    }
    // Also called by the action itself, from serve(): then nothing may be waited for.
    IOReturn disableInterrupt(int source) override
    {
        if (!good(source)) return kIOReturnNoInterrupt;
        __atomic_store_n(&gSources[source].on, 0u, __ATOMIC_SEQ_CST);
        return kIOReturnSuccess;
    }
};
OSDefineMetaClassAndStructors(Tb321fuUsbNub, IOService)

// macOS lets a hub sleep as soon as nothing behind it is busy. Our port cannot carry that: a suspend is dropped on the way (usbPortWrite), a
// sleeping USB 3 link is woken at once, and the hub would be taken for asleep while it is not. So every hub is told to stay awake, with the word
// Apple itself uses for hubs that sleep badly. This class never drives anything: it is asked first, leaves its word and declines.
class Tb321fuUsbHubWord : public IOService {
    OSDeclareDefaultStructors(Tb321fuUsbHubWord)
public:
    IOService *probe(IOService *hub, SInt32 *) override
    {
        if (hub) (void)hub->setProperty("kUSBHubIdlePolicy", 0ull, 32);
        return nullptr;
    }
};
OSDefineMetaClassAndStructors(Tb321fuUsbHubWord, IOService)

namespace {
// ---- AppleUSBXHCI is abstract: a class of ours with Apple's table and seven entries of our own ----
namespace abi = tb321fu_xhci;
constexpr uint16_t kObjectTable = 0xcda1;   // how an OSMetaClassBase object signs the address of its table
void *gTable[abi::kSlots];
void *const *gApple;                        // Apple's table where it is now
uintptr_t gSlide;

class XhciClass final : public OSMetaClass {
public:
    static void *operator new(size_t, void *at) noexcept { return at; }
    explicit XhciClass(const OSMetaClass *parent) : OSMetaClass("Tb321fuUsbXhci", parent, abi::kSize) {}
    OSObject *alloc() const override { return nullptr; }   // made below, never by name
};
alignas(XhciClass) uint8_t gClassAt[sizeof(XhciClass)];
const OSMetaClass *gClass;

const OSMetaClass *xhciGetClass(const void *) { return gClass; }
unsigned long xhciPowerState(const void *) { return 3; }   // on for as long as it exists: nothing here can power the port down and up again
void xhciDelete(void *self)
{
    using Destroy = void (*)(void *);
    const Destroy destroy = reinterpret_cast<Destroy>(ptrauth_auth_and_resign(gApple[abi::kSlotDestroy], ptrauth_key_function_pointer,
        ptrauth_blend_discriminator(&gApple[abi::kSlotDestroy], abi::kDiversity[abi::kSlotDestroy]), ptrauth_key_function_pointer, 0));
    destroy(self);
    Tb321fuUsbNub::give(self);                             // we made it, with the size, so we give it back the same way
}
// The core sits on a 32 bit bus: 64 bit registers go in halves, the high one first when written, because the low one starts what it means.
uint64_t xhciRead64(void *, uint64_t base, uint32_t offset)
{
    const volatile uint32_t *at = reinterpret_cast<const volatile uint32_t *>(base + offset);
    const uint32_t low = at[0];
    return low | static_cast<uint64_t>(at[1]) << 32;
}
void xhciWrite64(void *, uint64_t base, uint32_t offset, uint64_t value)
{
    volatile uint32_t *at = reinterpret_cast<volatile uint32_t *>(base + offset);
    at[1] = static_cast<uint32_t>(value >> 32);
    __asm__ volatile("dsb sy" ::: "memory");
    at[0] = static_cast<uint32_t>(value);
    __asm__ volatile("dsb sy" ::: "memory");
}
uint64_t gPortPage;   // where Apple's driver has mapped the page with the port registers
void xhciWrite32(void *, uint64_t base, uint32_t offset, uint32_t value)
{
    const uint64_t at = base + offset, page = at & ~0xfffull;
    if (!gPortPage && (kvtophys(at) & ~0xfffull) == kController) gPortPage = page;
    if (page == gPortPage && (at & 0xfff) >= gOperational) value = usbPortWrite(static_cast<uint32_t>(at & 0xfff) - gOperational, value);
    *reinterpret_cast<volatile uint32_t *>(at) = value;
    __asm__ volatile("dsb sy" ::: "memory");
}

void *slotSigned(const void *function, const void *at, unsigned slot)
{
    return ptrauth_sign_unauthenticated(ptrauth_strip(const_cast<void *>(function), ptrauth_key_function_pointer), ptrauth_key_function_pointer,
                                        ptrauth_blend_discriminator(const_cast<void *>(at), abi::kDiversity[slot]));
}

// Every entry must carry exactly the signature the list predicts, so a different kext is refused here and never called.
const char *makeClass(void)
{
    if (gClass) return nullptr;
    (void)OSKextLoadKextWithIdentifier("com.apple.driver.usb.AppleUSBXHCI");
    const OSSymbol *name = OSSymbol::withCString("AppleUSBXHCI");
    const OSMetaClass *apple = name ? OSMetaClass::getMetaClassWithName(name) : nullptr;
    OSSafeReleaseNULL(name);
    if (!apple) return "AppleUSBXHCI is not in this kernel";
    gSlide = reinterpret_cast<uintptr_t>(apple) - abi::kMetaAt;
    if (apple->getClassSize() != abi::kSize || (gSlide & 0x3fff)) return "AppleUSBXHCI has another size or place";
    gApple = reinterpret_cast<void *const *>(abi::kTableAt + gSlide);
    if (!kvtophys(reinterpret_cast<vm_offset_t>(gApple)) || !kvtophys(reinterpret_cast<vm_offset_t>(gApple + abi::kSlots - 1))) {
        return "AppleUSBXHCI's table is not where it was";
    }
    for (unsigned i = 0; i < abi::kSlots; ++i) {
        if (slotSigned(gApple[i], &gApple[i], i) != gApple[i]) return "AppleUSBXHCI's table is signed otherwise";
        gTable[i] = slotSigned(gApple[i], &gTable[i], i);
    }
    const struct { unsigned slot; const void *function; } own[] = {
        {abi::kSlotDelete, reinterpret_cast<const void *>(&xhciDelete)},          {abi::kSlotGetMetaClass, reinterpret_cast<const void *>(&xhciGetClass)},
        {abi::kSlotDefaultPowerState, reinterpret_cast<const void *>(&xhciPowerState)}, {abi::kSlotRegRead64, reinterpret_cast<const void *>(&xhciRead64)},
        {abi::kSlotRegWrite32, reinterpret_cast<const void *>(&xhciWrite32)},     {abi::kSlotRegWrite64, reinterpret_cast<const void *>(&xhciWrite64)}};
    for (const auto &entry : own) gTable[entry.slot] = slotSigned(entry.function, &gTable[entry.slot], entry.slot);

    void *loading = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!loading) return "no place for a class";
    tb321fu_usb_static_init();
    const OSMetaClass *made = new (gClassAt) XhciClass(apple);
    if (OSMetaClass::postModLoad(loading) != kOSReturnSuccess) return "the classes were not taken";
    gClass = made;
    return nullptr;
}

// Asked before Apple's hub driver, and once more after Apple's own words for single hubs, some of which allow the sleep. Said again with every
// host mode: a second time changes nothing. "KernelConfigTable" keeps it when macOS renews its list of drivers after the start.
bool hubsAwake(void)
{
#define HUB(kind, score) "{'IOClass'=Tb321fuUsbHubWord;'IOProviderClass'=IOUSBHostDevice;'bDeviceClass'=9:32;'bDeviceSubClass'=" kind ":32;'IOProbeScore'=" score ":32;'KernelConfigTable'=.true.;}"
    OSObject *all = OSUnserialize("(" HUB("0", "100000") "," HUB("1", "100000") "," HUB("0", "0xfffffc18") "," HUB("1", "0xfffffc18") ")", static_cast<OSString **>(nullptr));
#undef HUB
    OSArray *list = OSDynamicCast(OSArray, all);
    const bool done = list && list->getCount() == 4 && gIOCatalogue->addDrivers(list);
    OSSafeReleaseNULL(all);
    return done;
}

IOService *makeXhci(void)
{
    void *memory = OSObject::operator new(abi::kSize);
    if (!memory) return nullptr;
    memset(memory, 0, abi::kSize);
    using Construct = void (*)(void *, const OSMetaClass *);
    const Construct construct = reinterpret_cast<Construct>(ptrauth_sign_unauthenticated(reinterpret_cast<void *>(abi::kBaseCtorAt + gSlide),
                                                                                         ptrauth_key_function_pointer, 0));
    construct(memory, gClass);
    void *table = ptrauth_sign_unauthenticated(static_cast<void *>(gTable), ptrauth_key_cxx_vtable_pointer, ptrauth_blend_discriminator(memory, kObjectTable));
    memcpy(memory, &table, sizeof(table));
    gClass->instanceConstructed();
    return reinterpret_cast<IOService *>(memory);
}

// ---- the DMA route: our own context bank gets a cached identity map while macOS drives the controller ----
bool bankDrop(void)
{
    gMmu.write(gBank + kCbDropAsid, (gBank >> 12) & 0xff);
    gMmu.write(gBank + kCbSync, 0);
    return gMmu.wait(gBank + kCbSyncing, 1, 0, 10000);
}
const char *mapOn(void)
{
    gBankControl = gMmu.read(gBank + kCbControl);
    if (gBankControl & 1u) return "the context bank already translates";
    for (unsigned i = 0; i < sizeof(kKept) / sizeof(kKept[0]); ++i) gBankKept[i] = gMmu.read(gBank + kKept[i]);
    for (unsigned i = 0; i < kMapWords; ++i) gMap[i] = usbMapWord(i);
    for (uintptr_t line = reinterpret_cast<uintptr_t>(gMap); line < reinterpret_cast<uintptr_t>(gMap) + sizeof(gMap); line += 64) {
        __asm__ volatile("dc cvac, %0" :: "r"(line) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
    const uint64_t table = kvtophys(reinterpret_cast<vm_offset_t>(gMap));
    const uint32_t asid = (gBank >> 12) & 0xff;               // the bank's own number: the translation cache is shared with the other banks
    if (!table || (table & 0xfff)) return "the map has no address";
    gMapped = true;
    gMmu.write(gBank + kCbTcr2, kMapTcr2);
    gMmu.write(gBank + kCbTcr, kMapTcr);
    gMmu.write(gBank + kCbTable0, static_cast<uint32_t>(table));
    gMmu.write(gBank + kCbTable0 + 4, static_cast<uint32_t>(table >> 32) | asid << 16);
    gMmu.write(gBank + kCbTable1, 0);
    gMmu.write(gBank + kCbTable1 + 4, asid << 16);
    gMmu.write(gBank + kCbAttr0, 0xff);                       // attribute 0: normal memory, write back
    gMmu.write(gBank + kCbAttr1, 0);
    if (!bankDrop()) return "the translation cache did not answer";
    gMmu.write(gBank + kCbFault, gMmu.read(gBank + kCbFault));
    gMmu.write(gBank + kCbControl, kMapControl);
    return (gMmu.read(gBank + kCbControl) & 1u) ? nullptr : "the context bank did not start to translate";
}
bool mapOff(void)
{
    if (!gMapped) return true;
    const uint32_t fault = gMmu.read(gBank + kCbFault) & 0xc00001fe;
    if (fault) printf("tb321fu usb-host: context bank fault %#x\n", fault);
    gMmu.write(gBank + kCbControl, gBankControl);
    const bool quiet = bankDrop();
    for (unsigned i = 0; i < sizeof(kKept) / sizeof(kKept[0]); ++i) gMmu.write(gBank + kKept[i], gBankKept[i]);
    gMmu.write(gBank + kCbFault, gMmu.read(gBank + kCbFault));
    if (!quiet || gMmu.read(gBank + kCbControl) != gBankControl) return false;
    gMapped = false;
    return true;
}

// ---- the core ----
void coreWords(void)   // again after AppleUSBXHCI's reset, which may take them back
{
    gRegs.change(kU2Phy, kU2Sleep, 0);
    gRegs.change(kU3Pipe, kU3Sleep, 0);
    gRegs.change(kSbusCfg0, 0xffffu << 16, kCoherent);
    for (unsigned i = 0; i < gWordCount; ++i) gRegs.change(gWords[i].at, gWords[i].mask, gWords[i].value);
}
const char *coreToHost(Fast fast)
{
    gCoreKept[0] = gRegs.read(kSbusCfg0);
    gCoreKept[1] = gRegs.read(kU2Phy);
    gCoreKept[2] = gRegs.read(kU3Pipe);
    gWordCount = usbHostWords(gRegs.read(kVersion), gWords);
    for (unsigned i = 0; i < gWordCount; ++i) gWordsKept[i] = gRegs.read(gWords[i].at) & gWords[i].mask;
    gTaken = true;
    gRegs.change(kHsPhy, 1u << 20 | 1u << 28, 0);             // the console tells the PHY "a computer is there"; a host must not
    gRegs.change(kSsPhy, 1u << 24, 0);
    gRegs.change(kGctl, kRoleMask, kRoleHost);
    // The repeater between PHY and socket learns its side from the PHY only as both start. The console left it on the side of a device.
    if (const char *why = usbPhyAgain()) return why;
    if (const char *why = fast == Fast::No ? "not asked for" : usb3Start(fast == Fast::Turned)) {
        printf("tb321fu usb-host: USB 2 only: %s\n", why);
        usb3Quiet();
    }
    const uint32_t id = gRegs.read(kGsnpsid) >> 16;
    if (id == 0x5533 || (id == 0x3331 && gRegs.read(kVersion) < 0x3139302a)) {   // Linux: the older cores need this between roles
        gRegs.change(kGctl, 0, kCoreReset);
        IOSleep(100);
        gRegs.change(kGctl, kCoreReset, 0);
        IOSleep(10);
    }
    gRegs.change(kGctl, kRoleMask, kRoleHost);
    coreWords();
    usb3Words();
    IOSleep(20);
    if (!gRegs.wait(kGsts, 3, 1, 10000)) return "the core did not turn into a host";
    const uint32_t operational = gRegs.read(0) & 0xff, runtime = gRegs.read(0x18) & ~0x1fu;
    if (gRegs.read(0) == UINT32_MAX || operational < 0x20 || (operational & 3) || runtime < 0x400 || runtime > 0x7000) return "no xHCI registers";
    gOperational = operational;
    gRuntime = runtime;
    if (!gRegs.wait(gOperational + kUsbStatus, 1u << 11, 0, 100000)) return "the xHCI part is not ready";
    printf("tb321fu usb-host: core %#x is a host, status %#x, port %#x, version %#x, revision %#x\n", id, gRegs.read(gOperational + kUsbStatus),
           gRegs.read(gOperational + kPortBase), gRegs.read(0) >> 16, gRegs.read(kVersion));
    return nullptr;
}
bool hostHalt(void)
{
    if (!gOperational) return true;
    gRegs.change(gOperational + kUsbCommand, 1u | 1u << 2 | 1u << 3 | 1u << 10, 0);
    return gRegs.wait(gOperational + kUsbStatus, 1, 1, 50000);
}
const char *coreBack(void)
{
    if (!gTaken) return nullptr;
    if (!hostHalt()) return "the xHCI part did not stop";
    gOperational = gRuntime = 0;
    usb3Stop();
    gRegs.write(kSbusCfg0, gCoreKept[0]);
    gRegs.write(kU2Phy, gCoreKept[1]);
    gRegs.write(kU3Pipe, gCoreKept[2]);
    for (unsigned i = 0; i < gWordCount; ++i) gRegs.change(gWords[i].at, gWords[i].mask, gWordsKept[i]);
    gTaken = false;
    gRegs.change(kGctl, kRoleMask, 2u << 12);
    gRegs.change(kHsPhy, 0, 1u << 20 | 1u << 28);
    if (const char *why = usbPhyAgain()) return why;
    return nullptr;                                           // role and the PHY's "a computer is there" are the console's to set
}

void serving(bool on)
{
    if (on) {
        gIdle = gStorm = gLine = gWoken = 0;
        gPortPage = 0;
        for (Source &s : gSources) s.count = 0;
        __atomic_store_n(&gServing, 1u, __ATOMIC_SEQ_CST);
        return;
    }
    __atomic_fetch_and(&gServing, ~1u, __ATOMIC_SEQ_CST);
    if (gAttached) (void)armcpu_spi_mask(kIntid, true);
    while (__atomic_load_n(&gServing, __ATOMIC_ACQUIRE)) IOSleep(1);
    for (Source &s : gSources) while (__atomic_load_n(&s.busy, __ATOMIC_ACQUIRE)) IOSleep(1);
}

bool makeNub(void)
{
    if (gNub) return !gNub->isInactive() && !gNub->getClient();
    IODeviceMemory *range = IODeviceMemory::withRange(kController, 0x8000);
    const OSObject *member = range;
    OSArray *ranges = range ? OSArray::withObjects(&member, 1) : nullptr;
    const uint32_t zero = 0;
    OSData *bus = OSData::withBytes(&zero, sizeof(zero));
    Tb321fuUsbNub *nub = ranges && bus ? OSTypeAlloc(Tb321fuUsbNub) : nullptr;
    if (nub && nub->init()) {
        nub->setDeviceMemory(ranges);
        nub->setName("usb-host");
        nub->setProperty("bus-number", bus);
        if (nub->attach(IOService::getPlatform())) gNub = nub;
    }
    if (!gNub) OSSafeReleaseNULL(nub);
    OSSafeReleaseNULL(bus);
    OSSafeReleaseNULL(ranges);
    OSSafeReleaseNULL(range);
    return gNub != nullptr;
}

const char *undo(const char *why)
{
    serving(false);
    const char *stuck = coreBack();
    if (!stuck && !mapOff()) stuck = "the DMA route did not go back";
    if (!stuck) stuck = tb321fu_usb_console_return();
    if (stuck) {
        printf("tb321fu usb-host: %s, and then %s: the port is off until the next start\n", why, stuck);
        return stuck;
    }
    printf("tb321fu usb-host: %s, the console has the port again\n", why);
    return nullptr;
}
bool gStuck;
}  // namespace

// null: macOS drives the port. Otherwise the reason, and the console has it again (or, after "off until the next start", nobody).
const char *usbHostEnter(bool bare, Fast fast)
{
    if (gStuck) return "the port is off until the next start";
    const char *why = makeClass();
    if (!why && (!gRegs.open(kController, 0x100000) || !gMmu.open(kSmmu, 0x100000))) why = "no registers";
    if (!why && !makeNub()) why = "no nub";
    static bool polling;
    thread_t thread = nullptr;
    if (!why && !polling) {
        if (kernel_thread_start(poller, nullptr, &thread) != KERN_SUCCESS) return "no thread";
        thread_deallocate(thread);
        polling = true;
    }
    uint32_t bank = 0;
    if (!why) why = tb321fu_usb_console_lend(&bank);
    if (why) return why;
    gBank = bank;
    why = bank ? mapOn() : "the port's DMA has no context bank of its own";
    if (!why) why = coreToHost(fast);
    if (!why && bare) {
        gBare = true;
        return nullptr;
    }
    if (!why) {
        serving(true);
        if (!gAttached) {
            uint32_t flags = 0;
            uint64_t route = 0;
            gAttached = armcpu_spi_attach(kIntid, false, lineIrq, nullptr, &flags, &route) == 0;
            if (!gAttached) printf("tb321fu usb-host: no interrupt line, polled instead\n");
        }
        if (!hubsAwake()) printf("tb321fu usb-host: hubs may fall asleep\n");
        IOService *host = makeXhci();
        if (host && host->init() && host->attach(gNub)) {
            // What the socket gives a hub or a device, in mA: the DSP offers 3 A, half of it is promised here. Without a word macOS counts with 500.
            (void)host->setProperty("kUSBWakePortCurrentLimit", 1500ull, 32);
            (void)host->setProperty("kUSBSleepPortCurrentLimit", 500ull, 32);
            if (host->start(gNub)) gHost = host;
            else host->detach(gNub);
        }
        if (!gHost) {
            why = "AppleUSBXHCI did not start";
            if (host && !gNub->getClient()) host->release();
        }
    }
    if (why) {
        gStuck = undo(why) != nullptr;
        return why;
    }
    coreWords();
    usb3Words();
    if (IOPMrootDomain *root = IOService::getPMRootDomain()) {
        gAwake = root->createPMAssertion(kIOPMDriverAssertionPreventSystemIdleSleepBit, kIOPMDriverAssertionLevelOn, gNub, "tb321fu usb accessories");
    }
    return nullptr;
}

const char *usbHostLeave(void)
{
    if (gBare) {
        gBare = false;
        const char *stuck = undo("the look at the bare port ended");
        gStuck = stuck != nullptr;
        return stuck;
    }
    if (!gHost) return nullptr;
    if (gAwake != kIOPMUndefinedDriverAssertionID) {
        if (IOPMrootDomain *root = IOService::getPMRootDomain()) (void)root->releasePMAssertion(gAwake);
        gAwake = kIOPMUndefinedDriverAssertionID;
    }
    if (!gHost->isInactive()) (void)gHost->terminate();
    for (unsigned waited = 0; !gHost->isInactive() || gHost->getBusyState() || gHost->getProvider(); waited += 10) {
        if (waited >= 10000) {
            gStuck = true;   // still running on its registers: leave everything as it is
            return "AppleUSBXHCI does not let go; the port stays a host until the next start";
        }
        IOSleep(10);
    }
    serving(false);
    OSSafeReleaseNULL(gHost);
    const char *stuck = undo("host mode ended");
    gStuck = stuck != nullptr;
    return stuck;
}

bool usbHostConnected(void)
{
    return (gHost || gBare) && gOperational && (usbConnected(gRegs.read(gOperational + kPortBase)) || usbConnected(gRegs.read(gOperational + kPortBase + 16)));
}

bool usbHostDevice(void)
{
    bool found = false;
    static const char *const kKinds[] = {"AppleUSB20XHCIPort", "AppleUSB30XHCIPort"};
    for (const char *kind : kKinds) {
        OSDictionary *match = IOService::serviceMatching(kind);
        OSIterator *ports = match ? IOService::getMatchingServices(match) : nullptr;
        while (OSObject *object = ports ? ports->getNextObject() : nullptr) {
            IOService *port = OSDynamicCast(IOService, object);
            OSIterator *clients = port ? port->getClientIterator() : nullptr;
            while (OSObject *client = clients ? clients->getNextObject() : nullptr) found = found || client->metaCast("IOUSBHostDevice");
            OSSafeReleaseNULL(clients);
        }
        OSSafeReleaseNULL(ports);
        OSSafeReleaseNULL(match);
    }
    return found;
}

// Every half second in host mode: a port that sleeps does not wake here, so macOS's port objects are kept on.
void usbHostTick(void)
{
    if (!gHost) return;
    static const char *const kKinds[] = {"AppleUSB20XHCIPort", "AppleUSB30XHCIPort"};
    for (const char *kind : kKinds) {
    OSDictionary *match = IOService::serviceMatching(kind);
    OSIterator *ports = match ? IOService::getMatchingServices(match) : nullptr;
    while (OSObject *object = ports ? ports->getNextObject() : nullptr) {
        IOService *port = OSDynamicCast(IOService, object);
        if (!port || port->getPowerState() == 3) continue;
        (void)port->setIdleTimerPeriod(0);
        (void)port->changePowerStateTo(3);
        (void)port->changePowerStateToPriv(3);
    }
    OSSafeReleaseNULL(ports);
    OSSafeReleaseNULL(match);
    }
}

void usbHostPorts(uint32_t ports[2])
{
    const bool on = (gHost || gBare) && gOperational;
    for (unsigned i = 0; i < 2; ++i) ports[i] = on ? gRegs.read(gOperational + kPortBase + 16 * i) : 0;
}

void usbHostReport(void)
{
    if (!(gHost || gBare) || !gOperational) return;
    printf("tb321fu usb-host: port %#x, link %#x, woken %u, command %#x, status %#x, line %u%s, rings %u %u %u, bank fault %#x\n", gRegs.read(gOperational + kPortBase), usb3Link(), gWoken,
           gRegs.read(gOperational + kUsbCommand), gRegs.read(gOperational + kUsbStatus), gLine, gStorm ? " (shut: not ours)" : "", gSources[0].count,
           gSources[1].count, gSources[2].count, gMmu.read(gBank + kCbFault) & 0xc00001fe);
}

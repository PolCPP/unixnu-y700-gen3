// SPDX-License-Identifier: BSD-2-Clause-Patent
// Native macOS Wi-Fi interface (IO80211Controller override + IOEthernetInterface adoption +
// Apple80211 UserClient/IOCTL bridge) for TB710FU WCN7850, zero IONetworkingFamily link symbols.
// Architecture provenance: UniXNU-sheng ShengEthernet.cpp + WifiNet.cpp (BSD-2-Clause-Patent);
// arm64e PAC/vtable adoption against 26C5035r net-ether-26C5035r.json via Tb710fuWifiSlots.h.

#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IORegistryEntry.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <kern/thread.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSMetaClass.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <libkern/libkern.h>
#include <mach/kmod.h>
#include <net/if_types.h>
#include <net/kpi_interface.h>
#include <pexpert/pexpert.h>
#include <ptrauth.h>
#include <stdint.h>
#include <string.h>
#include <sys/errno.h>
#include <sys/kpi_mbuf.h>
#include <sys/systm.h>
#include <kern/clock.h>

#include "Tb710fuWifiSlots.h"
#include "nw_abi.h"
#include "WifiAwdl.h"
#include "WifiAwdlIoucRing.h"

extern kmod_info_t g_kernel_kmod_info;
extern "C" volatile int32_t native_tb710fu_wifi_stats[16];
extern "C" void tb710fu_wifi_net_static_init(void) __asm__("__GLOBAL__sub_I_Tb710fuWifiNet.cpp");
extern "C" errno_t ifnet_set_link_quality(ifnet_t interface, int quality);

#define TB_SIOCSA80211 0x802869c8UL
#define TB_SIOCGA80211 0xc02869c9UL

static int (*volatile gWifiOutput)(mbuf_t);
static int (*volatile gWifiRequest)(unsigned long, void *);
static int (*volatile gWifiKernelRequest)(unsigned long, void *, void *, uint32_t);

/* awdl0 (AirDrop): from UniXNU-sheng ShengEthernet.cpp (BSD-2-Clause-Patent). A second controller next to en0; awdl=0 leaves it out. */
static int (*volatile gAwdlOutput)(mbuf_t);
static int (*volatile gAwdlRequest)(unsigned long, void *);
static int (*volatile gAwdlKernelRequest)(unsigned long, void *, void *, uint32_t);
static volatile bool gAwdlLink;
static volatile bool gAwdlEnabled;

#define SHENG_A80211_IOC_CARD_CAPS         12
#define SHENG_A80211_IOC_VIRTUAL_IF_CREATE 94
#define SHENG_A80211_IOC_VIRTUAL_IF_DELETE 95
#define SHENG_A80211_IOC_GATEWAY_ADDRESS   450
#define SHENG_A80211_VIRT_ROLE_AWDL        6u
#define SHENG_A80211_CAPS_EXT_BYTES        23u

// XNU extended interface flags (bsd/net/if_private.h) required on awdl0 so
// mDNSResponder recognizes IFEF_AWDL and enables AWDL discovery/Bonjour via
// wifip2pd. IFEF_AWDL_MASK mandates the first four bits together
// (bsd/net/kpi_interface.c: ifnet_awdl_check_eflags); IFEF_NOACKPRI matches
// stock macOS awdl0. Do not enable Skywalk native or txstart flags on this
// IOEthernetController (outputPacket path).
static constexpr uint32_t kShengIfefLocalnetPrivate = 0x00020000u;
static constexpr uint32_t kShengIfefIpv6Nd6Alt      = 0x00040000u;
static constexpr uint32_t kShengIfefRestrictedRecv  = 0x00080000u;
static constexpr uint32_t kShengIfefAwdl            = 0x00100000u;
static constexpr uint32_t kShengIfefNoAckPri        = 0x00200000u;
#ifdef IFEF_LOCALNET_PRIVATE
static_assert(kShengIfefLocalnetPrivate == static_cast<uint32_t>(IFEF_LOCALNET_PRIVATE), "IFEF_LOCALNET_PRIVATE");
#endif
#ifdef IFEF_IPV6_ND6ALT
static_assert(kShengIfefIpv6Nd6Alt == static_cast<uint32_t>(IFEF_IPV6_ND6ALT), "IFEF_IPV6_ND6ALT");
#endif
#ifdef IFEF_RESTRICTED_RECV
static_assert(kShengIfefRestrictedRecv == static_cast<uint32_t>(IFEF_RESTRICTED_RECV), "IFEF_RESTRICTED_RECV");
#endif
#ifdef IFEF_AWDL
static_assert(kShengIfefAwdl == static_cast<uint32_t>(IFEF_AWDL), "IFEF_AWDL");
#endif
#ifdef IFEF_NOACKPRI
static_assert(kShengIfefNoAckPri == static_cast<uint32_t>(IFEF_NOACKPRI), "IFEF_NOACKPRI");
#endif

static_assert(sizeof(sheng_awdl_iouc_event_meta) == 0x30u, "IO80211 event pipe metadata header size");
static_assert(sizeof(sheng_awdl_iouc_ring_state) == 8u, "IO80211 event pipe ring state size");

class Tb710fuWifiUserClient;
static IOLock *gAwdlEventPipeLock = nullptr;
static Tb710fuWifiUserClient *gAwdlEventPipeClients = nullptr;

static IOLock *awdlEventPipeLock() {
    IOLock *lock = gAwdlEventPipeLock;
    if (!lock) {
        IOLock *created = IOLockAlloc();
        if (created && !OSCompareAndSwapPtr(nullptr, created, &gAwdlEventPipeLock)) {
            IOLockFree(created);
        }
        lock = gAwdlEventPipeLock;
    }
    return lock;
}

struct sheng_apple80211req_wire {
    char req_if_name[16];
    int32_t req_type;
    int32_t req_val;
    uint32_t req_len;
    uint32_t req_kernel;
    user_addr_t req_data;
};
static_assert(sizeof(sheng_apple80211req_wire) == 40 &&
              __builtin_offsetof(sheng_apple80211req_wire, req_data) == 32,
              "apple80211req wire layout");


/* Apple80211 IOUserClient (methods 0/1/5/7, matching UniXNU-sheng ShengEthernet.cpp:87-170). */
class Tb710fuWifiUserClient : public IOUserClient {
    OSDeclareDefaultStructors(Tb710fuWifiUserClient)
    enum { kInputSize = 0x3c30, kRequestAt = 0x3c08, kDataAt = 8, kDataMax = 0x3c00 };
    bool administrator = false;
    bool isAwdl = false;
    IOBufferMemoryDescriptor *eventRingBuffer = nullptr;
    IOBufferMemoryDescriptor *eventRingState = nullptr;
    OSAsyncReference64 eventAsyncRef = {};
    bool eventHaveAsyncRef = false;
    bool eventPipeRegistered = false;
    uint16_t eventSeq = 0;
    Tb710fuWifiUserClient *eventPipeNext = nullptr;
public:
    void setIsAwdl(bool value) { isAwdl = value; }
    bool initWithTask(task_t owningTask, void *securityID, UInt32 type) override {
        if (!IOUserClient::initWithTask(owningTask, securityID, type)) return false;
        administrator = clientHasPrivilege(securityID, kIOClientPrivilegeAdministrator) == kIOReturnSuccess;
        return true;
    }
    void haltEventPipe() {
        OSAsyncReference64 oldRef = {};
        bool releaseOld = false;
        IOLock *lock = gAwdlEventPipeLock;
        if (lock) {
            IOLockLock(lock);
            if (eventPipeRegistered) {
                for (Tb710fuWifiUserClient **cur = &gAwdlEventPipeClients; *cur; cur = &(*cur)->eventPipeNext) {
                    if (*cur == this) {
                        *cur = eventPipeNext;
                        break;
                    }
                }
                eventPipeNext = nullptr;
                eventPipeRegistered = false;
            }
            if (eventHaveAsyncRef) {
                memcpy(oldRef, eventAsyncRef, sizeof(oldRef));
                memset(eventAsyncRef, 0, sizeof(eventAsyncRef));
                eventHaveAsyncRef = false;
                releaseOld = true;
            }
            IOLockUnlock(lock);
        }
        if (releaseOld) releaseAsyncReference64(oldRef);
    }
    IOReturn initEventPipe() {
        if (!isAwdl) return kIOReturnUnsupported;
        IOLock *lock = awdlEventPipeLock();
        if (!lock) return kIOReturnNoMemory;
        IOBufferMemoryDescriptor *ring = nullptr;
        IOBufferMemoryDescriptor *state = nullptr;
        IOLockLock(lock);
        const bool needAlloc = !eventRingBuffer || !eventRingState;
        IOLockUnlock(lock);
        if (needAlloc) {
            const IOOptionBits memOpts = static_cast<IOOptionBits>(kIODirectionInOut) |
                                         static_cast<IOOptionBits>(kIOMemoryKernelUserShared);
            ring = IOBufferMemoryDescriptor::inTaskWithOptions(
                kernel_task, memOpts, SHENG_AWDL_IOUC_RING_BYTES, page_size);
            state = IOBufferMemoryDescriptor::inTaskWithOptions(
                kernel_task, memOpts, SHENG_AWDL_IOUC_STATE_BYTES, page_size);
            if (!ring || !state) {
                OSSafeReleaseNULL(ring);
                OSSafeReleaseNULL(state);
                return kIOReturnNoMemory;
            }
        }
        IOLockLock(lock);
        if (!eventRingBuffer && ring) {
            eventRingBuffer = ring;
            ring = nullptr;
        }
        if (!eventRingState && state) {
            eventRingState = state;
            state = nullptr;
        }
        if (eventRingBuffer) memset(eventRingBuffer->getBytesNoCopy(), 0, eventRingBuffer->getLength());
        if (eventRingState) memset(eventRingState->getBytesNoCopy(), 0, eventRingState->getLength());
        eventSeq = 0;
        if (!eventPipeRegistered) {
            eventPipeNext = gAwdlEventPipeClients;
            gAwdlEventPipeClients = this;
            eventPipeRegistered = true;
        }
        IOLockUnlock(lock);
        OSSafeReleaseNULL(ring);
        OSSafeReleaseNULL(state);
        return kIOReturnSuccess;
    }
    IOReturn registerEventAsync(IOExternalMethodArguments *args) {
        if (!isAwdl) return kIOReturnUnsupported;
        if (!args || !args->asyncReference || args->asyncWakePort == MACH_PORT_NULL) return kIOReturnBadArgument;
        IOLock *lock = awdlEventPipeLock();
        if (!lock) return kIOReturnNoMemory;
        OSAsyncReference64 nextRef = {};
        const uint32_t count = args->asyncReferenceCount < kOSAsyncRef64Count ? args->asyncReferenceCount : kOSAsyncRef64Count;
        memcpy(nextRef, args->asyncReference, count * sizeof(io_user_reference_t));
        OSAsyncReference64 oldRef = {};
        bool releaseOld = false;
        IOLockLock(lock);
        if (eventHaveAsyncRef) {
            memcpy(oldRef, eventAsyncRef, sizeof(oldRef));
            releaseOld = true;
        }
        memcpy(eventAsyncRef, nextRef, sizeof(eventAsyncRef));
        eventHaveAsyncRef = true;
        if (!eventPipeRegistered && eventRingBuffer && eventRingState) {
            eventPipeNext = gAwdlEventPipeClients;
            gAwdlEventPipeClients = this;
            eventPipeRegistered = true;
        }
        IOLockUnlock(lock);
        if (releaseOld) releaseAsyncReference64(oldRef);
        return kIOReturnSuccess;
    }
    void pushAwdlEventLocked(uint32_t code, const void *payload, size_t length, uint64_t sec, uint64_t usec) {
        if (!eventRingBuffer || !eventRingState) return;
        uint8_t *ring = static_cast<uint8_t *>(eventRingBuffer->getBytesNoCopy());
        auto *state = static_cast<volatile sheng_awdl_iouc_ring_state *>(eventRingState->getBytesNoCopy());
        if (!ring || !state) return;
        if (sheng_awdl_iouc_ring_write(ring, static_cast<uint32_t>(eventRingBuffer->getLength()),
                                       state, &eventSeq, code, "awdl0", payload, length, sec, usec) &&
            eventHaveAsyncRef) {
            sendAsyncResult64WithOptions(eventAsyncRef, kIOReturnSuccess, nullptr, 0, kIOUserNotifyOptionCanDrop);
        }
    }
    Tb710fuWifiUserClient *nextEventPipeClient() const { return eventPipeNext; }
    IOReturn clientMemoryForType(UInt32 type, IOOptionBits *options, IOMemoryDescriptor **memory) override {
        if (!isAwdl || !options || !memory) return kIOReturnUnsupported;
        IOLock *lock = gAwdlEventPipeLock;
        if (!lock) return kIOReturnNotReady;
        IOReturn rc = kIOReturnBadArgument;
        IOLockLock(lock);
        if (type == 1 && eventRingBuffer) {
            *options = kIOMapReadOnly;
            eventRingBuffer->retain();
            *memory = eventRingBuffer;
            rc = kIOReturnSuccess;
        } else if (type == 2 && eventRingState) {
            *options = 0;
            eventRingState->retain();
            *memory = eventRingState;
            rc = kIOReturnSuccess;
        }
        IOLockUnlock(lock);
        return rc;
    }
    IOReturn clientClose() override {
        haltEventPipe();
        terminate();
        return kIOReturnSuccess;
    }
    void free() override {
        haltEventPipe();
        OSSafeReleaseNULL(eventRingBuffer);
        OSSafeReleaseNULL(eventRingState);
        IOUserClient::free();
    }
    static IOReturn answerByte(IOExternalMethodArguments *args, uint8_t value) {
        if (!args->structureOutput || args->structureOutputSize < 1) return kIOReturnBadArgument;
        *static_cast<uint8_t *>(args->structureOutput) = value;
        args->structureOutputSize = 1;
        return kIOReturnSuccess;
    }
    IOReturn request(IOExternalMethodArguments *args) {
        int (*handler)(unsigned long, void *, void *, uint32_t) = isAwdl ? gAwdlKernelRequest : gWifiKernelRequest;
        if (!handler) return ENXIO;
        uint8_t *input = static_cast<uint8_t *>(IOMallocData(kInputSize));
        if (!input) return kIOReturnNoMemory;
        IOReturn result = kIOReturnBadArgument;
        bool have = false;
        if (IOMemoryDescriptor *in = args->structureInputDescriptor) {
            // The caller's pages are wired for the copy (readBytes of an unprepared descriptor panics).
            if (in->getLength() == kInputSize && in->prepare() == kIOReturnSuccess) {
                have = in->readBytes(0, input, kInputSize) == kInputSize;
                in->complete();
            }
        } else if (args->structureInput && args->structureInputSize == kInputSize) {
            memcpy(input, args->structureInput, kInputSize); have = true;
        }
        if (have) {
            uint32_t code, sent, length;
            memcpy(&code, input, 4); memcpy(&sent, input + 4, 4); memcpy(&length, input + kRequestAt + 24, 4);
            const bool set = code == TB_SIOCSA80211;
            // The request's own length field is not filled. A set's payload has the length sent in front of it; a get with a
            // caller buffer passes sent = req_len (1..kDataMax, including <= 4 B buffers like 3 B COUNTRY_CODE and 4 B
            // CONNECTION_ID) and room = req_len, while a scalar req_val get leaves sent = 0 and room = 4.
            const uint32_t room = args->structureOutputDescriptor ? args->structureOutputDescriptorSize : args->structureOutputSize;
            if (!length) {
                if (set) length = sent;
                else if (sent) length = sent < room ? sent : room;
                else if (room > 4) length = room < kDataMax ? room : static_cast<uint32_t>(kDataMax);
                memcpy(input + kRequestAt + 24, &length, 4);
            }
            if ((set || code == TB_SIOCGA80211) && length <= kDataMax && sent <= kDataMax) {
                if (set && !administrator) result = kIOReturnNotPrivileged;
                else {
                    if (sent < length) memset(input + kDataAt + sent, 0, length - sent);   // what the caller did not send is zero
                    int32_t reqType = 0;
                    memcpy(&reqType, input + kRequestAt + 16, 4);
                    // When boot-arg awdl=1 is active, en0 advertises APPLE80211_CAP_AWDL (bit 32) and
                    // answers VIRTUAL_IF_CREATE/DELETE so wifip2pd discovers the pre-attached awdl0
                    // interface without modifying WifiNet.cpp or affecting awdl=0 boots.
                    if (!isAwdl && gAwdlEnabled && set && reqType == SHENG_A80211_IOC_VIRTUAL_IF_CREATE) {
                        uint32_t role = 0;
                        if (length >= 16) memcpy(&role, input + kDataAt + 12, 4);
                        else memcpy(&role, input + kRequestAt + 20, 4);
                        result = (role == SHENG_A80211_VIRT_ROLE_AWDL) ? 0 : EOPNOTSUPP;
                    } else if (!isAwdl && gAwdlEnabled && set &&
                               (reqType == SHENG_A80211_IOC_VIRTUAL_IF_DELETE ||
                                reqType == SHENG_A80211_IOC_GATEWAY_ADDRESS)) {
                        result = 0;
                    } else {
                        result = static_cast<IOReturn>(handler(code, input + kRequestAt, input + kDataAt, length));
                        if (!result && !set && !isAwdl && gAwdlEnabled && reqType == SHENG_A80211_IOC_CARD_CAPS) {
                            uint32_t capsLen = 0;
                            memcpy(&capsLen, input + kRequestAt + 24, 4);
                            if (capsLen > kDataMax) capsLen = kDataMax;
                            if (capsLen < SHENG_A80211_CAPS_EXT_BYTES && room >= SHENG_A80211_CAPS_EXT_BYTES) {
                                memset(input + kDataAt + capsLen, 0, SHENG_A80211_CAPS_EXT_BYTES - capsLen);
                                capsLen = SHENG_A80211_CAPS_EXT_BYTES;
                                memcpy(input + kRequestAt + 24, &capsLen, 4);
                            }
                            if (capsLen >= 5) input[kDataAt + 4] |= 0x01u;                      // bit 32: APPLE80211_CAP_AWDL
                            if (capsLen >= 10) input[kDataAt + 9] &= static_cast<uint8_t>(~0x01u); // bit 72: NAN stays off
                        }
                    }
                    if (!result && !set) {
                        uint32_t value; memcpy(&value, input + kRequestAt + 20, 4);
                        memcpy(&length, input + kRequestAt + 24, 4);
                        if (length > kDataMax) length = kDataMax;
                        const void *from = length ? static_cast<const void *>(input + kDataAt) : &value;
                        const uint32_t bytes = length ? length : 4;
                        if (IOMemoryDescriptor *out = args->structureOutputDescriptor) {
                            const uint32_t n = bytes < args->structureOutputDescriptorSize ? bytes : args->structureOutputDescriptorSize;
                            if (out->prepare() != kIOReturnSuccess) result = kIOReturnVMError;
                            else {
                                if (out->writeBytes(0, from, n) != n) result = kIOReturnVMError;
                                else args->structureOutputDescriptorSize = n;
                                out->complete();
                            }
                        } else if (args->structureOutput) {
                            const uint32_t n = bytes < args->structureOutputSize ? bytes : args->structureOutputSize;
                            memcpy(args->structureOutput, from, n); args->structureOutputSize = n;
                        }
                    }
                }
            }
        }
        IOFreeData(input, kInputSize);
        return result;
    }
    IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args, IOExternalMethodDispatch *, OSObject *, void *) override {
        switch (selector) {
        case 0: return request(args);
        case 1: return answerByte(args, 1);
        case 2: return registerEventAsync(args);
        case 3: return initEventPipe();
        case 4:
            if (!isAwdl) return kIOReturnUnsupported;
            haltEventPipe();
            return kIOReturnSuccess;
        case 5: return answerByte(args, isAwdl ? 1 : 0);
        case 7: return answerByte(args, 0);
        default: return kIOReturnUnsupported;
        }
    }
};

OSDefineMetaClassAndStructors(Tb710fuWifiUserClient, IOUserClient)

namespace {

constexpr uint16_t kMetaClassBaseDiversity = 0xcda1;

/* IOEthernetController slots (26C5035r net-ether-26C5035r.json). */
constexpr unsigned kSlotGetMetaClass      = 7;
constexpr unsigned kSlotStart             = 190;
constexpr unsigned kSlotStop              = 191;
constexpr unsigned kSlotOutputPacket      = 273;
constexpr unsigned kSlotGetFeatures       = 274;
constexpr unsigned kSlotFreePacket        = 303;
constexpr unsigned kSlotSetLinkStatus     = 310;
constexpr unsigned kSlotEnable            = 316;
constexpr unsigned kSlotDisable           = 317;
constexpr unsigned kSlotAttachInterface   = 318;
constexpr unsigned kSlotDetachInterface   = 319;
constexpr unsigned kSlotCreateInterface   = 320;
constexpr unsigned kSlotGetHwAddress      = 362;
constexpr unsigned kSlotSetHwAddress      = 363;
constexpr unsigned kSlotSetMulticastMode  = 364;
constexpr unsigned kSlotSetMulticastList  = 365;
constexpr unsigned kSlotSetPromiscMode    = 366;

/* IOEthernetInterface slots (26C5035r net-ether-26C5035r.json). */
constexpr unsigned kIfaceSlotGetMetaClass  = 7;
constexpr unsigned kIfaceSlotNewUserClient = 245;
constexpr unsigned kIfaceSlotInit          = 273;
constexpr unsigned kIfaceSlotGetNamePrefix = 282;
constexpr unsigned kIfaceSlotGetUnitNumber = 289;
constexpr unsigned kIfaceSlotPerformCmd    = 306;
constexpr unsigned kIfaceSlotGetIfnet      = 307;
constexpr unsigned kIfaceSlotAttachDLL     = 314;

constexpr uint32_t kIONetworkFeatureNoBSDWait = 0x00000001u;
constexpr uint32_t kIONetworkLinkValid        = 0x00000001u;
constexpr uint32_t kIONetworkLinkActive       = 0x00000002u;
constexpr uint32_t kIOReturnOutputSuccess     = 0x00000000u;
constexpr uint32_t kIOReturnOutputDropped     = 0x00000002u;
constexpr uint32_t kIOMediumIEEE80211Auto     = 0x00000080u; /* IFM_IEEE80211 | IFM_AUTO */

struct Tb710fuWifiNetObj {
    uint8_t familyStorage[TB710FU_WIFI_INSTANCE_SIZE];
    IOService *iface;
    const void *medium;
    uint8_t mac[6];
    uint8_t enabled;
    uint8_t isAwdl;
};
static_assert(offsetof(Tb710fuWifiNetObj, iface) == TB710FU_WIFI_INSTANCE_SIZE,
              "Family storage must match 26C5035r IOEthernetController instance size");

struct Tb710fuWifiIfaceObj {
    uint8_t familyStorage[TB710FU_WIFI_IFACE_INSTANCE_SIZE];
    uint64_t isAwdl;
};
static_assert(offsetof(Tb710fuWifiIfaceObj, isAwdl) == TB710FU_WIFI_IFACE_INSTANCE_SIZE,
              "Interface storage must match 26C5035r IOEthernetInterface instance size");

class AdoptedMetaClass final : public OSMetaClass {
public:
    static void *operator new(size_t, void *p) noexcept { return p; }
    AdoptedMetaClass(const char *name, const OSMetaClass *superClass, unsigned int size)
        : OSMetaClass(name, superClass, size) {}
    OSObject *alloc() const override { return nullptr; }
};

alignas(AdoptedMetaClass) unsigned char gWifiNetMetaStorage[sizeof(AdoptedMetaClass)];
alignas(AdoptedMetaClass) unsigned char gWifiIfaceMetaStorage[sizeof(AdoptedMetaClass)];
const OSMetaClass *gWifiNetMeta;
const OSMetaClass *gWifiIfaceMeta;
uintptr_t gFamilySlide;
const volatile uint64_t *gLiveFamilyVtable;
const volatile uint64_t *gLiveIfaceVtable;
uint64_t gAdoptedVtable[TB710FU_WIFI_SLOT_COUNT];
uint64_t gAdoptedIfaceVtable[TB710FU_WIFI_IFACE_SLOT_COUNT];
Tb710fuWifiNetObj *volatile gActiveController;
Tb710fuWifiNetObj *volatile gAwdlController;
uint8_t gRadioMac[6];
bool gHasRadioMac;
volatile bool gWifiLinkUp;
volatile uint64_t gWifiLinkBaud;

bool canonicalKernelVa(uintptr_t addr)
{
    return (addr >> 48) == 0xffffull && (addr & 1u) == 0;
}

template <typename Fn>
Fn familySlot(unsigned slot)
{
    const volatile uint64_t *entryPtr = &gLiveFamilyVtable[slot];
    uintptr_t signedEntry = (uintptr_t)entryPtr[0];
    uint16_t div = tb710fu_wifi_slot_diversity[slot];
    void *resigned = ptrauth_auth_and_resign(
        (void *)signedEntry,
        ptrauth_key_function_pointer,
        ptrauth_blend_discriminator((void *)(uintptr_t)entryPtr, div),
        ptrauth_key_function_pointer,
        0);
    return reinterpret_cast<Fn>(resigned);
}

template <typename Fn>
Fn ifaceSlot(unsigned slot)
{
    const volatile uint64_t *entryPtr = &gLiveIfaceVtable[slot];
    uintptr_t signedEntry = (uintptr_t)entryPtr[0];
    uint16_t div = tb710fu_wifi_iface_slot_diversity[slot];
    void *resigned = ptrauth_auth_and_resign(
        (void *)signedEntry,
        ptrauth_key_function_pointer,
        ptrauth_blend_discriminator((void *)(uintptr_t)entryPtr, div),
        ptrauth_key_function_pointer,
        0);
    return reinterpret_cast<Fn>(resigned);
}

template <typename Fn>
Fn familyFunc(uintptr_t unslidVa)
{
    return reinterpret_cast<Fn>(
        ptrauth_sign_unauthenticated((void *)(unslidVa + gFamilySlide), ptrauth_key_function_pointer, 0));
}

void installOverride(unsigned slot, void *fn)
{
    uint16_t div = tb710fu_wifi_slot_diversity[slot];
    void *raw = ptrauth_strip(fn, ptrauth_key_function_pointer);
    void *signedPtr = ptrauth_sign_unauthenticated(
        raw,
        ptrauth_key_function_pointer,
        ptrauth_blend_discriminator((void *)&gAdoptedVtable[slot], div));
    gAdoptedVtable[slot] = (uint64_t)(uintptr_t)signedPtr;
}

void installIfaceOverride(unsigned slot, void *fn)
{
    uint16_t div = tb710fu_wifi_iface_slot_diversity[slot];
    void *raw = ptrauth_strip(fn, ptrauth_key_function_pointer);
    void *signedPtr = ptrauth_sign_unauthenticated(
        raw,
        ptrauth_key_function_pointer,
        ptrauth_blend_discriminator((void *)&gAdoptedIfaceVtable[slot], div));
    gAdoptedIfaceVtable[slot] = (uint64_t)(uintptr_t)signedPtr;
}

void deriveBoardMac(uint8_t out[6])
{
    uint64_t seed = 0x5442373130465700ull;
    IORegistryEntry *chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane);
    if (chosen) {
        OSData *id = OSDynamicCast(OSData, chosen->getProperty("unique-chip-id"));
        if (id && id->getLength() >= sizeof(seed)) {
            uint64_t chip = 0;
            memcpy(&chip, id->getBytesNoCopy(), sizeof(chip));
            if (chip != 0) seed = chip ^ 0x5749464930313130ull;
        }
        chosen->release();
    }
    uint64_t h = 0xcbf29ce484222325ull;
    for (unsigned i = 0; i < 8; ++i) h = (h ^ ((seed >> (8 * i)) & 0xffu)) * 0x100000001b3ull;
    for (unsigned i = 0; i < 6; ++i) out[i] = (uint8_t)(h >> (8 * i));
    out[0] = (uint8_t)((out[0] & 0xfeu) | 0x02u);
}

/* ---- IOEthernetInterface (Wi-Fi) overrides ---- */

const OSMetaClass *iface_getMetaClass(const void *)
{
    return gWifiIfaceMeta;
}

bool isAwdlIface(const void *self) { return reinterpret_cast<const Tb710fuWifiIfaceObj *>(self)->isAwdl != 0; }

const char *iface_getNamePrefix(const void *self) { return isAwdlIface(self) ? "awdl" : "en"; }

SInt32 iface_performCommand(void *self, void *controller, unsigned long cmd, void *arg0, void *arg1)
{
    if (cmd == TB_SIOCSA80211 || cmd == TB_SIOCGA80211) {
        const bool isAwdl = isAwdlIface(self);
        int (*request)(unsigned long, void *) = isAwdl ? gAwdlRequest : gWifiRequest;
        if (!request || !arg1) return ENXIO;
        if (!isAwdl && gAwdlEnabled) {
            sheng_apple80211req_wire *rq = static_cast<sheng_apple80211req_wire *>(arg1);
            if (cmd == TB_SIOCSA80211 && rq->req_type == SHENG_A80211_IOC_VIRTUAL_IF_CREATE) {
                uint32_t role = static_cast<uint32_t>(rq->req_val);
                if (rq->req_data && rq->req_len >= 16) {
                    if (copyin(rq->req_data + 12, &role, sizeof role) != 0) return EFAULT;
                }
                return (role == SHENG_A80211_VIRT_ROLE_AWDL) ? 0 : EOPNOTSUPP;
            }
            if (cmd == TB_SIOCSA80211 &&
                (rq->req_type == SHENG_A80211_IOC_VIRTUAL_IF_DELETE ||
                 rq->req_type == SHENG_A80211_IOC_GATEWAY_ADDRESS)) {
                return 0;
            }
            if (cmd == TB_SIOCGA80211 && rq->req_type == SHENG_A80211_IOC_CARD_CAPS) {
                const uint32_t userCap = rq->req_len;
                const SInt32 rc = request(cmd, arg1);
                if (rc == 0 && rq->req_data && userCap >= 5) {
                    uint8_t caps[SHENG_A80211_CAPS_EXT_BYTES] = {};
                    const uint32_t have = rq->req_len < sizeof caps ? rq->req_len : static_cast<uint32_t>(sizeof caps);
                    const uint32_t want = userCap >= sizeof caps ? static_cast<uint32_t>(sizeof caps)
                                                                 : (have < userCap ? have : userCap);
                    if (have > 0 && copyin(rq->req_data, caps, have) == 0) {
                        caps[4] |= 0x01u;
                        caps[9] &= static_cast<uint8_t>(~0x01u);
                        if (copyout(caps, rq->req_data, want) == 0) rq->req_len = want;
                    }
                }
                return rc;
            }
        }
        return request(cmd, arg1);
    }
    typedef SInt32 (*PerformFn)(void *, void *, unsigned long, void *, void *);
    return ifaceSlot<PerformFn>(kIfaceSlotPerformCmd)(self, controller, cmd, arg0, arg1);
}

IOReturn iface_newUserClient(void *self, task_t owningTask, void *securityID, UInt32 type, IOUserClient **handler)
{
    if (type != 0) {
        typedef IOReturn (*NewUcFn)(void *, task_t, void *, UInt32, IOUserClient **);
        return ifaceSlot<NewUcFn>(kIfaceSlotNewUserClient)(self, owningTask, securityID, type, handler);
    }
    const bool isAwdl = isAwdlIface(self);
    if (!(isAwdl ? gAwdlKernelRequest : gWifiKernelRequest)) return kIOReturnNotReady;
    IOService *svc = reinterpret_cast<IOService *>(self);
    Tb710fuWifiUserClient *client = OSTypeAlloc(Tb710fuWifiUserClient);
    if (!client || !client->initWithTask(owningTask, securityID, type)) {
        OSSafeReleaseNULL(client);
        return kIOReturnNoMemory;
    }
    client->setIsAwdl(isAwdl);
    if (!client->attach(svc)) {
        client->release();
        return kIOReturnError;
    }
    if (!client->start(svc)) {
        client->detach(svc);
        client->release();
        return kIOReturnError;
    }
    *handler = client;
    return kIOReturnSuccess;
}

IOReturn iface_attachToDataLinkLayer(void *self, IOOptionBits options, void *parameter)
{
    typedef bool (*SetSubTypeFn)(void *, uint32_t);
    familyFunc<SetSubTypeFn>(TB710FU_WIFI_SET_SUBTYPE_VA)(self, IFNET_SUBFAMILY_WIFI);
    typedef IOReturn (*AttachDllFn)(void *, IOOptionBits, void *);
    const IOReturn result = ifaceSlot<AttachDllFn>(kIfaceSlotAttachDLL)(self, options, parameter);
    if (result == kIOReturnSuccess) {
        typedef const char *(*PrefixFn)(const void *);
        typedef uint16_t (*UnitFn)(const void *);
        const char *prefix = isAwdlIface(self) ? "awdl" : ifaceSlot<PrefixFn>(kIfaceSlotGetNamePrefix)(self);
        const uint16_t unit = ifaceSlot<UnitFn>(kIfaceSlotGetUnitNumber)(self);
        char name[16];
        snprintf(name, sizeof(name), "%s%u", prefix ? prefix : "en", (unsigned)unit);
        reinterpret_cast<IOService *>(self)->setProperty("IOInterfaceName", name);
        printf("TB710FU WifiNet: attachToDataLinkLayer %s (IFNET_SUBFAMILY_WIFI)\n", name);
        if (isAwdlIface(self)) {
            constexpr uint32_t kAwdlEflags =
                kShengIfefLocalnetPrivate | kShengIfefIpv6Nd6Alt |
                kShengIfefRestrictedRecv | kShengIfefAwdl | kShengIfefNoAckPri;
            static_assert(kAwdlEflags == 0x003e0000u, "AWDL eflags mask");
            typedef ifnet_t (*GetIfnetFn)(const void *);
            ifnet_t ifp = ifaceSlot<GetIfnetFn>(kIfaceSlotGetIfnet)(self);
            const errno_t err = ifp ? ifnet_set_eflags(ifp, kAwdlEflags, kAwdlEflags) : ENXIO;
            if (err) printf("TB710FU WifiNet: %s extended flags failed (%d)\n", name, (int)err);
        }
    }
    return result;
}

void *wifi_createInterface(void *self)
{
    Tb710fuWifiIfaceObj *iface = (Tb710fuWifiIfaceObj *)OSObject::operator new(sizeof(Tb710fuWifiIfaceObj));
    if (!iface) return nullptr;
    memset(iface, 0, sizeof(Tb710fuWifiIfaceObj));
    typedef void (*IfaceC2Fn)(void *, const OSMetaClass *);
    familyFunc<IfaceC2Fn>(TB710FU_WIFI_IFACE_C2_VA)(iface, gWifiIfaceMeta);
    void *signedVptr = ptrauth_sign_unauthenticated(
        (void *)gAdoptedIfaceVtable, ptrauth_key_cxx_vtable_pointer,
        ptrauth_blend_discriminator((void *)iface, kMetaClassBaseDiversity));
    memcpy(iface, &signedVptr, sizeof(signedVptr));
    iface->isAwdl = reinterpret_cast<Tb710fuWifiNetObj *>(self)->isAwdl;
    typedef bool (*IfaceInitFn)(void *, void *);
    if (!ifaceSlot<IfaceInitFn>(kIfaceSlotInit)(iface, self)) {
        reinterpret_cast<OSObject *>(iface)->release();
        return nullptr;
    }
    return iface;
}

/* ---- IOEthernetController overrides ---- */

const OSMetaClass *wifi_getMetaClass(const void *) { return gWifiNetMeta; }
uint32_t wifi_getFeatures(const void *) { return kIONetworkFeatureNoBSDWait; }

IOReturn wifi_getHardwareAddress(void *self, void *out)
{
    if (!self || !out) return kIOReturnBadArgument;
    Tb710fuWifiNetObj *obj = reinterpret_cast<Tb710fuWifiNetObj *>(self);
    memcpy(out, obj->mac, sizeof(obj->mac));
    return kIOReturnSuccess;
}

/* TB321FU: AirDrop's interface takes a new address when macOS asks for one, as on every Apple device: each time the link was off. Apple's default
 * refuses. With one address for good, a Mac's rapportd kept its verdict "no route" about our address and port from the last time the link went down
 * (Network.framework keeps it while an old connection lingers) and gave up 20 ms after it had found us. en0 keeps its address. */
IOReturn wifi_setHardwareAddress(void *self, const void *in)
{
    if (!self || !in) return kIOReturnBadArgument;
    Tb710fuWifiNetObj *obj = reinterpret_cast<Tb710fuWifiNetObj *>(self);
    const uint8_t *mac = static_cast<const uint8_t *>(in);
    if (!obj->isAwdl) return kIOReturnUnsupported;
    if ((mac[0] & 1u) || !(mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5])) return kIOReturnBadArgument;
    memcpy(obj->mac, mac, sizeof(obj->mac));
    sheng_wifi_awdl_set_mac(mac);
    return kIOReturnSuccess;
}

void applyLink(Tb710fuWifiNetObj *obj, bool up)
{
    if (!obj || !gLiveFamilyVtable) return;
    typedef bool (*SetLinkFn)(void *, uint32_t, const void *, uint64_t, void *);
    SetLinkFn setLink = familySlot<SetLinkFn>(kSlotSetLinkStatus);
    if (up) {
        setLink(obj, kIONetworkLinkValid | kIONetworkLinkActive, obj->medium, 1000000000ULL, nullptr);
    } else {
        setLink(obj, kIONetworkLinkValid, nullptr, 0ULL, nullptr);
    }
    if (obj->iface && gLiveIfaceVtable) {
        typedef ifnet_t (*GetIfnetFn)(const void *);
        ifnet_t ifp = ifaceSlot<GetIfnetFn>(kIfaceSlotGetIfnet)(obj->iface);
        if (ifp) (void)ifnet_set_link_quality(ifp, up ? 100 : -2);
    }
}

IOReturn wifi_enable(void *self, void *)
{
    Tb710fuWifiNetObj *obj = reinterpret_cast<Tb710fuWifiNetObj *>(self);
    obj->enabled = 1;
    if (obj->isAwdl) sheng_wifi_awdl_radio_power(1);
    applyLink(obj, obj->isAwdl ? (gAwdlOutput && gAwdlLink) : gWifiLinkUp);
    return kIOReturnSuccess;
}

IOReturn wifi_disable(void *self, void *)
{
    Tb710fuWifiNetObj *obj = reinterpret_cast<Tb710fuWifiNetObj *>(self);
    obj->enabled = 0;
    applyLink(obj, false);
    if (obj->isAwdl) sheng_wifi_awdl_radio_power(0);
    return kIOReturnSuccess;
}

uint32_t wifi_outputPacket(void *self, void *mbuf, void *)
{
    if (mbuf && reinterpret_cast<Tb710fuWifiNetObj *>(self)->isAwdl) {
        if (int (*output)(mbuf_t) = gAwdlOutput) return (uint32_t)output(reinterpret_cast<mbuf_t>(mbuf));
        typedef void (*FreePktFn)(void *, void *, uint32_t);
        familySlot<FreePktFn>(kSlotFreePacket)(self, mbuf, 0);
        return ENOBUFS;
    }
    if (mbuf) {
        if (int (*output)(mbuf_t) = gWifiOutput) {
            output(reinterpret_cast<mbuf_t>(mbuf));
            return kIOReturnOutputSuccess;
        }
        typedef void (*FreePktFn)(void *, void *, uint32_t);
        familySlot<FreePktFn>(kSlotFreePacket)(self, mbuf, 0);
        return kIOReturnOutputDropped;
    }
    return kIOReturnOutputSuccess;
}

IOReturn wifi_setMulticastMode(void *, bool) { return kIOReturnSuccess; }
IOReturn wifi_setMulticastList(void *, void *, uint32_t) { return kIOReturnSuccess; }
IOReturn wifi_setPromiscuousMode(void *, bool) { return kIOReturnSuccess; }

bool wifi_start(void *self, IOService *provider)
{
    Tb710fuWifiNetObj *obj = reinterpret_cast<Tb710fuWifiNetObj *>(self);
    IOService *svc = reinterpret_cast<IOService *>(self);
    if (gHasRadioMac) memcpy(obj->mac, gRadioMac, sizeof(obj->mac));
    else deriveBoardMac(obj->mac);
    /* Ath12kWifi nw_p2p_derive_mac(primary, 1) */
    if (obj->isAwdl) obj->mac[0] = (uint8_t)(((obj->mac[0] ^ 0x04u) & 0xfcu) | 0x02u);
    printf("TB710FU WifiNet: start MAC %02x:%02x:%02x:%02x:%02x:%02x\n",
           obj->mac[0], obj->mac[1], obj->mac[2], obj->mac[3], obj->mac[4], obj->mac[5]);

    typedef bool (*BaseStartFn)(void *, IOService *);
    if (!familySlot<BaseStartFn>(kSlotStart)(self, provider)) {
        printf("TB710FU WifiNet: base IONetworkController::start failed\n");
        return false;
    }

    /* Publish IEEE 802.11 medium and select it so SIOCGIFMEDIA reports ifm_current=IFM_IEEE80211
     * even before link-up; wifip2pd checks (ifm_current & IFM_NMASK) == IFM_IEEE80211 on attach
     * and otherwise ignores en0, stalling airportd's WiFiP2PAWDLStateMonitor XPC for 60 s. */
    OSDictionary *media = OSDictionary::withCapacity(1);
    typedef OSObject *(*MedCreateFn)(uint32_t, uint64_t, uint32_t, uint32_t, const char *);
    typedef bool (*MedAddFn)(OSDictionary *, const OSObject *);
    typedef bool (*PubMedFn)(void *, const OSDictionary *);
    typedef bool (*SetMedFn)(void *, const OSObject *);
    OSObject *auto1g = familyFunc<MedCreateFn>(TB710FU_WIFI_MED_CREATE_VA)(
        kIOMediumIEEE80211Auto, 1000000000ULL, 0, 0, nullptr);
    if (media && auto1g && familyFunc<MedAddFn>(TB710FU_WIFI_MED_ADD_VA)(media, auto1g) &&
        familyFunc<PubMedFn>(TB710FU_WIFI_PUB_MED_VA)(self, media)) {
        (void)familyFunc<SetMedFn>(TB710FU_WIFI_SET_SEL_MED_VA)(self, auto1g);
        (void)familyFunc<SetMedFn>(TB710FU_WIFI_SET_CUR_MED_VA)(self, auto1g);
        auto1g->retain();
        obj->medium = auto1g;
    }
    OSSafeReleaseNULL(auto1g);
    OSSafeReleaseNULL(media);

    svc->setProperty("IOBuiltin", true);
    svc->setProperty("IOClassNameOverride", "IO80211Controller");

    typedef bool (*AttachIfFn)(void *, IOService **, bool);
    IOService *iface = nullptr;
    if (!familySlot<AttachIfFn>(kSlotAttachInterface)(self, &iface, false) || !iface) {
        printf("TB710FU WifiNet: attachInterface failed\n");
        return false;
    }
    obj->iface = iface;
    /* IONetworkInterface::isPrimaryInterface() answers from these two flags, and
     * airportd ignores an interface that does not claim to be the primary one:
     * it scans through it but never asks the driver to associate. The controller
     * already carries IOBuiltin; the interface needs its own copy. */
    iface->setProperty("IOBuiltin", true);
    if (obj->isAwdl) {
        iface->setProperty("IOClassNameOverride", "IO80211P2PInterface");
        iface->setProperty("IO80211VirtualInterfaceRole", "AirLink");
    } else {
        iface->setProperty("IOPrimaryInterface", true);
        iface->setProperty("IO80211InterfaceRole", "Infrastructure");
    }
    iface->setProperty("NativeSandboxGrantProcess", "airportd,sharingd,wifivelocityd,wifip2pd,rapportd");
    iface->registerService();
    printf("TB710FU WifiNet: IO80211Controller + WiFi interface registered (%p)\n", (void *)iface);
    return true;
}

void wifi_stop(void *self, IOService *provider)
{
    Tb710fuWifiNetObj *obj = reinterpret_cast<Tb710fuWifiNetObj *>(self);
    if (obj->iface) {
        typedef void (*DetachIfFn)(void *, IOService *, bool);
        familySlot<DetachIfFn>(kSlotDetachInterface)(self, obj->iface, true);
        obj->iface->release();
        obj->iface = nullptr;
    }
    typedef void (*BaseStopFn)(void *, IOService *);
    familySlot<BaseStopFn>(kSlotStop)(self, provider);
}

const OSMetaClass *findMetaClass(const char *name)
{
    const OSSymbol *sym = OSSymbol::withCString(name);
    if (!sym) return nullptr;
    const OSMetaClass *meta = OSMetaClass::getMetaClassWithName(sym);
    sym->release();
    return meta;
}

Tb710fuWifiNetObj *makeController(IOService *resources, bool isAwdl)
{
    Tb710fuWifiNetObj *obj = (Tb710fuWifiNetObj *)OSObject::operator new(sizeof(Tb710fuWifiNetObj));
    if (!obj) return nullptr;
    memset(obj, 0, sizeof(Tb710fuWifiNetObj));
    typedef void (*C2Fn)(void *, const OSMetaClass *);
    familyFunc<C2Fn>(TB710FU_WIFI_C2_VA)(obj, gWifiNetMeta);
    void *signedVptr = ptrauth_sign_unauthenticated(
        (void *)gAdoptedVtable, ptrauth_key_cxx_vtable_pointer,
        ptrauth_blend_discriminator((void *)obj, kMetaClassBaseDiversity));
    memcpy(obj, &signedVptr, sizeof(signedVptr));
    obj->isAwdl = isAwdl;
    IOService *svc = reinterpret_cast<IOService *>(obj);
    if (!svc->init() || !svc->attach(resources)) return nullptr;
    if (!svc->start(resources)) { svc->detach(resources); return nullptr; }
    svc->registerService();
    return obj;
}

void wifiNetWorker(void *, wait_result_t)
{
    const OSMetaClass *ioEthMeta = findMetaClass("IOEthernetController");
    if (!ioEthMeta) {
        OSReturn loaded = OSKextLoadKextWithIdentifier("com.apple.iokit.IONetworkingFamily");
        printf("TB710FU WifiNet: IONetworkingFamily load=%x\n", loaded);
        ioEthMeta = findMetaClass("IOEthernetController");
    }
    const OSMetaClass *ioIfaceMeta = findMetaClass("IOEthernetInterface");
    if (!ioEthMeta || !ioIfaceMeta) {
        printf("TB710FU WifiNet: IOEthernetController/Interface metaclass missing\n");
        thread_terminate(current_thread());
        return;
    }
    if (ioEthMeta->getClassSize() != TB710FU_WIFI_INSTANCE_SIZE ||
        ioIfaceMeta->getClassSize() != TB710FU_WIFI_IFACE_INSTANCE_SIZE) {
        printf("TB710FU WifiNet: size mismatch ctrl=0x%x iface=0x%x\n",
               ioEthMeta->getClassSize(), ioIfaceMeta->getClassSize());
        thread_terminate(current_thread());
        return;
    }
    const uintptr_t slide = (uintptr_t)ioEthMeta - TB710FU_WIFI_METACLASS_VA;
    if ((slide & 0x3fffull) != 0 ||
        (uintptr_t)ioIfaceMeta - TB710FU_WIFI_IFACE_METACLASS_VA != slide) {
        printf("TB710FU WifiNet: slide mismatch %llx\n", (unsigned long long)slide);
        thread_terminate(current_thread());
        return;
    }
    gFamilySlide = slide;

    const volatile uint64_t *liveVtable = (const volatile uint64_t *)(TB710FU_WIFI_VTABLE_VA + slide);
    const volatile uint64_t *liveIfaceVtable = (const volatile uint64_t *)(TB710FU_WIFI_IFACE_VTABLE_VA + slide);
    gLiveFamilyVtable = liveVtable;
    gLiveIfaceVtable = liveIfaceVtable;

    void *modHandle = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    tb710fu_wifi_net_static_init();
    gWifiNetMeta = new (gWifiNetMetaStorage) AdoptedMetaClass(
        "Tb710fuWifiNet", ioEthMeta, (unsigned int)sizeof(Tb710fuWifiNetObj));
    gWifiIfaceMeta = new (gWifiIfaceMetaStorage) AdoptedMetaClass(
        "Tb710fuWifiInterface", ioIfaceMeta, (unsigned int)sizeof(Tb710fuWifiIfaceObj));
    OSReturn postStatus = OSMetaClass::postModLoad(modHandle);
    printf("TB710FU WifiNet: metaclasses ready postModLoad=%x slide=%llx\n",
           postStatus, (unsigned long long)slide);

    for (unsigned s = 0; s < TB710FU_WIFI_SLOT_COUNT; ++s) {
        uint16_t div = tb710fu_wifi_slot_diversity[s];
        void *resigned = ptrauth_auth_and_resign(
            (void *)(uintptr_t)liveVtable[s], ptrauth_key_function_pointer,
            ptrauth_blend_discriminator((void *)(uintptr_t)&liveVtable[s], div),
            ptrauth_key_function_pointer,
            ptrauth_blend_discriminator((void *)&gAdoptedVtable[s], div));
        gAdoptedVtable[s] = (uint64_t)(uintptr_t)resigned;
    }
    installOverride(kSlotGetMetaClass,     (void *)&wifi_getMetaClass);
    installOverride(kSlotStart,            (void *)&wifi_start);
    installOverride(kSlotStop,             (void *)&wifi_stop);
    installOverride(kSlotOutputPacket,     (void *)&wifi_outputPacket);
    installOverride(kSlotGetFeatures,      (void *)&wifi_getFeatures);
    installOverride(kSlotEnable,           (void *)&wifi_enable);
    installOverride(kSlotDisable,          (void *)&wifi_disable);
    installOverride(kSlotCreateInterface,  (void *)&wifi_createInterface);
    installOverride(kSlotGetHwAddress,     (void *)&wifi_getHardwareAddress);
    installOverride(kSlotSetHwAddress,     (void *)&wifi_setHardwareAddress);
    installOverride(kSlotSetMulticastMode, (void *)&wifi_setMulticastMode);
    installOverride(kSlotSetMulticastList, (void *)&wifi_setMulticastList);
    installOverride(kSlotSetPromiscMode,   (void *)&wifi_setPromiscuousMode);

    for (unsigned s = 0; s < TB710FU_WIFI_IFACE_SLOT_COUNT; ++s) {
        uint16_t div = tb710fu_wifi_iface_slot_diversity[s];
        void *resigned = ptrauth_auth_and_resign(
            (void *)(uintptr_t)liveIfaceVtable[s], ptrauth_key_function_pointer,
            ptrauth_blend_discriminator((void *)(uintptr_t)&liveIfaceVtable[s], div),
            ptrauth_key_function_pointer,
            ptrauth_blend_discriminator((void *)&gAdoptedIfaceVtable[s], div));
        gAdoptedIfaceVtable[s] = (uint64_t)(uintptr_t)resigned;
    }
    installIfaceOverride(kIfaceSlotGetMetaClass,  (void *)&iface_getMetaClass);
    installIfaceOverride(kIfaceSlotGetNamePrefix, (void *)&iface_getNamePrefix);
    installIfaceOverride(kIfaceSlotNewUserClient, (void *)&iface_newUserClient);
    installIfaceOverride(kIfaceSlotPerformCmd,    (void *)&iface_performCommand);
    installIfaceOverride(kIfaceSlotAttachDLL,     (void *)&iface_attachToDataLinkLayer);

    IOService *resources = IOService::getResourceService();
    for (unsigned tries = 0; !resources && tries < 50; ++tries) {
        IOSleep(100);
        resources = IOService::getResourceService();
    }
    Tb710fuWifiNetObj *obj = resources ? makeController(resources, false) : nullptr;
    if (!obj) {
        printf("TB710FU WifiNet: attach/start failed\n");
        thread_terminate(current_thread());
        return;
    }
    gActiveController = obj;
    unsigned awdl = 1;
    (void)PE_parse_boot_argn("awdl", &awdl, sizeof(awdl));
    if (awdl == 1) {
        gAwdlController = makeController(resources, true);
        gAwdlEnabled = gAwdlController != nullptr;
        if (!gAwdlEnabled) printf("TB710FU WifiNet: awdl0 controller not started\n");
    }
    native_tb710fu_wifi_stats[15] = 1;
    printf("TB710FU WifiNet: controller ready (%p)\n", (void *)obj);
    thread_terminate(current_thread());
}

} /* namespace */

extern "C" void tb710fu_wifi_net_start(void)
{
    if (gActiveController) return;
    thread_t thread = nullptr;
    if (kernel_thread_start(wifiNetWorker, nullptr, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
        printf("TB710FU WifiNet: worker started\n");
    }
}

extern "C" void tb710fu_wifi_net_start_mac(const uint8_t mac[6])
{
    if (mac) {
        memcpy(gRadioMac, mac, 6);
        gHasRadioMac = true;
    }
    tb710fu_wifi_net_start();
}

extern "C" void tb710fu_wifi_net_set_link(int up, uint64_t baud)
{
    gWifiLinkUp = (up != 0);
    gWifiLinkBaud = baud ? baud : (up ? 300000000ULL : 0ULL);
    Tb710fuWifiNetObj *obj = gActiveController;
    if (obj && obj->enabled) applyLink(obj, gWifiLinkUp);
}

extern "C" void tb710fu_wifi_net_rx(const uint8_t *eth, size_t len)
{
    (void)eth;
    (void)len;
}

/* Bridge hooks consumed by Tb710fuWifiApple80211.cpp (WifiNet.cpp, SHENG_WIFI_ETHERNET=1). */
extern "C" bool sheng_ethernet_wifi_attach(int (*output)(mbuf_t), int (*request)(unsigned long, void *),
                                           int (*kernelRequest)(unsigned long, void *, void *, uint32_t))
{
    Tb710fuWifiNetObj *obj = gActiveController;
    if (!obj || !output) return false;
    gWifiLinkUp = false;
    gWifiRequest = request;
    gWifiKernelRequest = kernelRequest;
    gWifiOutput = output;
    if (obj->enabled) applyLink(obj, false);
    if (obj->iface) {
        static_cast<IOService *>(obj->iface)->registerService();
    }
    printf("TB710FU WifiNet: Apple80211 attached to %p (re-registered en0)\n", (void *)obj);
    return true;
}

extern "C" void sheng_ethernet_wifi_link(bool up)
{
    gWifiLinkUp = up;
    Tb710fuWifiNetObj *obj = gActiveController;
    if (obj && obj->enabled) applyLink(obj, up);
}

extern "C" ifnet_t sheng_ethernet_ifnet(void)
{
    Tb710fuWifiNetObj *obj = gActiveController;
    if (!obj || !obj->iface || !gLiveIfaceVtable) return nullptr;
    typedef ifnet_t (*GetIfnetFn)(const void *);
    return ifaceSlot<GetIfnetFn>(kIfaceSlotGetIfnet)(obj->iface);
}

/* awdl0: hooks of WifiAwdl.cpp, as in UniXNU-sheng ShengEthernet.cpp. */
extern "C" bool sheng_ethernet_awdl_attach(int (*output)(mbuf_t), int (*request)(unsigned long, void *),
                                           int (*kernelRequest)(unsigned long, void *, void *, uint32_t))
{
    Tb710fuWifiNetObj *obj = gAwdlController;
    if (!obj || !output) return false;
    gAwdlLink = false;
    gAwdlRequest = request;
    gAwdlKernelRequest = kernelRequest;
    gAwdlOutput = output;
    if (obj->enabled) applyLink(obj, false);
    if (obj->iface) obj->iface->registerService();
    return true;
}

extern "C" void sheng_ethernet_awdl_link(bool up)
{
    gAwdlLink = up;
    Tb710fuWifiNetObj *obj = gAwdlController;
    if (obj && obj->enabled) applyLink(obj, up);
}

extern "C" ifnet_t sheng_ethernet_awdl_ifnet(void)
{
    Tb710fuWifiNetObj *obj = gAwdlController;
    if (!obj || !obj->iface || !gLiveIfaceVtable) return nullptr;
    typedef ifnet_t (*GetIfnetFn)(const void *);
    return ifaceSlot<GetIfnetFn>(kIfaceSlotGetIfnet)(obj->iface);
}

extern "C" bool sheng_ethernet_awdl_mac(uint8_t out[6])
{
    Tb710fuWifiNetObj *obj = gAwdlController;
    if (!obj || !out) return false;
    memcpy(out, obj->mac, sizeof(obj->mac));
    return true;
}

extern "C" void sheng_ethernet_awdl_post_event(uint32_t code, const void *payload, size_t length)
{
    IOLock *lock = gAwdlEventPipeLock;
    if (!lock) return;
    clock_sec_t sec = 0;
    clock_usec_t usec = 0;
    clock_get_calendar_microtime(&sec, &usec);
    IOLockLock(lock);
    for (Tb710fuWifiUserClient *c = gAwdlEventPipeClients; c; c = c->nextEventPipeClient()) {
        c->pushAwdlEventLocked(code, payload, length, static_cast<uint64_t>(sec), static_cast<uint64_t>(usec));
    }
    IOLockUnlock(lock);
}

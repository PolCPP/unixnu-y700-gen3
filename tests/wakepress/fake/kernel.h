// Just enough of the kernel for Tb321fuSleep.cpp and Tb321fuButtons.cpp on a computer (tests/wakepress).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wunused-parameter"
extern "C" int simlog(const char *format, ...) __attribute__((__format__(__printf__, 1, 2)));
void simCounter(uint64_t &ticks, uint64_t &hz);
uint32_t hwRead(const void *reg);
void hwWrite(void *reg, uint32_t value);
struct Reg {                        // a device register: every load and store is the pretended hardware's
    uint32_t place;
    operator uint32_t() const { return hwRead(this); }
    uint32_t operator=(uint32_t v) { hwWrite(this, v); return v; }
    void operator|=(uint32_t v) { hwWrite(this, hwRead(this) | v); }
    void operator&=(uint32_t v) { hwWrite(this, hwRead(this) & v); }
};
typedef int IOReturn, kern_return_t, boolean_t, wait_result_t;
typedef uint32_t natural_t, IOOptionBits;
typedef void *event_t;
typedef struct SimThread *thread_t;
typedef size_t vm_size_t;
typedef uint32_t clock_sec_t, clock_nsec_t;
enum { KERN_SUCCESS = 0, kIOReturnSuccess = 0, kIOReturnUnsupported = -2, kIOReturnNotReady = -3 };
enum { THREAD_UNINT = 0, THREAD_AWAKENED = 0 };
#define THREAD_CONTINUE_NULL nullptr
#define NSEC_PER_SEC 1000000000ull
enum { kMillisecondScale = 1000000 };
void IOSleep(unsigned ms);
void IODelay(unsigned us);
uint64_t mach_absolute_time();
void absolutetime_to_nanoseconds(uint64_t t, uint64_t *ns);
void clock_get_calendar_nanotime(clock_sec_t *s, clock_nsec_t *ns);
void clock_interval_to_deadline(uint32_t n, uint32_t scale, uint64_t *deadline);
bool PE_parse_boot_argn(const char *, void *, size_t);
kern_return_t kernel_thread_start(void (*f)(void *, wait_result_t), void *, thread_t *);
inline void thread_deallocate(thread_t) {}
void thread_terminate(thread_t);
thread_t current_thread();
void thread_set_thread_name(thread_t, const char *);
void assert_wait(event_t, int);
void assert_wait_deadline(event_t, int, uint64_t);
void clear_wait(thread_t, int);
void thread_block(void *);
void thread_wakeup(event_t);
inline bool preemption_enabled() { return true; }
struct IOSimpleLock { int held; };
IOSimpleLock *IOSimpleLockAlloc();
void IOSimpleLockLock(IOSimpleLock *);
void IOSimpleLockUnlock(IOSimpleLock *);
enum { kIOMapAnywhere = 1, kIOMapInhibitCache = 2 };
struct IOMemoryMap { void *at; uintptr_t getVirtualAddress() { return reinterpret_cast<uintptr_t>(at); } };
struct IODeviceMemory { uint64_t base, size; static IODeviceMemory *withRange(uint64_t, uint64_t); IOMemoryMap *map(int); void release() {} };
struct IOPMrootDomain { void requestUserActive(IOPMrootDomain *, const char *); IOReturn sleepSystem(); void claimSystemWakeEvent(IOPMrootDomain *, IOOptionBits, const char *); };
struct IOService { static IOPMrootDomain *getPMRootDomain(); };
struct IONotifier {};
typedef IOReturn (*SleepHandler)(void *, void *, natural_t, IOService *, void *, vm_size_t);
IONotifier *registerSleepWakeInterest(SleepHandler, void *, void *);
IONotifier *registerPrioritySleepWakeInterest(SleepHandler, void *, void *);
enum { kIOMessageSystemWillSleep = 1, kIOMessageSystemWillPowerOn, kIOMessageSystemWillNotSleep, kIOMessageSystemHasPoweredOn, kIOMessageSystemCapabilityChange };
enum { kIOPMSystemCapabilityWillChange = 1, kIOPMSystemCapabilityDidChange = 2, kIOPMSystemCapabilityCPU = 1, kIOPMSystemCapabilityGraphics = 2 };
struct IOPMSystemCapabilityChangeParameters { uint32_t changeFlags, fromCapabilities, toCapabilities, maxWaitForReply; };
enum { kPEHaltCPU = 0, kPERestartCPU = 1, kSuccess = 0 };
typedef void *DTEntry;
int SecureDTLookupEntry(void *, const char *, DTEntry *);
int SecureDTGetProperty(DTEntry, const char *, const void **, unsigned *);
struct sysctl_req { char text[8192]; size_t used; };
struct sysctl_oid { void *oid_parent; int oid_number, oid_kind; const char *oid_name; int (*oid_handler)(struct sysctl_oid *, void *, int, struct sysctl_req *); const char *oid_fmt, *oid_descr; int oid_version; };
extern int sysctl__kern_children;
enum { OID_AUTO = -1, CTLTYPE_STRING = 3, CTLFLAG_RD = 1 << 8, CTLFLAG_LOCKED = 1 << 9, CTLFLAG_OID2 = 1 << 10, SYSCTL_OID_VERSION = 1 };
void sysctl_register_oid(struct sysctl_oid *);
int simOut(struct sysctl_req *, const void *, size_t);
#define SYSCTL_OUT(r, p, n) simOut(r, p, n)

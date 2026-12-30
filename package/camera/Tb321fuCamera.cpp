// SPDX-License-Identifier: BSD-2-Clause-Patent
// The steps of the camera bench (Tb321fuCamera.h). The memory translation is set up as for the video decoder (Tb321fuVideo.cpp).
#include <IOKit/IOLib.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <kern/clock.h>
#include <sys/errno.h>
#include "Tb321fuCamera.h"
#include "Tb321fuCameraOff.h"
#include "QcomRpmh.h"
#include "Sm8550AppsSmmu.h"
#include "ArmSmmu4KLive.h"
#include "QcomIrisMmu.h"

extern "C" {
uint32_t tb710fu_rpmh_irq_update(uintptr_t, uint32_t, uint32_t);
IOLock *tb710fu_apps_smmu_lock(void);
void native_tb321fu_rsc_lock(bool take);
}

namespace {
#define LOG(format, ...) printf("tb321fu camera: " format "\n", ##__VA_ARGS__)
struct Window { uint64_t base, size; IOMemoryMap *map; volatile uint8_t *va; };
// The camera block with its clock controller, the camera's branches in the global one, and the pins of the cameras: resets 11, 15 and 109,
// clocks 100, 101 and 103, the control buses 113 to 118, and 126, which switches their supply chip on.
Window windows[] = {
    {0x0ac00000, 0x200000, nullptr, nullptr},
    {0x00126000, 0x1000, nullptr, nullptr},
    {0x0f10b000, 0x1000, nullptr, nullptr}, {0x0f10f000, 0x1000, nullptr, nullptr}, {0x0f164000, 0x1000, nullptr, nullptr},
    {0x0f165000, 0x1000, nullptr, nullptr}, {0x0f167000, 0x1000, nullptr, nullptr}, {0x0f16d000, 0x1000, nullptr, nullptr},
    {0x0f171000, 0x6000, nullptr, nullptr}, {0x0f17e000, 0x1000, nullptr, nullptr},
};
Window rsc = {0x17a20000, 0x10000, nullptr, nullptr}, smmu = {SM8550_APPS_SMMU_BASE, SM8550_APPS_SMMU_SIZE, nullptr, nullptr};
constexpr uint64_t kCmdDb = 0x81c60000;
constexpr uint32_t kCmdDbSize = 0x20000, kRscId = 0x30200, kRscConfig = 0x800c8104, kTcsBase = 0xd00, kOwnedTcs = 2;
// What a step may ask of each supply: millivolts for the regulators (4 and 8 are their switch and mode), the number of a level or a bus word else.
// The first two carry the display too, so they never go below the level the video decoder votes for as well.
struct Supply { const char *name; uint32_t least, most; };
constexpr Supply supplies[] = {
    {"mxc.lvl", 256, 0}, {"mmcx.lvl", 256, 0}, {"ldoi2", 880, 912}, {"ldoi3", 1200, 1200}, {"smpc6", 1856, 2000}, {"ldob10", 1800, 1800},
    {"bobb1", 3008, 3984}, {"MM0", 0, 0xffffffff}, {"MM1", 0, 0xffffffff},
};
IOLock *lock;
uint8_t *database;
bool used;                                                       // something was switched since the camera's part was last off for certain; under the lock
volatile uint32_t asleep, stale;                                 // the system sleeps: no steps; the driver took the camera away: none until the device file is opened again

bool mapWindow(Window &w)
{
    if (w.va) return true;
    IODeviceMemory *memory = IODeviceMemory::withRange(w.base, w.size);
    w.map = memory ? memory->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    if (memory) memory->release();
    w.va = w.map ? reinterpret_cast<volatile uint8_t *>(w.map->getVirtualAddress()) : nullptr;
    return w.va != nullptr;
}
uint32_t rd(const Window &w, uint64_t at)
{
    uint32_t value;
    __asm__ volatile("ldr %w0, [%1]\n\tdsb ld" : "=r"(value) : "r"(w.va + at) : "memory");
    return value;
}
void wr(const Window &w, uint64_t at, uint32_t value)
{
    __asm__ volatile("str %w0, [%1]\n\tdsb sy" :: "r"(value), "r"(w.va + at) : "memory");
}
void cleanToPoc(const volatile void *start, size_t length)
{
    uint64_t ctr;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    const uintptr_t line = static_cast<uintptr_t>(4) << ((ctr >> 16) & 15);
    for (uintptr_t a = reinterpret_cast<uintptr_t>(start) & ~(line - 1); a < reinterpret_cast<uintptr_t>(start) + length; a += line)
        __asm__ volatile("dc civac, %0" :: "r"(a) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}

__attribute__((noinline)) Window *windowOf(uint64_t address)
{
    if (address & 3) return nullptr;
    for (Window &w : windows)
        if (address >= w.base && address - w.base < w.size) return mapWindow(w) ? &w : nullptr;
    return nullptr;
}

const Supply *supplyOf(const char *name, QcomRpmhResource &out)
{
    if (!database) {
        Window db = {kCmdDb, kCmdDbSize, nullptr, nullptr};
        uint8_t *copy = static_cast<uint8_t *>(IOMallocData(kCmdDbSize));
        if (!copy || !mapWindow(db)) {
            if (copy) IOFreeData(copy, kCmdDbSize);
            return nullptr;
        }
        for (uint32_t i = 0; i < kCmdDbSize; i += 4) {
            const uint32_t w = rd(db, i);
            memcpy(copy + i, &w, 4);
        }
        db.map->release();
        database = copy;
    }
    char text[9] = {};
    memcpy(text, name, 8);
    for (const Supply &s : supplies)
        if (!strncmp(s.name, text, sizeof text)) return qcom_cmd_db_find(database, kCmdDbSize, s.name, &out) ? nullptr : &s;
    return nullptr;
}

// One word through active TCS 2, polled, under the lock every user of the RSC takes; as the video decoder's votes.
int vote(uint32_t address, uint32_t value)
{
    if (!mapWindow(rsc) || rd(rsc, 0) != kRscId || rd(rsc, 0xc) != kRscConfig) return ENXIO;
    const auto layout = qcom_rsc_layout(rd(rsc, 0));
    const uint32_t bit = 1u << kOwnedTcs;
    const uint64_t tcs = kTcsBase, own = tcs + kOwnedTcs * layout.tcs_stride;
    int error = 0;
    native_tb321fu_rsc_lock(true);
    const uint32_t waitMask = rd(rsc, own + layout.wait_for_cmpl);
    if (waitMask == UINT32_MAX || (rd(rsc, tcs + layout.irq_status) & bit) || rd(rsc, own + layout.status) != 1 ||
        rd(rsc, own + layout.control) || rd(rsc, own + layout.cmd_enable)) error = EBUSY;
    else {
        QcomRpmhWrite ops[24];
        unsigned n = qcom_rpmh_active_request(&layout, kOwnedTcs, &address, &value, 1, ops, 24);
        const uint32_t irqBefore = n ? tb710fu_rpmh_irq_update(reinterpret_cast<uintptr_t>(rsc.va + tcs), bit, bit) : UINT32_MAX;
        if (!n || irqBefore == UINT32_MAX) error = EIO;
        else {
            for (unsigned i = 0; i < n; ++i) wr(rsc, tcs + ops[i].offset, ops[i].value);
            error = ETIMEDOUT;
            for (unsigned i = 0; i < 2000 && error; ++i) {
                if ((rd(rsc, tcs + layout.irq_status) & bit) && rd(rsc, own + layout.status) == 1) error = 0;
                else IODelay(10);
            }
            constexpr uint32_t done = (1u << 16) | (1u << 8);
            if (!error && (rd(rsc, own + 0x40) & done) != done) error = EIO;
            wr(rsc, own + layout.control, 1u << 16);
            n = qcom_rpmh_finish(&layout, kOwnedTcs, ops, 24);
            for (unsigned i = 0; i < n; ++i) wr(rsc, tcs + ops[i].offset, ops[i].value);
            wr(rsc, own + layout.wait_for_cmpl, waitMask);
            (void)tb710fu_rpmh_irq_update(reinterpret_cast<uintptr_t>(rsc.va + tcs), bit, irqBefore);
        }
    }
    native_tb321fu_rsc_lock(false);
    return error;
}

int supply(const tb321fu_camera_step &s)
{
    QcomRpmhResource r;
    const Supply *limits = supplyOf(s.name, r);
    if (!limits) return ENOENT;
    const unsigned slave = (r.address >> 16) & 7;
    if (slave == 3) {                                            // a level: its number in the resource's own list
        uint32_t least = 0;
        if (s.mask || s.value >= r.level_count || qcom_rpmh_level_index(&r, limits->least, &least) || s.value < least) return ERANGE;
    } else if (slave == 4) {                                     // a regulator: millivolts, switch, mode
        if (s.mask == 0 ? s.value < limits->least || s.value > limits->most : s.mask == 4 ? s.value != 1 : s.mask != 8 || s.value > 7) return ERANGE;
    } else if (slave != 5 || s.mask) return ERANGE;
    return vote(r.address + s.mask, s.value);
}

// ---- the picture memory ----
struct TablePages {
    struct Page { uint64_t physical; volatile uint64_t *mapping; } pages[64];
    size_t count;
    uint64_t limit;
    static int allocate(void *cookie, uint64_t *physical, volatile uint64_t **mapping)
    {
        auto *self = static_cast<TablePages *>(cookie);
        if (self->count == sizeof self->pages / sizeof *self->pages) return -ENOMEM;
        IOBufferMemoryDescriptor *page = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
            (IOOptionBits)kIODirectionInOut | (IOOptionBits)kIOMemoryPhysicallyContiguous, 4096, (self->limit - 1) & ~UINT64_C(4095));
        if (!page || page->prepare() != kIOReturnSuccess) { if (page) page->release(); return -ENOMEM; }
        IOByteCount length = 0;
        const uint64_t at = page->getPhysicalSegment(0, &length, kIOMemoryMapperNone);
        void *virt = page->getBytesNoCopy();
        if (!at || (at & 4095) || length < 4096 || !virt) { page->complete(); page->release(); return -ENOMEM; }
        bzero(virt, 4096);
        cleanToPoc(virt, 4096);
        self->pages[self->count++] = {at, static_cast<volatile uint64_t *>(virt)};     // kept until the next start
        *physical = at;
        *mapping = static_cast<volatile uint64_t *>(virt);
        return 0;
    }
    static volatile uint64_t *find(void *cookie, uint64_t physical)
    {
        auto *self = static_cast<TablePages *>(cookie);
        for (size_t i = 0; i < self->count; ++i)
            if (self->pages[i].physical == physical) return self->pages[i].mapping;
        return nullptr;
    }
    static int overlaps(void *cookie, uint64_t physical, uint64_t bytes)
    {
        auto *self = static_cast<TablePages *>(cookie);
        for (size_t i = 0; i < self->count; ++i)
            if (self->pages[i].physical < physical + bytes && physical < self->pages[i].physical + 4096) return 1;
        return 0;
    }
};
struct Memory {
    sm8550_apps_smmu_domain domain;
    qcom_iris_mmu mmu;
    TablePages tables;
    ArmSmmu4KTablePages provider;
    IOBufferMemoryDescriptor *buffer;
    void *bytes;
    uint32_t iova;
    uint64_t size;
    bool broken;
} *memory;
constexpr uint16_t kStreams[2] = {0x800, 0x820};                 // live.dts, msm_cam_smmu_ife: the picture writers

uint32_t smmuRead(void *, uint32_t offset) { return rd(smmu, offset); }
void smmuWrite(void *, uint32_t offset, uint32_t value) { wr(smmu, offset, value); }
int kitRead32(void *, size_t at, uint32_t *value) { if (at + 4 > smmu.size) return 1; *value = rd(smmu, at); return 0; }
int kitRead64(void *, size_t at, uint64_t *value)
{
    if (at + 8 > smmu.size || (at & 7)) return 1;
    const uint32_t lo = rd(smmu, at);
    *value = lo | uint64_t(rd(smmu, at + 4)) << 32;
    return 0;
}
int kitWrite32(void *, size_t at, uint32_t value) { if (at + 4 > smmu.size) return 1; wr(smmu, at, value); return 0; }
int kitWrite64(void *, size_t at, uint64_t value)
{
    if (at + 8 > smmu.size || (at & 7)) return 1;
    wr(smmu, at, static_cast<uint32_t>(value));
    wr(smmu, at + 4, static_cast<uint32_t>(value >> 32));
    return 0;
}
int kitBarrier(void *) { __asm__ volatile("dsb sy" ::: "memory"); return 0; }
int publish(void *, volatile uint64_t *page, size_t bytes) { cleanToPoc(page, bytes); return 0; }
void *hostAllocate(void *, size_t bytes) { return IOMallocData(bytes); }
void hostRelease(void *, void *at, size_t bytes) { IOFreeData(at, bytes); }

int makeMemory(uint32_t bytes, uint32_t *iova)
{
    if (memory) {                                                // one piece for the whole session
        *iova = memory->iova;
        return memory->broken ? EIO : bytes <= memory->size ? 0 : ENOMEM;
    }
    if (!bytes || bytes > TB321FU_CAMERA_BYTES || !mapWindow(smmu)) return EINVAL;
    bytes = (bytes + 0xfffff) & ~0xfffffu;
    memory = IONewZero(Memory, 1);
    if (!memory) return ENOMEM;
    Memory &m = *memory;
    m.broken = true;
    IOLock *smmuLock = tb710fu_apps_smmu_lock();
    if (!smmuLock) return ENXIO;
    const sm8550_apps_smmu_io io = {nullptr, smmuRead, smmuWrite};
    static const uint8_t oas[6] = {32, 36, 40, 42, 44, 48};
    IOLockLock(smmuLock);
    int rc = sm8550_apps_smmu_pick(&io, kStreams, 2, &m.domain);
    const unsigned code = (m.domain.id2 >> 4) & 15, output = code < 6 ? oas[code] : 0;
    if (!rc && !output) rc = -ENOTSUP;
    if (!rc) {
        m.tables.limit = UINT64_C(1) << output;
        m.provider = {&m.tables, TablePages::allocate, TablePages::find, TablePages::overlaps};
        const qcom_iris_mmu_memory host = {nullptr, hostAllocate, hostRelease};
        const ArmSmmu4KLiveVisibility visibility = {nullptr, publish};
        rc = qcom_iris_mmu_prepare(&m.mmu, &host, &m.provider, &visibility, output);
    }
    const ArmSmmu4KIo kit = {nullptr, (size_t)SM8550_APPS_SMMU_SIZE, kitRead32, kitRead64, kitWrite32, kitWrite64, kitBarrier};
    if (!rc) rc = qcom_iris_mmu_program(&m.mmu, &kit, m.domain.bank, m.domain.asid, 1000);
    if (!rc) {
        m.buffer = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task, (IOOptionBits)kIODirectionInOut, bytes,
                                                                  (m.tables.limit - 1) & ~UINT64_C(4095));
        rc = m.buffer && m.buffer->prepare() == kIOReturnSuccess ? 0 : -ENOMEM;
    }
    if (!rc) {
        bzero(m.buffer->getBytesNoCopy(), bytes);
        cleanToPoc(m.buffer->getBytesNoCopy(), bytes);
        const size_t most = bytes / 4096;
        qcom_iris_segment *segments = IONewData(qcom_iris_segment, most);
        size_t n = 0;
        if (!segments) rc = -ENOMEM;
        for (uint64_t at = 0; !rc && at < bytes; ++n) {
            IOByteCount length = 0;
            const addr64_t pa = m.buffer->getPhysicalSegment(at, &length, kIOMemoryMapperNone);
            if (!pa || (pa & 4095) || !length || (length & 4095) || n == most) { rc = -EFAULT; break; }
            const uint64_t take = length > bytes - at ? bytes - at : length;
            segments[n] = {pa, take};
            at += take;
        }
        if (!rc) rc = qcom_iris_mmu_map(&m.mmu, segments, n, 1u << 20, &m.iova);
        if (segments) IODeleteData(segments, qcom_iris_segment, most);
    }
    if (!rc) rc = sm8550_apps_smmu_route(&io, &m.domain);
    IOLockUnlock(smmuLock);
    LOG("memory: bank %u, %u address bits, %u bytes at %#x: %d", m.domain.bank, output, bytes, m.iova, rc);
    if (rc) return rc < 0 ? -rc : EIO;
    m.bytes = m.buffer->getBytesNoCopy();
    m.size = bytes;
    m.broken = false;
    *iova = m.iova;
    return 0;
}

// The camera's block without power or bus clock does not answer, and then the whole tablet stands still.
bool answers()
{
    const Window *const global = windowOf(camera_off::kGcc + 0x26004), *const own = windowOf(camera_off::kPower);
    const uint64_t at = camera_off::kClocks - windows[0].base;
    return global && own && rd(*global, 4) & 1 && !(rd(*own, at + 0x132bc) & 1) && (rd(*own, at + 0x13220) & 0x80000001) == 1;
}
bool leaves() { return __atomic_load_n(&asleep, __ATOMIC_SEQ_CST) | __atomic_load_n(&stale, __ATOMIC_SEQ_CST); }

int step(tb321fu_camera_step &s)
{
    Window *w = nullptr;
    if (s.code >= Tb321fuCameraRead && s.code <= Tb321fuCameraPoll) {
        w = windowOf(s.address);
        if (!w) return EFAULT;
        if (w == windows && s.address < camera_off::kClocks && !answers()) return ENODEV;
    }
    used |= s.code == Tb321fuCameraWrite || s.code == Tb321fuCameraUpdate || s.code == Tb321fuCameraSupply;
    const uint64_t at = w ? s.address - w->base : 0;
    switch (s.code) {
    case Tb321fuCameraRead:
        s.result = rd(*w, at);
        return 0;
    case Tb321fuCameraWrite:
        wr(*w, at, s.value);
        return 0;
    case Tb321fuCameraUpdate:
        wr(*w, at, s.result = (rd(*w, at) & ~s.mask) | (s.value & s.mask));
        return 0;
    case Tb321fuCameraPoll: {
        const uint32_t most = (s.result < 5000 ? s.result : 5000) * 20;
        for (uint32_t i = 0;; ++i) {
            s.result = rd(*w, at);
            if ((s.result & s.mask) == s.value) return 0;
            if (i >= most) return ETIMEDOUT;
            if (i >= 100 && leaves()) return ESTALE;
            if (i < 100) IODelay(50);
            else if (i % 20 == 0) IOSleep(1);
        }
    }
    case Tb321fuCameraWait:
        if (s.value > 2000000) return EINVAL;
        if (s.value < 1000) IODelay(s.value);
        else for (uint32_t left = (s.value + 999) / 1000; left;) {   // in parts: a sleep does not wait for it
            const uint32_t part = left > 20 ? 20 : left;
            if (leaves()) return ESTALE;
            IOSleep(part);
            left -= part;
        }
        return leaves() ? ESTALE : 0;
    case Tb321fuCameraSupply:
        return supply(s);
    case Tb321fuCameraLevel: {
        QcomRpmhResource r;
        return !supplyOf(s.name, r) ? ENOENT : qcom_rpmh_level_index(&r, s.value, &s.result) ? ERANGE : 0;
    }
    case Tb321fuCameraMemory:
        return makeMemory(s.value, &s.result);
    case Tb321fuCameraFlush:
        if (!memory || memory->broken) return ENXIO;
        if (s.address >= memory->size || s.value > memory->size - s.address) return EINVAL;
        cleanToPoc(static_cast<uint8_t *>(memory->bytes) + s.address, s.value ? s.value : memory->size - s.address);
        return 0;
    case Tb321fuCameraFault:
        if (!memory || memory->broken || s.address > 3) return ENXIO;
        s.result = rd(smmu, (memory->domain.pages + memory->domain.bank) * 4096u + (s.address ? 0x5c + 4 * s.address : 0x58));
        return 0;
    }
    return EINVAL;
}
}

extern "C" int tb321fu_camera_steps(struct tb321fu_camera_step *steps, uint32_t count, uint32_t *done)
{
    if (!lock) {
        IOLock *made = IOLockAlloc();
        if (!made) return ENOMEM;
        if (!OSCompareAndSwapPtr(nullptr, made, &lock)) IOLockFree(made);
    }
    IOLockLock(lock);
    int error = leaves() ? ESTALE : 0;
    for (*done = 0; !error && *done < count && !(error = step(steps[*done])); ++*done) {}
    IOLockUnlock(lock);
    return error;
}

extern "C" void tb321fu_camera_opened(void) { __atomic_store_n(&stale, 0u, __ATOMIC_SEQ_CST); }

namespace {
struct OffIo {                                                   // not inlined: room for code is short in this kernel
    __attribute__((noinline)) uint32_t rd(uint32_t at) { const Window *w = windowOf(at); return ::rd(*w, at - w->base); }
    __attribute__((noinline)) void wr(uint32_t at, uint32_t value) { const Window *w = windowOf(at); ::wr(*w, at - w->base, value); }
    __attribute__((noinline)) uint64_t us() { uint64_t now, ns; clock_get_uptime(&now); absolutetime_to_nanoseconds(now, &ns); return ns / 1000; }
    __attribute__((noinline)) void wait(uint32_t n) { if (n < 1000) IODelay(n); else IOSleep(n / 1000); }
};
}
// A thread, on the way into a sleep after all programs have answered, and back. False: the camera's part is still on, so the sleep must leave the paths alone.
extern "C" bool tb321fu_camera_sleep(bool going)
{
    __atomic_store_n(&asleep, going ? 1u : 0u, __ATOMIC_SEQ_CST);
    if (!going || !lock) return true;                            // no lock: nobody ever asked for a step, and who does now finds `asleep`
    IOLockLock(lock);
    bool good = true;
    if (used) {
        __atomic_store_n(&stale, 1u, __ATOMIC_SEQ_CST);
        camera_off::Took took = {};
        int answer = camera_off::NotReachable;
        bool mapped = windowOf(camera_off::kPower) && windowOf(camera_off::kGcc + 0x26004);
        for (unsigned i = 0; i < 4; ++i) mapped = mapped && windowOf(camera_off::pinLevel(i));
        OffIo io;
        if (mapped) answer = camera_off::off(io, took);
        // The display's way to the memory again as the boot firmware asked; the levels stay where the video decoder has them since the start.
        QcomRpmhResource r;
        static const struct { char name[8]; uint32_t word; } ways[] = {{"MM0", TB321FU_CAMERA_MM0}, {"MM1", TB321FU_CAMERA_MM1}};
        int votes = 0;
        for (const auto &way : ways) if (!votes) votes = supplyOf(way.name, r) ? vote(r.address, way.word) : ENOENT;
        good = answer >= 0 && !votes;
        used = !good;
        if (!good) LOG("NOT off for the sleep (%d, votes %d, network %u us): this sleep stays light", answer, votes, took.rest);
        else if (answer == camera_off::WasOff) LOG("was off already");
        else LOG("off for the sleep, network at rest in %u us, domain off in %u us", took.rest, took.off);
    }
    IOLockUnlock(lock);
    return good;
}

extern "C" void *tb321fu_camera_memory(uint64_t *bytes)
{
    if (!memory || memory->broken) return nullptr;
    *bytes = memory->size;
    return memory->bytes;
}

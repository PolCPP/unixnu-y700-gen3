#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""driver.py - package/camera/Tb321fuCamera.cpp for test/off.c on standard output: the driver's own text, but registers, the picture memory and the votes to
the power controller are the test's. Every cut must fit, or it stops."""
import os, sys
D = os.environ.get('DRIVER') or os.path.dirname(os.path.abspath(__file__)) + '/../../../package/camera/'
t = open(D + 'Tb321fuCamera.cpp').read()
def between(a, b, new):
    global t
    i = t.index(a); j = t.index(b, i); t = t[:i] + new + t[j:]
between('#include <IOKit/IOLib.h>', 'extern "C" {', '''#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include "Tb321fuCamera.h"
#include "Tb321fuCameraOff.h"
extern "C" { uint32_t model_rd(uint64_t); void model_wr(uint64_t, uint32_t); int model_vote(uint32_t, uint32_t); void model_wait(uint32_t us, int sleeps); uint64_t model_us(void); void model_lock(int); void model_say(const char *, ...); }
struct IOMemoryMap { uint64_t at; uint64_t getVirtualAddress() { return at; } void release() {} };
struct IODeviceMemory { IOMemoryMap m; static IODeviceMemory *withRange(uint64_t a, uint64_t) { return new IODeviceMemory{{a}}; } IOMemoryMap *map(int) { return &m; } void release() {} };
enum { kIOMapAnywhere = 1, kIOMapInhibitCache = 2 };
struct IOLock { int n; }; static IOLock *IOLockAlloc() { return new IOLock{}; }
static void IOLockFree(IOLock *l) { delete l; } static void IOLockLock(IOLock *l) { if (l->n++) abort(); model_lock(1); } static void IOLockUnlock(IOLock *l) { --l->n; model_lock(0); }
static bool OSCompareAndSwapPtr(void *a, void *b, IOLock **c) { if (*c != a) return false; *c = (IOLock *)b; return true; }
static void *IOMallocData(size_t n) { return calloc(1, n); } static void IOFreeData(void *p, size_t) { free(p); }
static void IODelay(uint32_t us) { model_wait(us, 0); } static void IOSleep(uint32_t ms) { model_wait(ms * 1000, 1); }
static void clock_get_uptime(uint64_t *t) { *t = model_us(); } static void absolutetime_to_nanoseconds(uint64_t t, uint64_t *ns) { *ns = t * 1000; }
#define printf model_say
constexpr uint64_t SM8550_APPS_SMMU_BASE = 0x15000000, SM8550_APPS_SMMU_SIZE = 0x100000;
struct QcomRpmhResource { uint32_t address, level_count; };
static int qcom_cmd_db_find(const uint8_t *, uint32_t, const char *name, QcomRpmhResource *r) { *r = {!strcmp(name, "MM0") ? 0x50028u : !strcmp(name, "MM1") ? 0x5002cu : strstr(name, ".lvl") ? 0x30080u : 0x40000u + (uint32_t)name[3] * 256, 16}; return 0; }
static int qcom_rpmh_level_index(const QcomRpmhResource *, uint32_t, uint32_t *n) { *n = 7; return 0; }
''')
between('extern "C" {\nuint32_t tb710fu', 'namespace {', '')
between('uint32_t rd(const Window', '__attribute__((noinline)) Window *windowOf', 'uint32_t rd(const Window &w, uint64_t at) { return model_rd((uint64_t)w.va + at); }\nvoid wr(const Window &w, uint64_t at, uint32_t v) { model_wr((uint64_t)w.va + at, v); }\nvoid cleanToPoc(const volatile void *, size_t) {}\n')
between('// One word through active TCS 2', 'int supply(', 'int vote(uint32_t address, uint32_t value) { return model_vote(address, value); }\n')
between('// ---- the picture memory ----', '// The camera\'s block without power', 'struct Memory { bool broken; uint64_t size; void *bytes; struct { uint32_t pages, bank; } domain; } *memory;\nint makeMemory(uint32_t, uint32_t *) { abort(); }\n')
sys.stdout.write(t + '\nextern "C" void driver_asks_for_sleep(void) { __atomic_store_n(&asleep, 1u, __ATOMIC_SEQ_CST); }\nextern "C" bool driver_used(void) { return used; }\nextern "C" void driver_new_start(void) { used = false; asleep = stale = 0; }\n')

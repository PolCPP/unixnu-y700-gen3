#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""latetrace.py [WS_DEVICE] [--keep FILE]     Does everything the recording of Tb321fuTrace.h promises really come, the way this tablet runs? On the Mac, half a minute.
1. Every kind in the enum has a place in the kernel's sources that writes it.
2. The real Tb321fuTraceRing.h, FingerPlay.h, screenPost, tb321fu_clocks_touched and native_legacy_vsync_observed, cut out of the sources, run here with threads in
   place of the kernel's. They are called only as on the tablet: pictures and fingers come; the display driver's own tick (event 1) never does, because macOS
   registers nobody for it ("panel ticks 0" in the log). Then: do ticks, fingers and pictures arrive, does `beat` post one place a picture, does `warm` wake its
   core, and is it silent when nothing moves or nobody asks?"""
import re, subprocess, sys, tempfile; from pathlib import Path
args = [a for a in sys.argv[1:] if a != '--keep']; keep = args.pop() if '--keep' in sys.argv else ''
D = Path(args[0] if args else Path(__file__).resolve().parent.parent).resolve(); P = D / 'package'; bad = 0
text = {f: f.read_text(errors='replace') for f in P.rglob('*') if f.suffix in ('.cpp', '.h', '.c')}
strip = lambda s: re.sub(r'//[^\n]*|/\*.*?\*/', '', s, flags=re.S)
kinds = re.findall(r'\b(kTrace[A-Z]\w*)\b', strip((P / 'power/Tb321fuTrace.h').read_text()).split('enum')[1].split('}')[0])
for k in kinds:
    where = [f.relative_to(P).as_posix() for f, s in text.items() if re.search(r'tb321fu_trace(?:_add)?\(\s*' + k + r'\b', strip(s))]
    print(f'{k:14} written in {", ".join(where) or "NO FILE: WRONG"}'); bad += not where

def cut(name, start):
    s = (P / name).read_text(); i = s.index(start); j = s.index('{', i); n = 0
    for q in range(j, len(s)):
        n += (s[q] == '{') - (s[q] == '}')
        if not n: return s[i:q + 1] + '\n'
shim = r'''
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>
#include <unistd.h>
#include <atomic>
#include <condition_variable>
#include <map>
#include <mutex>
#include <vector>
#define LOG(...) ((void)0)
typedef void *KernelThread;
#define thread_t KernelThread
#define __probable(x) (x)
#define __improbable(x) (x)
typedef int wait_result_t; typedef void *event_t;
static mach_timebase_info_data_t base_; static void baseOnce() { if (!base_.denom) mach_timebase_info(&base_); }
static void absolutetime_to_nanoseconds(uint64_t t, uint64_t *n) { baseOnce(); *n = (uint64_t)((__uint128_t)t * base_.numer / base_.denom); }
static void nanoseconds_to_absolutetime(uint64_t n, uint64_t *t) { baseOnce(); *t = (uint64_t)((__uint128_t)n * base_.denom / base_.numer); }
static void clock_timebase_info(mach_timebase_info_data_t *b) { baseOnce(); *b = base_; }
static uint64_t nsNow() { uint64_t n; absolutetime_to_nanoseconds(mach_absolute_time(), &n); return n; }
// Waits and wakes with the kernel's rule: a wake nobody waits for is lost.
static std::mutex gate; static std::condition_variable bell; static std::map<void *, uint64_t> rung; static std::atomic<uint32_t> sleeps;
static void thread_wakeup(event_t e) { { std::lock_guard l(gate); ++rung[e]; } bell.notify_all(); }
extern "C" void native_tb321fu_tasks_wait(void *e, uint64_t until)
{
    ++sleeps; std::unique_lock l(gate); const uint64_t was = rung[e];
    while (rung[e] == was) {
        const uint64_t now = mach_absolute_time(); if (until && now >= until) return;
        uint64_t left = 1000000000; if (until) absolutetime_to_nanoseconds(until - now, &left);
        if (left > 4000000) { bell.wait_for(l, std::chrono::nanoseconds(left < 1000000000 ? left - 3000000 : 1000000000)); continue; }
        l.unlock(); const uint64_t t0 = mach_absolute_time(); while (mach_absolute_time() - t0 < 200) {} l.lock();       // the kernel's wait has no slack, this Mac's has 1 to 2 ms: the end is watched for
    }
}
extern "C" void native_tb321fu_tasks_burst(uint64_t *since, uint32_t *waits) { static uint32_t w; uint64_t t; nanoseconds_to_absolutetime(76000, &t); *since = mach_absolute_time() - t; *waits = w += 2; }
extern "C" uint64_t native_tb321fu_tasks_swap_time(int *pid) { *pid = 184; return 1000; }
extern "C" void native_tb321fu_tasks_lowly(int, int) {}
extern "C" uint32_t native_tb321fu_tasks_spin(volatile uint32_t *c, uint32_t seen, uint64_t until) { while (__atomic_load_n(c, __ATOMIC_ACQUIRE) == seen) if (mach_absolute_time() >= until) return 0; return 1; }
typedef void (*Body)(void *, wait_result_t); struct Go { Body f; void *a; };
static int kernel_thread_start(Body f, void *a, thread_t *t) { pthread_t p; *t = nullptr; if (pthread_create(&p, nullptr, [](void *g) -> void * { Go go = *(Go *)g; go.f(go.a, 0); return nullptr; }, new Go{f, a})) return 1; pthread_detach(p); return KERN_SUCCESS; }
static void thread_deallocate(thread_t) {}
static thread_t current_thread() { return nullptr; }
static void thread_set_thread_name(thread_t, const char *) {}
#define thread_policy_set(...) ((void)0)
static int cpu_number() { return 7; }
#define IOMallocData malloc
typedef pthread_mutex_t IOLock; static IOLock *IOLockAlloc() { auto *m = new IOLock; pthread_mutex_init(m, nullptr); return m; } static void IOLockLock(IOLock *l) { pthread_mutex_lock(l); } static void IOLockUnlock(IOLock *l) { pthread_mutex_unlock(l); }
struct sysctl_oid; struct sysctl_req { std::vector<char> out; }; static int SYSCTL_OUT(sysctl_req *r, const void *p, size_t n) { r->out.insert(r->out.end(), (const char *)p, (const char *)p + n); return 0; }
extern "C" { volatile uint64_t native_legacy_frames[128][5]; volatile uint32_t native_legacy_frames_seen, native_legacy_vsync_events, native_legacy_vsync_hz; volatile uint64_t native_legacy_picture, native_legacy_shown; }
struct native_finger { int id, x, y; }; constexpr int kNativeTouchWidth = 1600, kNativeTouchHeight = 2560;
namespace tb321futouch { constexpr unsigned kScreenSlots = 10; struct NativeContact { uint8_t id; bool up; int x, y; }; }
static std::atomic<uint32_t> posted, still; static std::atomic<int> placed;
struct Tb321fuPointer { bool listening() { return true; } int post(tb321futouch::NativeContact *c, unsigned n, bool) { ++posted; if (n) { if (placed == c[0].y) ++still; placed = c[0].y; } return 0; } };
static Tb321fuPointer one, *screen = &one; constexpr int kIOReturnSuccess = 0;
static void tb321fu_gpu_input() {} static uint64_t gTouched, gSlow; constexpr uint64_t kTouchedMs = 700; static uint64_t msSince(uint64_t a, uint64_t b) { return b - a; } static void kick() {}
'''
main = r'''
static std::atomic<bool> moving{false}, over{false}; constexpr double kT = 8333360;       // the panel of the recording of 2026-12-31
static void compositor() { const uint64_t first = nsNow() + 3000000; double owed = 0; for (uint64_t k = 1; !over; ++k) {
    const double edge = double(first) + double(k) * kT; auto until = [](double ns) { while (double(nsNow()) < ns) usleep(double(nsNow()) + 400000 < ns ? 150 : 20); };
    until(edge + 60000 + rand() % 300000); if (owed) { native_legacy_frames[(native_legacy_frames_seen - 1) & 127][2] = nsNow() / 1000; owed = 0; }      // the driver sees it on the screen
    until(edge + 4500000); if (!moving) continue; const uint64_t at = nsNow() / 1000; tb321fu_beat_picture();
    until(edge + 6500000); volatile uint64_t *f = native_legacy_frames[native_legacy_frames_seen & 127]; f[0] = at; f[1] = nsNow() / 1000; f[2] = 0; f[3] = k * 4300; f[4] = 7; native_legacy_frames_seen = native_legacy_frames_seen + 1; owed = 1; } }
static int wrong; static void is(bool good, const char *what, double v) { printf("%-86s %7.1f %s\n", what, v, good ? "" : "WRONG"); wrong += !good; }
static uint32_t take(uint32_t from, uint32_t n[8], FILE *out) { sysctl_req r; traceSysctl(nullptr, nullptr, 0, &r); const uint32_t *h = (const uint32_t *)r.out.data(); const uint64_t (*e)[2] = (const uint64_t (*)[2])(h + 12);
    for (uint32_t i = from; i != h[2]; ++i) { const uint64_t *x = e[i % 2048]; const unsigned k = unsigned(x[1] >> 56); if (k < 8) ++n[k]; uint64_t ns; absolutetime_to_nanoseconds(x[0], &ns); if (out) fprintf(out, "E %llu %u %llu\n", ns / 1000, k, x[1] & 0xffffffffffffull); } return h[2]; }
static void swipe(unsigned rate) { uint8_t b[12] = {0, 64, 0, 112, 0, 64, 0, 16, uint8_t(800 & 255), 800 >> 8, uint8_t(rate), 1}; if (!playAsk(b)) is(false, "the kernel's finger starts", 0); }
int main(int argc, char **argv)
{
    FILE *out = argc > 1 ? fopen(argv[1], "w") : nullptr; if (out) fprintf(out, "H 1 compositor 184 warm 0 beat 0 spins 0 met 0\n");
    native_legacy_vsync_observed(4, 120); native_legacy_vsync_observed(5, 120);       // what the driver says at the start; 1 never comes
    std::thread *c = new std::thread(compositor); uint32_t n[8] = {}; moving = true; usleep(300000);
    const uint32_t quiet = sleeps; usleep(200000); is(sleeps - quiet == 0, "nobody asks: waits of our threads in 0.2 s", sleeps - quiet);
    uint32_t at = take(0, n, nullptr); usleep(150000); memset(n, 0, sizeof n); at = take(at, n, nullptr); memset(n, 0, sizeof n);
    swipe(97); usleep(1000000); at = take(at, n, out);
    is(n[1] > 105 && n[1] < 130, "recording, 1 s: ticks", n[1]); is(n[2] > 60, "recording, 1 s: fingers", n[2]); is(n[3] > 105, "recording, 1 s: pictures", n[3]); is(n[7] == 2, "recording, 1 s: the kernel's finger begins and ends", n[7]);
    for (unsigned i = 0; i < native_legacy_frames_seen && i < 100 && out; ++i) { const unsigned k = native_legacy_frames_seen - 100 + i; const volatile uint64_t *f = native_legacy_frames[k & 127]; if (f[2]) fprintf(out, "P %u %llu %llu %llu %llu 7 1\n", k, f[0], f[1], f[2], f[3]); }
    if (out) fprintf(out, "L 0 0\n"), fclose(out);
    tb321fu_beat_set(22, 1); usleep(50000); swipe(97); usleep(200000); posted = 0; still = 0; usleep(500000); const unsigned p = posted, s = still; usleep(300000);
    is(p > 52 && p < 68, "beat 1, 97 reports a second: places given in 0.5 s (60 pictures)", p); is(s <= 3, "   of these without a step", s);
    tb321fu_beat_set(22, 0); tb321fu_beat_set(21, 5); usleep(500000); is(gWarm.spins > 40, "warm 5: the core woken before a picture, in 0.5 s", gWarm.spins); is(gWarm.met * 10 >= gWarm.spins * 8, "   and awake when it began", gWarm.met);
    moving = false; usleep(200000); const uint32_t ticks = gWarm.ticks, rest = sleeps; usleep(500000); is(gWarm.ticks == ticks && sleeps == rest, "nothing moves: ticks and waits in 0.5 s", gWarm.ticks - ticks + sleeps - rest);
    moving = true; usleep(300000); is(gWarm.ticks > ticks + 20, "it moves again: ticks in 0.3 s", gWarm.ticks - ticks); over = true; c->join();
    puts(wrong ? "running it: NOT all right" : "running it: all right"); fflush(stdout); _exit(wrong != 0);
}
'''
clocks = cut('power/Tb321fuClocks.cpp', 'void tb321fu_clocks_touched(void)')
body = shim + '#include <thread>\n' + f'#include "{P}/power/Tb321fuTrace.h"\n#include "{P}/power/Tb321fuTraceRing.h"\n' + clocks + cut('Display.cpp', 'void native_legacy_vsync_observed(unsigned event, unsigned hz)') + \
    cut('input/Pointer.cpp', 'static int inPicture(') + cut('input/Pointer.cpp', 'static bool screenPost(') + f'#include "{P}/input/FingerPlay.h"\n' + main
with tempfile.TemporaryDirectory() as t:
    (Path(t) / 'run.cpp').write_text(body)
    r = subprocess.run(['clang++', '-std=c++20', '-O1', '-w', str(Path(t) / 'run.cpp'), '-o', str(Path(t) / 'run')], text=True, capture_output=True)
    if r.returncode: print(r.stderr[:3000]); bad += 1
    else: q = subprocess.run([str(Path(t) / 'run'), *([keep] if keep else [])], text=True, capture_output=True, timeout=60); print(q.stdout.rstrip()); bad += q.returncode != 0
print('latetrace: NOT all right' if bad else 'latetrace: all right'); sys.exit(bool(bad))

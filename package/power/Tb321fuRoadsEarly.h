// SPDX-License-Identifier: BSD-2-Clause-Patent
// A test, normally not built in (kEarlyRoads 0): from which moment of a start does the tablet hang when the system's inner roads (SN0 SN2 SN3) have no asker for a
// moment? The same steps as this tablet's Linux takes, one core with its interrupts masked, at a list of times after the start. Each step is written into
// the page that survives the watchdog (Tb321fuScreen.cpp's trail, words 1020 on) before it is taken; the next start prints it.
constexpr bool kEarlyRoads = false, kSleepVotesOff = true;
extern "C" boolean_t ml_set_interrupts_enabled(boolean_t enable);
namespace early_roads {
constexpr uint32_t kSlots = 0xd00, kSlot = 1, kWord = 4 * 1020;
constexpr uint32_t kTimes[] = {0, 100, 200, 350, 600, 1000, 1700, 2500, 3500, 5000, 7000, 10000, 14000, 20000, 27000, 35000, 45000, 60000};   // ms after the thread began
volatile uint32_t *gPage, *gRsc;
QcomRscLayout gLayout;
bool ask(const uint32_t *address, const uint32_t *value, unsigned n, uint32_t waits) {
    const uint32_t at = kSlots + gLayout.tcs_stride * kSlot;
    if (!(tb_load(gRsc, at + gLayout.status) & 1)) return false;
    QcomRpmhWrite w[16];
    const unsigned count = qcom_rpmh_active_request(&gLayout, kSlot, address, value, n, w, 16);
    for (unsigned i = 0; i < count; ++i) tb_store(gRsc, kSlots + w[i].offset, kSlots + w[i].offset == at + gLayout.wait_for_cmpl ? w[i].value & waits : w[i].value);
    for (unsigned k = 0; k < 2000; ++k) {
        IODelay(10);
        if (tb_load(gRsc, at + gLayout.status) & 1) return true;
    }
    return false;
}
void go(void *, wait_result_t) {
    static const uint32_t three[3] = {0x50018, 0x5001c, 0x50010}, ahead[3] = {0, 0, 0x60004001}, back[3] = {0x275edd7b, 0x275edd7b, 0x675edd7b}, none = 0x40000000, one = 0x60004001;
    uint32_t passed = 0, refused = 0;
    for (uint32_t n = 0, now = 0; n < sizeof kTimes / 4; ++n) {
        if (kTimes[n] > now) IOSleep(kTimes[n] - now);
        now = kTimes[n];
        const auto step = [&](uint32_t s) { tb_store(gPage, kWord, 0x5a000000 | n << 8 | s); __asm__ volatile("dsb sy"); };
        step(1);
        const boolean_t before = ml_set_interrupts_enabled(false);
        uint32_t good = 0;
        good |= ask(three, ahead, 3, 4) ? 1 : 0;
        step(2);
        good |= ask(three + 2, &none, 1, 1) ? 2 : 0;
        step(3);
        IODelay(1000);
        step(4);
        good |= ask(three + 2, &one, 1, 1) ? 4 : 0;
        step(5);
        good |= ask(three, back, 3, 4) ? 8 : 0;
        step(6);
        (void)ml_set_interrupts_enabled(before);
        (good == 15 ? passed : refused) |= 1u << n;
        tb_store(gPage, kWord + 4, passed), tb_store(gPage, kWord + 8, refused);
        printf("tb321fu roads: try %u, %u ms after the first: answers %x\n", n, now, good);
    }
    tb_store(gPage, kWord, 0);
    printf("tb321fu roads: the list is done, passed %x, not answered %x\n", passed, refused);
    (void)thread_terminate(current_thread());
}
// What Linux sets as it starts and the boot firmware leaves out: the clocks it calls critical (camera, picture and video: the side of the settings' network,
// and their 19.2 MHz) and how urgent the processors' door to the system network is (pineapple.c: qnm_apss_noc 2 without passing on, the others 2).
void likeLinux() {
    static const uint32_t critical[] = {0x26004, 0x26028, 0x27004, 0x27018, 0x32004, 0x32030};
    static const struct { uint32_t at, value; } doors[] = {{0x169c008, 0x01000020}, {0x1712008, 0x20}, {0x1713008, 0x20}, {0x1715008, 0x20}};
    if (volatile uint32_t *gcc = tb_clock_window(0x120000, 0x20000))
        for (const uint32_t at : critical) {
            const uint32_t was = tb_load(gcc, at - 0x20000);
            tb_store(gcc, at - 0x20000, was | 1);
            IODelay(20);
            printf("tb321fu roads: clock %05x was %08x, now %08x\n", at, was, tb_load(gcc, at - 0x20000));
        }
    for (const auto &d : doors)
        if (volatile uint32_t *door = tb_clock_window(d.at & ~0xfffu, 0x1000)) {
            const uint32_t was = tb_load(door, d.at & 0xfff);
            tb_store(door, d.at & 0xfff, (was & ~0x01000078u) | d.value);
            printf("tb321fu roads: door %07x was %08x, now %08x\n", d.at, was, tb_load(door, d.at & 0xfff));
        }
}
void start() {
    likeLinux();
    gPage = tb_clock_window(0xa23ff000, 0x1000);
    if (!gPage) return;
    if (const uint32_t was = tb_load(gPage, kWord); was >> 24 == 0x5a)
        printf("tb321fu roads: the start before hung in try %u (%u ms) at step %u; passed %x, not answered %x\n", was >> 8 & 255, kTimes[(was >> 8 & 255) % (sizeof kTimes / 4)], was & 255, tb_load(gPage, kWord + 4), tb_load(gPage, kWord + 8));
    tb_store(gPage, kWord, 0), tb_store(gPage, kWord + 4, 0), tb_store(gPage, kWord + 8, 0);
    // Linux's clock driver clears this word as it starts (gcc-sm8650.c: "Clear GDSC_SLEEP_ENA_VOTE to stop votes being auto-removed in sleep"); the boot firmware leaves it set.
    if (volatile uint32_t *gcc = tb_clock_window(0x152000, 0x1000)) {
        const uint32_t votes = tb_load(gcc, 0x14c), sleep = tb_load(gcc, 0x150);
        if (kSleepVotesOff) tb_store(gcc, 0x150, 0);
        printf("tb321fu roads: power switches asked for %x, taken away in a sleep %x, now %x\n", votes, sleep, tb_load(gcc, 0x150));
    }
    if (!kEarlyRoads || !(gRsc = tb_clock_window(0x17a20000, 0x10000))) return;
    gLayout = qcom_rsc_layout(tb_load(gRsc, 0));
    thread_t thread;
    if (kernel_thread_start(go, nullptr, &thread) == KERN_SUCCESS) thread_deallocate(thread);
}
}   // namespace early_roads

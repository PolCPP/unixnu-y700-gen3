// SPDX-License-Identifier: BSD-2-Clause-Patent
// The switches of the light sensor, the cover and the USB port. Boot arguments are nearly full, so everything can be set at run time; only root may,
// and whoever is logged in at the screen may switch the cover between off and on.
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kauth.h>
#include <sys/sysctl.h>
#include <stdbool.h>
#include <pexpert/pexpert.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <mach/thread_act.h>
#include "Tb321fuExtras.h"

volatile int32_t tb321fu_light_mode = 0, tb321fu_light_step = 35, tb321fu_light_mlux = -1;
volatile int32_t tb321fu_cover_mode = 0, tb321fu_cover_state = -1;

struct tb321fu_switch {
    volatile int32_t *value;
    int32_t least, most;
    void (*changed)(void);
    const char *name;
};
static const struct tb321fu_switch
    light_switch = {&tb321fu_light_mode, 0, 2, NULL, "light"},
    step_switch = {&tb321fu_light_step, 0, 200, NULL, "light step"},
    cover_switch = {&tb321fu_cover_mode, 0, 3, tb321fu_cover_changed, "cover"};

static int
tb321fu_set(const struct tb321fu_switch *s, int32_t value)
{
    if (value < s->least || value > s->most) {
        return EINVAL;
    }
    if (value != *s->value) {
        *s->value = value;
        printf("tb321fu %s: set to %d\n", s->name, value);
        if (s->changed) {
            s->changed();
        }
    }
    return 0;
}

static int
tb321fu_switch_sysctl SYSCTL_HANDLER_ARGS
{
#pragma unused(oidp, arg2)
    const struct tb321fu_switch *s = arg1;
    int value = *s->value, changed = 0;
    const int error = sysctl_io_number(req, value, sizeof(value), &value, &changed);
    return error || !changed ? error : tb321fu_set(s, value);
}

static int
tb321fu_cover_sysctl SYSCTL_HANDLER_ARGS
{
#pragma unused(oidp, arg1, arg2)
    int value = tb321fu_cover_mode, changed = 0;
    const bool root = kauth_cred_issuser(kauth_cred_get());
    if (req->newptr && !root && !tb321fu_console_user()) {
        return EPERM;
    }
    const int error = sysctl_io_number(req, value, sizeof(value), &value, &changed);
    if (error || !changed) {
        return error;
    }
    return !root && value != 0 && value != 3 ? EPERM : tb321fu_set(&cover_switch, value);
}

// The messages of the start before this one, kept by BootLog.c; like dmesg, only for root.
extern uint8_t *volatile tb321fu_prev_log;
extern uint32_t tb321fu_prev_log_bytes;
static int
tb321fu_prev_log_sysctl SYSCTL_HANDLER_ARGS
{
#pragma unused(oidp, arg1, arg2)
    if (!kauth_cred_issuser(kauth_cred_get())) {
        return EPERM;
    }
    uint8_t *text = __atomic_load_n(&tb321fu_prev_log, __ATOMIC_ACQUIRE);
    return text ? SYSCTL_OUT(req, text, tb321fu_prev_log_bytes) : 0;
}
SYSCTL_PROC(_kern, OID_AUTO, tb321fu_prev_log, CTLTYPE_OPAQUE | CTLFLAG_RD | CTLFLAG_LOCKED, 0, 0, tb321fu_prev_log_sysctl, "S", "the start before");
// Where on the panel macOS believes that its picture is: left, top, width, height, 16 bits each, of 1600 by 2560; 0 for all of it. The touch screen's
// reports are moved into that frame (input/Pointer.cpp), so a program that reads them itself has to take it out again.
extern volatile uint64_t native_legacy_picture;
SYSCTL_QUAD(_kern, OID_AUTO, tb321fu_picture, CTLFLAG_RD | CTLFLAG_LOCKED, __DEVOLATILE(uint64_t *, &native_legacy_picture), "the picture's place on the panel");

SYSCTL_PROC(_kern, OID_AUTO, tb321fu_light, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED, __DECONST(void *, &light_switch), 0,
    tb321fu_switch_sysctl, "I", "light sensor: 0 off, 1 measure, 2 for macOS");
SYSCTL_PROC(_kern, OID_AUTO, tb321fu_light_step, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED, __DECONST(void *, &step_switch), 0,
    tb321fu_switch_sysctl, "I", "percent the light may move unnoticed");
SYSCTL_INT(_kern, OID_AUTO, tb321fu_lux, CTLFLAG_RD | CTLFLAG_LOCKED, __DEVOLATILE(int *, &tb321fu_light_mlux), 0, "millilux");
SYSCTL_PROC(_kern, OID_AUTO, tb321fu_cover, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, 0, 0,
    tb321fu_cover_sysctl, "I", "cover: 0 off, 1 watch, 2 interrupt, 3 sleep and wake");
#if __has_include("../usb/Tb321fuUsb.h")   // without that folder there is no such switch
volatile int32_t tb321fu_usb_mode = 0;
volatile int32_t tb321fu_usb_auto = 1;
static const struct tb321fu_switch usb_switch = {&tb321fu_usb_mode, 0, 10, tb321fu_usb_changed, "usb"};
SYSCTL_PROC(_kern, OID_AUTO, tb321fu_usb, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED, __DECONST(void *, &usb_switch), 0,
    tb321fu_switch_sysctl, "I", "usb port: 0 console, 1 look, 2 accessories, 3 wake, 4 wake with supplies, 5 look at the bare port, 6 as 2 with the plug turned, 7 as 2 without USB 3");
SYSCTL_INT(_kern, OID_AUTO, tb321fu_usb_auto, CTLFLAG_RW | CTLFLAG_LOCKED, __DEVOLATILE(int *, &tb321fu_usb_auto), 0,
    "0 off, 1 the port turns to an accessory by itself, 2 also in the second socket and afresh when macOS shows no device");
#endif
SYSCTL_INT(_kern, OID_AUTO, tb321fu_cover_state, CTLFLAG_RD | CTLFLAG_LOCKED, __DEVOLATILE(int *, &tb321fu_cover_state), 0, "1 closed");

// How the cores call each other: Tb321fuExtras.h. The probe takes a moment, so it has a thread of its own; its answer is in the report and the log.
extern int armcpu_ipi_control(uint32_t what), armcpu_ipi_is_on(void);
extern unsigned armcpu_ipi_row(unsigned index, char *row, unsigned size);
static void
tb321fu_ipi_probe(void *arg, wait_result_t reason)
{
#pragma unused(arg, reason)
    (void)armcpu_ipi_control(2);
    thread_terminate(current_thread());
}

static int
tb321fu_ipi_set(int32_t value)
{
    thread_t thread = THREAD_NULL;
    if (value == 0) {
        return tb321fu_ipi_auto_set(0);      // off by hand stays off
    }
    if (value != 2) {
        return armcpu_ipi_control((uint32_t)value);
    }
    if (armcpu_ipi_is_on()) {
        return -4;
    }
    if (kernel_thread_start(tb321fu_ipi_probe, NULL, &thread) != KERN_SUCCESS) {
        return -12;
    }
    thread_deallocate(thread);
    return 0;
}

static int
tb321fu_ipi_sysctl SYSCTL_HANDLER_ARGS
{
#pragma unused(oidp, arg1, arg2)
    int value = armcpu_ipi_is_on(), changed = 0;
    if (req->newptr && !kauth_cred_issuser(kauth_cred_get()) && !tb321fu_console_user()) {
        return EPERM;
    }
    const int error = sysctl_io_number(req, value, sizeof(value), &value, &changed);
    if (error || !changed) {
        return error;
    }
    const int answer = tb321fu_ipi_set(value);
    printf("tb321fu ipi: %d, answer %d\n", value, answer);
    // Never EAGAIN: userland_sysctl calls the handler again for that one, without an end.
    return answer == 0 ? 0 : answer == -22 ? EINVAL : answer == -12 ? ENOMEM : answer == -1 ? ENOTSUP : answer == -3 ? EBUSY : ECANCELED;
}

static int
tb321fu_ipi_auto_sysctl SYSCTL_HANDLER_ARGS
{
#pragma unused(oidp, arg1, arg2)
    int value = tb321fu_ipi_auto_get(), changed = 0;
    if (req->newptr && !kauth_cred_issuser(kauth_cred_get()) && !tb321fu_console_user()) {
        return EPERM;
    }
    const int error = sysctl_io_number(req, value, sizeof(value), &value, &changed);
    if (error || !changed) {
        return error;
    }
    if (value != 0 && value != 1) {
        return EINVAL;
    }
    const int answer = tb321fu_ipi_auto_set(value);
    printf("tb321fu ipi auto: %d, answer %d\n", value, answer);
    return answer == 0 ? 0 : answer == -12 ? ENOMEM : value == 0 ? ENOTSUP : ECANCELED;      // never EAGAIN, see above
}
SYSCTL_PROC(_kern, OID_AUTO, tb321fu_ipi_auto, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, 0, 0,
    tb321fu_ipi_auto_sysctl, "I", "SGIs by themselves: 0 off, 1 after each start and wake when a probe passes; reads 2 after a strike");

static int
tb321fu_ipi_report_sysctl SYSCTL_HANDLER_ARGS
{
#pragma unused(oidp, arg1, arg2)
    char row[800];
    int error = 0;
    if (req->oldptr == USER_ADDR_NULL) {
        return SYSCTL_OUT(req, NULL, 19 * sizeof(row));      // room for all rows, whatever they grow to before the second call
    }
    for (unsigned index = 0, length; !error && (length = armcpu_ipi_row(index, row, sizeof(row))) != 0; index++) {
        error = SYSCTL_OUT(req, row, length);
    }
    if (!error) {
        error = SYSCTL_OUT(req, row, tb321fu_ipi_auto_row(row, sizeof(row)));
    }
    return error ? error : SYSCTL_OUT(req, "", 1);
}
SYSCTL_PROC(_kern, OID_AUTO, tb321fu_ipi, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, 0, 0,
    tb321fu_ipi_sysctl, "I", "the cores call each other: 0 by SPI, 1 by SGI, 2 probe, 3 lose one, 4 and 5 statistics off and on");
SYSCTL_PROC(_debug, OID_AUTO, tb321fu_ipi, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED, 0, 0, tb321fu_ipi_report_sysctl, "A", "how the cores call each other");

// What proved itself with the cable is switched on at every start, once macOS is up and its own rush is over: the fastest core for work that
// waits for one, many reads and writes at once, the light sensor, the video decoder. Each driver checks itself first and stays off when that fails.
// The boot argument tb321fu-plain=1 leaves all of it off. The cover is not here: nobody has tried it with a cover yet.
// The USB port waits for an accessory.
static void
tb321fu_usual_settings(void *arg, wait_result_t reason)
{
#pragma unused(arg, reason)
    extern volatile uint32_t tb321fu_tune[8];                            // Display.cpp
    extern int native_ufs_slots_set(int mode), tb321fu_video_request(int level);
    extern int tb321fu_llcc_set(int32_t wanted);   // Tb321fuSystemCache.cpp
    extern volatile uint32_t tb321fu_gpu_wanted;                         // gpu/Gpu.cpp
    delay_for_interval(35, NSEC_PER_SEC);
    if (!tb321fu_tune[4]) {
        tb321fu_tune[4] = 1;
    }
    // Reads first: that step compares the old way with the new one. Only what passed goes on to writes.
    int storage = native_ufs_slots_set(1);
    if (storage == 0) {
        storage = native_ufs_slots_set(3);
    }
    if (!tb321fu_light_mode) {
        (void)tb321fu_set(&light_switch, 2);
    }
    delay_for_interval(5, NSEC_PER_SEC);
    const int video = tb321fu_video_request(5);
    // The chip's shared cache for the cores, their page walks, late writes and the graphics; then the graphics' own top speed. Both need the
    // memory network's queue order that gpu/Gpu.cpp sets at the start (tb321fu_llcc_set(130)): with the order the firmware leaves, the
    // graphics reading an area larger than its own cache stops the whole tablet within seconds (bench/power/live.sh 12 13 NAME after 131).
    const int cache = tb321fu_llcc_set(15);
    extern int tb321fu_camera_start(int on);                             // package/camera: only the door for the webcam program, no power
    (void)tb321fu_camera_start(1);
    tb321fu_gpu_wanted = 12;
    tb321fu_usb_changed();                                               // starts the thread that waits for an accessory
    printf("tb321fu usual settings: fastest core 1, storage 3 %d, light 2, video %d, shared cache 15 %d, graphics 12\n", storage, video, cache);
    thread_terminate(current_thread());
}

void
tb321fu_extras_start(void)
{
    int value = 0;
    thread_t thread = THREAD_NULL;
    if (!(PE_parse_boot_argn("tb321fu-plain", &value, sizeof(value)) && value) &&
        kernel_thread_start(tb321fu_usual_settings, NULL, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    }
    value = 0;
    if (PE_parse_boot_argn("tb-light", &value, sizeof(value))) {
        (void)tb321fu_set(&light_switch, value);
    }
    value = 0;
    if (PE_parse_boot_argn("tb-cover", &value, sizeof(value))) {
        (void)tb321fu_set(&cover_switch, value);
    }
}

// The same switches from the computer at the other end of the cable (Pointer.cpp, 'C' 16 to 20, 24 to 43).
void
tb321fu_extras_set(uint32_t which, int32_t value)
{
    extern int native_ufs_slots_set(int mode), native_ufs_slots_check(int rounds), native_ufs_slots_spin(int us);   // StorageSwitch.c
    extern int tb321fu_video_request(int level);                                                                   // package/video
    if (which >= 8 && which < 12) {
        const int error = which == 8 ? native_ufs_slots_set(value) : which == 9 ? native_ufs_slots_check(value) :
            which == 10 ? native_ufs_slots_spin(value) : tb321fu_video_request(value);
        printf("tb321fu %s: %d from the cable, answer %d\n", which == 8 ? "ufs mode" : which == 9 ? "ufs check" : which == 10 ? "ufs spin" : "video", value, error);
        return;
    }
    if (which == 12) {
        extern int tb321fu_camera_start(int on);                                                                   // package/camera, for tests only
        printf("tb321fu camera: %d from the cable, answer %d\n", value, tb321fu_camera_start(value));
        return;
    }
    if (which == 13) {
        extern int tb321fu_llcc_set(int32_t wanted);                                                               // Tb321fuSystemCache.cpp
        printf("tb321fu llcc: %d from the cable, answer %d\n", value, tb321fu_llcc_set(value));
        return;
    }
    if (which == 14) {
        extern volatile uint32_t tb321fu_gpu_wanted;                                                               // gpu/Gpu.cpp: 1 to 12, 0 as at the start
        tb321fu_gpu_wanted = value > 0 && value <= 12 ? (uint32_t)value : 0;
        return;
    }
    if (which == 15) {
        extern int tb321fu_deep_set(uint32_t value);                                                               // Tb321fuSleep.cpp: 0 to 3, 8 more, 128 to 131
        printf("tb321fu deep: %d from the cable, answer %d\n", value, tb321fu_deep_set((uint32_t)value));
        return;
    }
    if (which == 16) {
        extern int tb321fu_screen_set(uint32_t value);                                                             // Tb321fuScreen.cpp
        printf("tb321fu screen: %d from the cable, answer %d\n", value, tb321fu_screen_set((uint32_t)value));
        return;
    }
    if (which == 17) {
        extern int tb321fu_gpu_rest_set(uint32_t value);                                                           // gpu/Gpu.cpp
        printf("tb321fu gpurest: %d from the cable, answer %d\n", value, tb321fu_gpu_rest_set((uint32_t)value));
        return;
    }
    if (which == 19) {
        extern int tb321fu_buses_set(uint32_t mask);                                                               // Tb321fuSupply.h
        printf("tb321fu buses: %d from the cable, answer %d\n", value, tb321fu_buses_set((uint32_t)value));
        return;
    }
    if (which == 23) {
        extern void native_tb321fu_tasks_report(void);                                                             // Tasks.c: is Terminal there? Nothing is typed before
        native_tb321fu_tasks_report();
        return;
    }
    if (which == 22) {
        extern int tb321fu_order_set(uint32_t order);                                                             // Tb321fuChipSleep.h
        printf("tb321fu order: %d from the cable, answer %d\n", value, tb321fu_order_set((uint32_t)value));
        return;
    }
    if (which == 21) {
        extern int tb321fu_keep_set(uint32_t mask);                                                               // Tb321fuChipSleep.h
        printf("tb321fu keep: %d from the cable, answer %d\n", value, tb321fu_keep_set((uint32_t)value));
        return;
    }
    if (which == 20) {
        extern int tb321fu_alarm_how(uint32_t value);                                                              // Tb321fuSleep.cpp
        printf("tb321fu alarm: %d from the cable, answer %d\n", value, tb321fu_alarm_how((uint32_t)value));
        return;
    }
    if (which == 18) {
        extern int tb321fu_supply_set(uint32_t value);                                                             // Tb321fuSupply.h
        printf("tb321fu supply: %d from the cable, answer %d\n", value, tb321fu_supply_set((uint32_t)value));
        return;
    }
    if (which >= 24 && which < 27) {
        extern int tb321fu_charge_set(uint32_t which, int32_t value);                                              // Tb321fuBattery.cpp
        const int error = tb321fu_charge_set(which - 24, value);
        printf("tb321fu charge: %s %d from the cable, answer %d\n", which == 24 ? "limit" : which == 25 ? "passthrough" : "pause in a sleep", value, error);
        return;
    }
    if (which == 28) {
        extern int tb321fu_charge_set(uint32_t which, int32_t value);
        printf("tb321fu charge: watch in a sleep %d from the cable, answer %d\n", value, tb321fu_charge_set(3, value));
        return;
    }
    if (which == 29) {
        extern int tb321fu_bluetooth_rest_set(uint32_t how);                                                       // bluetooth/Tb321fuBluetooth.cpp
        printf("tb321fu btrest: %d from the cable, answer %d\n", value, tb321fu_bluetooth_rest_set((uint32_t)value));
        return;
    }
    if (which == 27) {
        printf("tb321fu ipi: %d from the cable, answer %d\n", value, tb321fu_ipi_set(value));
        return;
    }
    if (which == 3) {
        extern int tb321fu_night_set(uint32_t value);                                                              // Tb321fuNight.cpp
        printf("tb321fu night: %d from the cable, answer %d\n", value, tb321fu_night_set((uint32_t)value));
        return;
    }
    if (which == 4) {
        extern void nw_awdl_path(int32_t mode);                                                                    // nw_awdl_bridge.c: 0 to 4, else only says how it is
        nw_awdl_path(value);
        return;
    }
    const struct tb321fu_switch *s = which == 0 ? &light_switch : which == 1 ? &cover_switch : NULL;
#if __has_include("../usb/Tb321fuUsb.h")
    if (which == 2) {
        s = &usb_switch;
    }
#endif
    printf("tb321fu %s: %d %s, from the cable\n", s ? s->name : "?", value, s && !tb321fu_set(s, value) ? "set" : "refused");
}

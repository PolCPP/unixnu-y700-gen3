// SPDX-License-Identifier: BSD-2-Clause-Patent
// tb321fu-webcam - the tablet's camera as a USB webcam that macOS's own camera service finds, so every program can use it.
// The webcam is this program: IOUSBHost's IOUSBHostControllerInterface gives it the host side of a USB port, on which it plays the device.
// What the device says about itself follows Tb710fuVirtualUvc.cpp by breezeczz and bmk-keyeast (BSD-2-Clause-Patent), where macOS took it.
// The camera has power only while a program watches.
//   tb321fu-webcam SETTINGS            be the webcam
//   tb321fu-webcam --bars              be the webcam with a test picture
//   tb321fu-webcam --still OUT SETTINGS [N]   the Nth picture as OUT (YUY2, 1280 x 720), then off
#import <Foundation/Foundation.h>
#import <IOUSBHost/IOUSBHost.h>
#import <IOUSBHost/IOUSBHostControllerInterface.h>
#import <IOUSBHost/IOUSBHostControllerInterfaceHelpers.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <sys/sysctl.h>
#include <signal.h>
#include "picture.h"

static const uint8_t kDevice[18] = {18, 1, 0x00, 0x02, 0xef, 2, 1, 64, 0xef, 0x17, 0x21, 0x32, 0x00, 0x01, 1, 2, 3, 1};
static const uint8_t kQualifier[10] = {10, 6, 0x00, 0x02, 0xef, 2, 1, 64, 1, 0};
#define FOUR(x) (uint8_t)(x), (uint8_t)((x) >> 8), (uint8_t)((x) >> 16), (uint8_t)((x) >> 24)
enum { Interval = 333333, Payload = 65536, Clock = 48000000, Rate = OutBytes * 8 * 30 };
static const uint8_t kConfiguration[182] = {
    9, 2, 182, 0, 2, 1, 0, 0x80, 50,                                                // 100 mA: macOS leaves a device off that wants more than the port gives (62 * 8 = 496)
    8, 11, 0, 2, 14, 3, 0, 2,
    9, 4, 0, 0, 1, 14, 1, 0, 2,                                                     // control: the camera, its processing, the way out
    13, 0x24, 1, 0x10, 0x01, 51, 0, FOUR(Clock), 1, 1,
    18, 0x24, 2, 1, 0x01, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0,
    11, 0x24, 5, 2, 1, 0, 0, 2, 0, 0, 0,
    9, 0x24, 3, 3, 0x01, 0x01, 0, 2, 0,
    7, 5, 0x82, 3, 16, 0, 8,
    5, 0x25, 3, 16, 0,
    9, 4, 1, 0, 1, 14, 2, 0, 0,                                                     // pictures: YUY2, 1280 x 720, 30 a second, bulk
    14, 0x24, 1, 1, 77, 0, 0x81, 0, 3, 0, 0, 0, 1, 0,
    27, 0x24, 4, 1, 1, 'Y', 'U', 'Y', '2', 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71, 16, 1, 16, 9, 0, 0,
    30, 0x24, 5, 1, 0, OutWidth & 255, OutWidth >> 8, OutHeight & 255, OutHeight >> 8, FOUR(Rate), FOUR(Rate), FOUR(OutBytes), FOUR(Interval), 1, FOUR(Interval),
    6, 0x24, 13, 1, 1, 4,
    7, 5, 0x81, 2, 0x00, 0x02, 0,
};
struct __attribute__((packed)) probe {
    uint16_t hint; uint8_t format, frame; uint32_t interval; uint16_t key, p, quality, window, delay; uint32_t size, payload, clock; uint8_t framing, preferred, least, most;
};
static const struct probe kProbe = {1, 1, 1, Interval, 0, 0, 0, 0, 33, OutBytes, Payload, Clock, 3, 1, 1, 1};

static bool bars, talk;
static const char *settingsFile;
static dispatch_queue_t queue;
static IOUSBHostControllerInterface *port;
static NSMutableDictionary<NSNumber *, IOUSBHostCIDeviceStateMachine *> *devices;
static NSMutableDictionary<NSNumber *, IOUSBHostCIEndpointStateMachine *> *endpoints;
static uint64_t setup;                             // the control request that is under way
static uint8_t answer[256];
static uint32_t answerLength, answerAt;
static bool refused;
static struct probe agreed;

// ---- pictures: one thread makes them, the queue sends them ----
static uint8_t *picture;
static bool ready;                                 // a whole picture waits or is on its way
static uint32_t sent, stamp, pictures;
static uint8_t parity;
static double lastAsked;                           // when macOS last had an empty buffer waiting
static dispatch_semaphore_t want, gone;
static double now(void) { return (double)clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e9; }
#define SAY(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)

static bool complete(IOUSBHostCIEndpointStateMachine *e, const IOUSBHostCIMessage *m, IOUSBHostCIMessageStatus status, NSUInteger bytes)
{
    NSError *error = nil;
    if (talk && !(e.endpointAddress & 15)) SAY("webcam: %.4f answer %d, %lu bytes, to %08x %08x %016llx", now(), status, (unsigned long)bytes, m->control, m->data0, m->data1);
    if ([e enqueueTransferCompletionForMessage:m status:status transferLength:bytes error:&error]) return true;
    SAY("webcam: completion refused: %s", error.description.UTF8String);
    return false;
}
static bool valid(IOUSBHostCIEndpointStateMachine *e)
{
    return e.endpointState == IOUSBHostCIEndpointStateActive && e.currentTransferMessage && (e.currentTransferMessage->control & IOUSBHostCIMessageControlValid);
}

static void pump(void)
{
    IOUSBHostCIEndpointStateMachine *e = nil;
    for (IOUSBHostCIEndpointStateMachine *x in endpoints.allValues) if (x.endpointAddress == 0x81) e = x;
    if (!e || !valid(e)) return;
    lastAsked = now();
    if (!ready) { dispatch_semaphore_signal(want); return; }
    while (ready && valid(e)) {
        const IOUSBHostCIMessage *m = e.currentTransferMessage;
        if (IOUSBHostCIMessageTypeFromMessage(m) == IOUSBHostCIMessageTypeLink) return;    // the end of what macOS has queued; its next bell goes on behind it
        if (IOUSBHostCIMessageTypeFromMessage(m) != IOUSBHostCIMessageTypeNormalTransfer) { SAY("webcam: what is %08x on the picture pipe?", m->control); return; }
        const uint32_t room = m->data0 & IOUSBHostCINormalTransferData0Length;
        uint8_t *to = (uint8_t *)(uintptr_t)m->data1;
        if (talk && !sent) SAY("webcam: buffer of %u, control %08x", room, m->control);
        if (room < 13 || !to) { if (!complete(e, m, IOUSBHostCIMessageStatusSuccess, 0)) return; continue; }
        const uint32_t rest = OutBytes - sent, take = rest < room - 12 ? rest : room - 12;
        const uint16_t frame = (uint16_t)((uint64_t)(now() * 1000) & 0x7ff);
        to[0] = 12; to[1] = (uint8_t)(0x8c | parity | (take == rest ? 2 : 0));
        memcpy(to + 2, &stamp, 4); memcpy(to + 6, &stamp, 4); memcpy(to + 10, &frame, 2);
        memcpy(to + 12, picture + sent, take);
        if (!complete(e, m, IOUSBHostCIMessageStatusSuccess, 12 + take)) return;
        sent += take;
        if (take == rest) { ready = false; sent = 0; parity ^= 1; ++pictures; dispatch_semaphore_signal(gone); }
    }
}

static void drawBars(uint8_t *out, uint32_t n)
{
    static const uint8_t kBars[8][3] = {{235, 128, 128}, {210, 16, 146}, {170, 166, 16}, {145, 54, 34}, {106, 202, 222}, {81, 90, 240}, {41, 240, 110}, {16, 128, 128}};
    for (int y = 0; y < OutHeight; ++y)
        for (int x = 0; x < OutWidth; x += 2) {
            const uint8_t *c = kBars[x * 8 / OutWidth];
            const bool line = (uint32_t)(x / 8) == n % (OutWidth / 8);
            uint8_t *p = out + (y * OutWidth + x) * 2;
            p[0] = p[2] = line ? 235 : c[0]; p[1] = line ? 128 : c[1]; p[3] = line ? 128 : c[2];
        }
}

// The sensor stands a quarter turn off the panel, and the tablet is held in any of four ways (macOS's display degrees; -1: not known).
static int upright(void)
{
    static int last = 90;
    int way = -1;
    size_t n = sizeof way;
    if (!sysctlbyname("kern.tb321fu_motion", &way, &n, NULL, 0) && way >= 0) last = way;
    return (270 - last + 360) % 360;
}

static void *painter(void *arg)
{
    (void)arg;
    pthread_setname_np("pictures");
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    uint8_t *next = malloc(OutBytes);
    for (;;) @autoreleasepool {
        dispatch_semaphore_wait(want, DISPATCH_TIME_FOREVER);
        while (!dispatch_semaphore_wait(want, DISPATCH_TIME_NOW)) {}
        __block double asked = 0;
        dispatch_sync(queue, ^{ asked = lastAsked; });
        if (now() - asked > 0.5) continue;
        struct look look;
        uint32_t number = 0, bad = 0;
        const double began = now();
        if (!bars) {
            picture_begin(&look, camera_mode(0));
            if (camera_start(0, settingsFile, look.light)) { SAY("webcam: the camera does not start"); sleep(1); continue; }
        }
        SAY("webcam: on after %.0f ms", (now() - began) * 1e3);
        double spent = 0, second = now(); uint32_t made = 0;
        for (;;) {
            if (bars) { usleep(33000); drawBars(next, ++number); }
            else {
                const uint8_t *raw = camera_next(&number, 400);
                if (!raw) { if (++bad > 5) { SAY("webcam: no pictures"); camera_say(); break; } continue; }
                bad = 0;
                const double t = now();
                look.turn = upright();
                picture_make(raw, camera_mode(0), &look, next);
                camera_light(look.light);
                spent += now() - t;
            }
            ++made;
            if (now() - second > 5) {
                if (!bars) SAY("webcam: %.1f a second, %.1f ms each; mean %.3f clipped %.3f exposure %d gain %.2f digital %.2f red %.2f blue %.2f", made / (now() - second), spent / made * 1e3,
                               look.mean, look.clipped, look.light.exposure, look.light.gain, look.digital, look.red, look.blue);
                spent = 0; made = 0; second = now();
            }
            dispatch_sync(queue, ^{
                if (!ready) { memcpy(picture, next, OutBytes); ready = true; sent = 0; stamp = (uint32_t)(uint64_t)(now() * Clock); }
                pump();
                asked = lastAsked;
            });
            if (now() - asked > 0.5) break;                                       // nobody has asked for a picture for half a second
        }
        if (!bars) { camera_say(); camera_stop(); }
        dispatch_sync(queue, ^{ ready = false; sent = 0; });
        SAY("webcam: off");
    }
    return NULL;
}

// ---- the device's answers ----
static uint32_t text(int which, uint8_t *out)
{
    if (!which) { memcpy(out, (uint8_t[]){4, 3, 9, 4}, 4); return 4; }
    const char *s = which == 1 ? "Lenovo" : which == 2 ? "Front Camera" : which == 3 ? "TB321FU-FRONT" : NULL;
    if (!s) return 0;
    uint32_t n = 2;
    for (; *s; ++s) { out[n++] = (uint8_t)*s; out[n++] = 0; }
    out[0] = (uint8_t)n; out[1] = 3;
    return n;
}
static void decide(void)                           // the request is in `setup`; fills answer, or refuses
{
    const uint8_t type = (uint8_t)setup, request = (uint8_t)(setup >> 8);
    const uint16_t value = (uint16_t)(setup >> 16), index = (uint16_t)(setup >> 32), length = (uint16_t)(setup >> 48);
    answerLength = answerAt = 0; refused = false;
    memset(answer, 0, sizeof answer);
    if (talk) SAY("webcam: request %02x %02x value %04x index %04x length %u", type, request, value, index, length);
    if ((type & 0x60) == 0) {
        switch (request) {
        case 0: answerLength = 2; return;
        case 1: case 3: case 5: case 9: case 11: return;
        case 8: answer[0] = 1; answerLength = 1; return;
        case 10: answerLength = 1; return;
        case 6: {
            const void *from = NULL;
            switch (value >> 8) {
            case 1: from = kDevice; answerLength = sizeof kDevice; break;
            case 2: from = kConfiguration; answerLength = sizeof kConfiguration; break;
            case 3: answerLength = text(value & 255, answer); break;
            case 6: from = kQualifier; answerLength = sizeof kQualifier; break;
            }
            if (from) memcpy(answer, from, answerLength);
            refused = !answerLength;
            return;
        }
        }
        refused = true;
        return;
    }
    if ((type & 0x7f) != 0x21) { refused = true; return; }
    const uint8_t what = (uint8_t)(value >> 8);
    if ((index & 255) == 1 && (what == 1 || what == 2)) {
        if (request == 0x01) return;                                              // taken when its data is there
        if (request == 0x85) { answer[0] = sizeof kProbe; answerLength = 2; return; }
        if (request == 0x86) { answer[0] = 3; answerLength = 1; return; }
        if (request >= 0x81 && request <= 0x87) { memcpy(answer, request == 0x81 ? &agreed : &kProbe, sizeof kProbe); answerLength = sizeof kProbe; return; }
    } else if ((index & 255) == 0) {
        if (request == 0x81) { answerLength = length < 4 ? length : 4; return; }
        if (request == 0x86) { answer[0] = 1; answerLength = 1; return; }
        if (request == 0x01) return;
    }
    refused = true;
}
static int setupBytes = 0;                         // what a request itself is reported as; with 8 macOS resets the pipe and starts again (SETUP= for tests)
static void control(IOUSBHostCIEndpointStateMachine *e)
{
    while (valid(e)) {
        const IOUSBHostCIMessage *m = e.currentTransferMessage;
        const IOUSBHostCIMessageType type = IOUSBHostCIMessageTypeFromMessage(m);
        if (type == IOUSBHostCIMessageTypeSetupTransfer) {
            setup = m->data1;
            decide();
            if (refused && talk) SAY("webcam: refused");
            if (!complete(e, m, refused ? IOUSBHostCIMessageStatusStallError : IOUSBHostCIMessageStatusSuccess, (NSUInteger)setupBytes)) return;
        } else if (type == IOUSBHostCIMessageTypeNormalTransfer) {
            const uint32_t room = m->data0 & IOUSBHostCINormalTransferData0Length;
            uint8_t *data = (uint8_t *)(uintptr_t)m->data1;
            uint32_t n = room;
            if (setup & 0x80) {
                n = answerLength - answerAt < room ? answerLength - answerAt : room;
                if (n && data) memcpy(data, answer + answerAt, n);
                answerAt += n;
            } else if ((uint16_t)(setup >> 8 & 0xff) == 1 && (uint8_t)(setup >> 32) == 1 && data && room >= 4) {
                memcpy(&agreed.hint, data, 2);                                    // there is one format, one size and one rate to choose from
            }
            if (!complete(e, m, IOUSBHostCIMessageStatusSuccess, n)) return;
        } else if (type == IOUSBHostCIMessageTypeStatusTransfer) {
            if (!complete(e, m, IOUSBHostCIMessageStatusSuccess, 0)) return;
        } else { SAY("webcam: what is %08x on the control pipe?", m->control); return; }
    }
}

// ---- macOS's orders to the port, the device and its pipes ----
static NSNumber *key(uint32_t device, uint32_t endpoint) { return @(device << 8 | endpoint); }
static int when;                                                                   // PLUG= for tests: 1 plugs in as soon as the controller runs, 2 a second after it went to rest; else when macOS gives the port power
static void plug(const char *why)
{
    NSError *error = nil;
    IOUSBHostCIPortStateMachine *p = [port getPortStateMachineForPort:1 error:&error];
    if (!p || (p.connected && p.linkState == IOUSBHostCILinkStateU0)) return;
    p.powered = YES; p.connected = NO; p.connected = YES;                          // every change tells macOS to look at the port
    if (talk) SAY("webcam: plugged in %s, port status %08x", why, p.portStatus);
}

static void command(IOUSBHostCIMessage m)
{
    const IOUSBHostCIMessageType type = IOUSBHostCIMessageTypeFromMessage(&m);
    const uint32_t device = m.data0 & 255, endpoint = m.data0 >> 8 & 255;
    NSError *error = nil;
    bool ok = false;
    if (talk) SAY("webcam: %.4f %s %08x %llx", now(), IOUSBHostCIMessageTypeToString(type), m.data0, m.data1);
    if (type >= IOUSBHostCIMessageTypeControllerPowerOn && type <= IOUSBHostCIMessageTypeControllerFrameNumber) {
        IOUSBHostCIControllerStateMachine *c = port.controllerStateMachine;
        ok = [c inspectCommand:&m error:&error];
        if (ok && type == IOUSBHostCIMessageTypeControllerFrameNumber)
            ok = [c respondToCommand:&m status:IOUSBHostCIMessageStatusSuccess frame:(uint64_t)(now() * 1000) timestamp:mach_absolute_time() error:&error];
        else if (ok) ok = [c respondToCommand:&m status:IOUSBHostCIMessageStatusSuccess error:&error];
        if (ok && type == IOUSBHostCIMessageTypeControllerStart && when & 1) plug("at the start");
        if (ok && type == IOUSBHostCIMessageTypeControllerPause && when & 2)
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), queue, ^{ plug("while macOS rests"); });
    } else if (type >= IOUSBHostCIMessageTypePortPowerOn && type <= IOUSBHostCIMessageTypePortStatus) {
        IOUSBHostCIPortStateMachine *p = [port getPortStateMachineForCommand:&m error:&error];
        ok = p && [p inspectCommand:&m error:&error];
        if (ok) {
            switch (type) {
            case IOUSBHostCIMessageTypePortPowerOn: p.powered = YES; p.connected = YES; break;
            case IOUSBHostCIMessageTypePortPowerOff: p.connected = NO; p.powered = NO; break;
            case IOUSBHostCIMessageTypePortResume: case IOUSBHostCIMessageTypePortReset:
                [p updateLinkState:IOUSBHostCILinkStateU0 speed:IOUSBHostCIDeviceSpeedHigh inhibitLinkStateChange:NO error:&error]; break;
            case IOUSBHostCIMessageTypePortSuspend: [p updateLinkState:IOUSBHostCILinkStateU3 speed:IOUSBHostCIDeviceSpeedHigh inhibitLinkStateChange:NO error:&error]; break;
            case IOUSBHostCIMessageTypePortDisable: [p updateLinkState:IOUSBHostCILinkStateDisabled speed:IOUSBHostCIDeviceSpeedNone inhibitLinkStateChange:NO error:&error]; break;
            default: break;
            }
            ok = [p respondToCommand:&m status:IOUSBHostCIMessageStatusSuccess error:&error];
        }
    } else if (type == IOUSBHostCIMessageTypeDeviceCreate) {
        static uint32_t last;
        IOUSBHostCIDeviceStateMachine *x = [[IOUSBHostCIDeviceStateMachine alloc] initWithInterface:port command:&m error:&error];
        last = last % 100 + 1;
        ok = x && [x respondToCommand:&m status:IOUSBHostCIMessageStatusSuccess deviceAddress:last error:&error];
        if (ok) devices[@(last)] = x;
    } else if (type >= IOUSBHostCIMessageTypeDeviceDestroy && type <= IOUSBHostCIMessageTypeDeviceUpdate) {
        IOUSBHostCIDeviceStateMachine *x = devices[@(device)];
        ok = x && [x inspectCommand:&m error:&error] && [x respondToCommand:&m status:IOUSBHostCIMessageStatusSuccess error:&error];
        if (type == IOUSBHostCIMessageTypeDeviceDestroy) [devices removeObjectForKey:@(device)];
    } else if (type == IOUSBHostCIMessageTypeEndpointCreate) {
        IOUSBHostCIEndpointStateMachine *x = [[IOUSBHostCIEndpointStateMachine alloc] initWithInterface:port command:&m error:&error];
        ok = x && [x respondToCommand:&m status:IOUSBHostCIMessageStatusSuccess error:&error];
        if (ok) endpoints[key(device, endpoint)] = x;
    } else if (type >= IOUSBHostCIMessageTypeEndpointDestroy && type <= IOUSBHostCIMessageTypeEndpointSetNextTransfer) {
        IOUSBHostCIEndpointStateMachine *x = endpoints[key(device, endpoint)];
        ok = x && [x inspectCommand:&m error:&error] && [x respondToCommand:&m status:IOUSBHostCIMessageStatusSuccess error:&error];
        if (endpoint == 0x81 && sent) { sent = 0; parity ^= 1; }                  // a picture that was cut off starts again as a new one
        if (type == IOUSBHostCIMessageTypeEndpointDestroy) [endpoints removeObjectForKey:key(device, endpoint)];
    }
    if (!ok) {
        SAY("webcam: %s %08x: %s", IOUSBHostCIMessageTypeToString(type), m.data0, error ? error.description.UTF8String : "nobody to ask");
        IOUSBHostCIMessage back = {.control = (uint32_t)type | (uint32_t)IOUSBHostCIMessageStatusError << IOUSBHostCIMessageControlStatusPhase | IOUSBHostCIMessageControlValid, .data0 = m.data0};
        [port enqueueInterrupt:&back error:&error];
    }
}

static int still(const char *out, int which)
{
    struct look look;
    uint8_t *yuyv = malloc(OutBytes);
    uint32_t number = 0;
    picture_begin(&look, camera_mode(0));
    if (camera_start(0, settingsFile, look.light)) return 1;
    double spent = 0; const double began = now();
    for (int i = 0; i < which; ++i) {
        const uint8_t *raw = camera_next(&number, 500);
        if (!raw) { SAY("webcam: none came"); camera_say(); camera_stop(); return 1; }
        const double t = now();
        look.turn = upright();
        picture_make(raw, camera_mode(0), &look, yuyv);
        camera_light(look.light);
        spent += now() - t;
    }
    SAY("webcam: %.1f a second, %.1f ms each; mean %.3f clipped %.3f exposure %d gain %.2f digital %.2f red %.2f blue %.2f", which / (now() - began), spent / which * 1e3,
        look.mean, look.clipped, look.light.exposure, look.light.gain, look.digital, look.red, look.blue);
    camera_say(); camera_stop();
    FILE *f = fopen(out, "w");
    if (!f || fwrite(yuyv, OutBytes, 1, f) != 1) return 1;
    return fclose(f) ? 1 : 0;
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        setvbuf(stderr, NULL, _IOLBF, 0);
        talk = getenv("TALK") != NULL;
        if (getenv("SETUP")) setupBytes = atoi(getenv("SETUP"));
        if (getenv("PLUG")) when = atoi(getenv("PLUG"));
        if (argc > 3 && !strcmp(argv[1], "--still")) { settingsFile = argv[3]; return still(argv[2], argc > 4 ? atoi(argv[4]) : 30); }
        if (argc != 2) { SAY("tb321fu-webcam SETTINGS | --bars | --still OUT SETTINGS [N]"); return 64; }
        bars = !strcmp(argv[1], "--bars");
        settingsFile = argv[1];
        queue = dispatch_queue_create("webcam", dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INTERACTIVE, 0));
        devices = [NSMutableDictionary dictionary]; endpoints = [NSMutableDictionary dictionary];
        picture = malloc(OutBytes); agreed = kProbe;
        want = dispatch_semaphore_create(0); gone = dispatch_semaphore_create(0);
        const IOUSBHostCIMessage about[2] = {
            {.control = IOUSBHostCIMessageTypeControllerCapabilities | IOUSBHostCIMessageControlNoResponse | IOUSBHostCIMessageControlValid | 1 << IOUSBHostCICapabilitiesMessageControlPortCountPhase,
             .data0 = 1 << IOUSBHostCICapabilitiesMessageData0CommandTimeoutThresholdPhase | 3 << IOUSBHostCICapabilitiesMessageData0ConnectionLatencyPhase},
            {.control = IOUSBHostCIMessageTypePortCapabilities | IOUSBHostCIMessageControlNoResponse | IOUSBHostCIMessageControlValid | 1 << IOUSBHostCIPortCapabilitiesMessageControlPortNumberPhase
                        | IOUSBHostCIPortCapabilitiesMessageControlInternalConnector | 255u << IOUSBHostCIPortCapabilitiesMessageControlConnectorTypePhase,
             .data0 = 500 / 8 << IOUSBHostCIPortCapabilitiesMessageData0MaxPowerPhase}};
        NSData *capabilities = [NSData dataWithBytes:about length:sizeof about];
        for (int tries = 0; !port; ++tries) {
            NSError *error = nil;
            port = [[IOUSBHostControllerInterface alloc] initWithCapabilities:capabilities queue:queue interruptRateHz:0 error:&error
                commandHandler:^(IOUSBHostControllerInterface *c, IOUSBHostCIMessage m) { port = c; command(m); }
                doorbellHandler:^(IOUSBHostControllerInterface *c, IOUSBHostCIDoorbell *bells, uint32_t n) {
                    (void)c;
                    for (uint32_t i = 0; i < n; ++i) {
                        IOUSBHostCIEndpointStateMachine *e = endpoints[key(bells[i] & 255, bells[i] >> 8 & 255)];
                        NSError *wrong = nil;
                        if (!e || ![e processDoorbell:bells[i] error:&wrong]) { if (talk) SAY("webcam: bell %08x: %s", bells[i], wrong.description.UTF8String); continue; }
                        if (e.endpointAddress == 0x81) pump();
                        else if (!(e.endpointAddress & 15)) control(e);                 // nothing is ever reported on the third pipe
                    }
                }
                interestHandler:nil];
            if (port) break;
            if (tries % 30 == 0) SAY("webcam: no USB port for programs yet: %s", error.description.UTF8String);
            if (tries == 120) return 1;
            sleep(2);
        }
        SAY("webcam: ready");
        pthread_t thread;
        pthread_create(&thread, NULL, painter, NULL);
        signal(SIGTERM, SIG_IGN); signal(SIGINT, SIG_IGN);
        for (int n = 0; n < 2; ++n) {
            dispatch_source_t end = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, n ? SIGINT : SIGTERM, 0, queue);
            dispatch_source_set_event_handler(end, ^{ [port destroy]; camera_stop(); exit(0); });
            dispatch_resume(end);
            CFBridgingRetain(end);
        }
        dispatch_main();
    }
}

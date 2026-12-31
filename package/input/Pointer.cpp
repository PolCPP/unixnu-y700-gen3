// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// An absolute pointer (a one-collection HID mouse with absolute X and Y) that the touch driver moves. tb321fu-pointer=1 starts it,
// tb321fu-pointer=2 also moves it around the screen for a while, without pressing, to show that macOS takes its reports.
// tb321fu-touch-screen=1 adds a touch screen with every finger on it, which macOS 27 takes its gestures from (descriptor and finger slots:
// Tb321fuTouchScreenHid.h and Tb321fuTouchNative.h of github.com/Nothing1024/y700-gen3-macos); tb321fu_tune[0] says which of the two the fingers use.
// native_light_start adds a light sensor for macOS's own automatic brightness (Tb321fuLight.h, audio/Tb321fuSensors.cpp).
// tb321fu-remote=1 adds a keyboard, and moves both as the computer at the other end of the USB console asks (scripts/tb321fu-remote.py).
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/hid/IOHIDDevice.h>
#include <kern/thread.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSIterator.h>
#include <libkern/c++/OSMetaClass.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <pexpert/pexpert.h>
#include "Input.h"
#include "Tb321fuLight.h"
#include "Tb321fuTouchNative.h"
#include "TouchTurn.h"
#include "../power/Tb321fuTrace.h"

static_assert(sizeof(IOHIDDevice) == TB321FU_HID_DEVICE_SIZE, "IOHIDDevice as the collection has it");

extern "C" {
volatile int native_pointer_state;
}

static const uint8_t kDescriptor[] = {
    0x05, 0x01,                    // Usage Page (Generic Desktop)
    0x09, 0x02,                    // Usage (Mouse)
    0xa1, 0x01,                    // Collection (Application)
    0x09, 0x01,                    //   Usage (Pointer)
    0xa1, 0x00,                    //   Collection (Physical)
    0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,  // three buttons
    0x95, 0x01, 0x75, 0x05, 0x81, 0x03,                                                              // padding
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x15, 0x00, 0x26, 0xff, 0x7f, 0x75, 0x10, 0x95, 0x02, 0x81, 0x02,  // X, Y absolute
    0x09, 0x38, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,                          // wheel, relative
    0xc0, 0xc0,
};

static const uint8_t kKeyboardDescriptor[] = {
    0x05, 0x01,                    // Usage Page (Generic Desktop)
    0x09, 0x06,                    // Usage (Keyboard)
    0xa1, 0x01,                    // Collection (Application)
    0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,  // eight modifiers
    0x95, 0x01, 0x75, 0x08, 0x81, 0x03,                                                              // padding
    0x05, 0x07, 0x19, 0x00, 0x29, 0xdd, 0x15, 0x00, 0x26, 0xdd, 0x00, 0x75, 0x08, 0x95, 0x06, 0x81, 0x00,  // six keys
    0xc0,
};

// The buttons of the tablet's edge. Only a Consumer Control collection: with a keyboard one macOS would count a keyboard.
static const uint8_t kButtonsDescriptor[] = {
    0x05, 0x0c, 0x09, 0x01, 0xa1, 0x01, 0x85, 0x02,                          // Consumer Control, report 2
    0x09, 0x40, 0x09, 0x30, 0x09, 0xe9, 0x09, 0xea, 0x09, 0xe2,              // Menu, Power, Volume Up, Volume Down, Mute
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x05, 0x81, 0x02, 0x75, 0x03, 0x95, 0x01, 0x81, 0x03, 0xc0,
};

extern "C" void tb321fu_buttons_press(uint32_t buttons);         // Tb321fuButtons.cpp
extern "C" void tb321fu_sleep_wake_after(uint32_t seconds);      // Tb321fuSleep.cpp
extern "C" void tb321fu_clocks_set(uint32_t which, uint32_t value);
extern "C" void tb321fu_extras_set(uint32_t which, int32_t value);
extern "C" void tb321fu_clocks_touched(void);                    // Tb321fuClocks.cpp: a finger, so no resting speed now
extern "C" uint32_t tb321fu_usb_console_read(uint8_t *bytes, uint32_t room);
extern "C" uint32_t tb321fu_wdt_end_in(uint32_t seconds);
extern "C" volatile uint32_t tb321fu_tune[8];   // Display.cpp
extern "C" volatile uint64_t native_legacy_picture, native_legacy_shown;   // NativeLegacyDisplay.cpp

class Tb321fuPointer : public IOHIDDevice {
    OSDeclareDefaultStructors(Tb321fuPointer)
public:
    enum Kind : uint8_t {Pointer, Keyboard, Screen, Buttons, Light} kind = Pointer;
private:
    IONotifier *notice = nullptr;
    char display[37] = {};
    tb321futouch::NativeRouter router;
    tb321futouch::NativeOut out;
    IOWorkLoop *loop = nullptr;
    bool ready = false;
    uint32_t sent = 0, failed = 0, dropped = 0;
    TouchTurn turn = {};
    // The light sensor's settings as macOS last set them: report, state ready, 250 ms, full power, all events, built in, at the display.
    uint8_t lightSettings[10] = {1, 2, 0x90, 0xd0, 0x03, 0x00, 2, 2, 1, 1};
    uint32_t lightNow = 0;

    static bool hasEventDriver(IORegistryEntry *parent, unsigned depth, const char *name = "IOHIDEventDriver")
    {
        OSIterator *children = depth ? parent->getChildIterator(gIOServicePlane) : nullptr;
        bool found = false;
        while (children && !found) {
            IORegistryEntry *child = OSDynamicCast(IORegistryEntry, children->getNextObject());
            if (!child) {
                break;
            }
            found = child->metaCast(name) || hasEventDriver(child, depth - 1, name);
        }
        OSSafeReleaseNULL(children);
        return found;
    }
    static IOReturn send(OSObject *owner, void *report, void *bytes, void *, void *)
    {
        Tb321fuPointer *self = OSDynamicCast(Tb321fuPointer, owner);
        if (!self) {
            return kIOReturnBadArgument;
        }
        IOBufferMemoryDescriptor *buffer = IOBufferMemoryDescriptor::withBytes(report, *static_cast<size_t *>(bytes), kIODirectionNone);
        IOReturn result = buffer ? self->handleReport(buffer, kIOHIDReportTypeInput, 0) : kIOReturnNoMemory;
        OSSafeReleaseNULL(buffer);
        (result ? self->failed : self->sent)++;
        return result;
    }

    // The fingers of one moment, on the work loop: the screen's reports for them.
    static IOReturn touch(OSObject *owner, void *fingers, void *count, void *cable, void *)
    {
        Tb321fuPointer *self = OSDynamicCast(Tb321fuPointer, owner);
        if (!self) {
            return kIOReturnBadArgument;
        }
        const TouchTurn::Verdict verdict = self->turn.next(cable != nullptr, *static_cast<unsigned *>(count));
        if (verdict == TouchTurn::Drop) {
            ++self->dropped;
            return kIOReturnSuccess;
        }
        if (verdict == TouchTurn::LiftThenPass) {
            unsigned none = 0;
            update(self, nullptr, &none);
        }
        return update(self, fingers, count);
    }
    static IOReturn update(Tb321fuPointer *self, void *fingers, void *count)
    {
        tb321futouch::nativeUpdate(self->router, static_cast<const tb321futouch::NativeContact *>(fingers), *static_cast<unsigned *>(count),
                                   kNativeTouchWidth, kNativeTouchHeight, self->out);
        IOReturn result = kIOReturnSuccess;
        for (unsigned i = 0; i < self->out.count && result == kIOReturnSuccess; ++i) {
            size_t bytes = sizeof(self->out.report[i]);
            result = send(self, self->out.report[i], &bytes, nullptr, nullptr);
        }
        return result;
    }
    // WindowServer ties a touch screen to the display whose UUID its event service names, and reads that as soon as the service appears.
    static bool published(void *target, void *, IOService *service, IONotifier *)
    {
        Tb321fuPointer *self = static_cast<Tb321fuPointer *>(target);
        for (IOService *at = service ? service->getProvider() : nullptr; at; at = at->getProvider()) {
            if (at == self) {
                self->describe(service);
                printf("tb321fu input: touch screen's event service %s\n", service->getMetaClass()->getClassName());
                break;
            }
        }
        return true;
    }
    void describe(IOService *service)
    {
        service->setProperty("Built-In", kOSBooleanTrue);
        service->setProperty("DisplayIntegrated", kOSBooleanTrue);
        service->setProperty("PrimaryUsagePage", static_cast<unsigned long long>(tb321futouch::kPageDigitizer), 32);
        service->setProperty("PrimaryUsage", static_cast<unsigned long long>(tb321futouch::kUsageTouchScreen), 32);
        service->setProperty("kUSBContainerID", display);
        service->setProperty("displayUUID", display);
    }
    bool findDisplay()
    {
        OSDictionary *match = IOService::serviceMatching("NativeLegacyDisplay");
        OSIterator *found = match ? IOService::getMatchingServices(match) : nullptr;
        while (found && !display[0]) {
            IOService *service = OSDynamicCast(IOService, found->getNextObject());
            if (!service) {
                break;
            }
            OSObject *held = service->copyProperty("IOMFBUUID");
            OSString *uuid = OSDynamicCast(OSString, held);
            if (uuid && tb321futouch::screenUuidValid(uuid->getCStringNoCopy())) {
                strlcpy(display, uuid->getCStringNoCopy(), sizeof(display));
            }
            OSSafeReleaseNULL(held);
        }
        OSSafeReleaseNULL(found);
        OSSafeReleaseNULL(match);
        return display[0] != 0;
    }

public:
    static constexpr size_t kReportBytes = 6, kKeyboardBytes = 8;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override
    {
        IOHIDDevice::stop(provider);
    }
    void free() override
    {
        if (notice) {
            notice->remove();
            notice = nullptr;
        }
        OSSafeReleaseNULL(loop);
        IOHIDDevice::free();
    }
    IOWorkLoop *getWorkLoop() const override
    {
        return loop;
    }
    OSString *newTransportString() const override
    {
        return OSString::withCString(kind == Light ? "I2C" : "SPI");
    }
    OSString *newManufacturerString() const override
    {
        return OSString::withCString(kind == Light ? "Apple Inc." : "Novatek");
    }
    OSString *newProductString() const override
    {
        return OSString::withCString(kind == Keyboard ? "Console keyboard" : kind == Screen ? "Touch screen" : kind == Buttons ? "Tablet buttons" : kind == Light ? "Ambient light sensor" : "Touch screen pointer");
    }
    OSNumber *newVendorIDNumber() const override
    {
        return OSNumber::withNumber(kind == Screen ? tb321futouch::kScreenVendorId : kind == Light ? 0x05ac : 0x0603, 32);
    }
    OSNumber *newProductIDNumber() const override
    {
        return OSNumber::withNumber(kind == Screen ? tb321futouch::kScreenProductId : kind == Keyboard ? 0x3653 : kind == Buttons ? 0x3654 : kind == Light ? 0x8650 : 0x3652, 32);
    }
    OSNumber *newCountryCodeNumber() const override
    {
        return OSNumber::withNumber(kind == Keyboard ? 33 : 0, 32);   // US, so macOS does not ask which keyboard this is
    }
    OSNumber *newVersionNumber() const override
    {
        return kind == Light ? OSNumber::withNumber(0x0100, 32) : IOHIDDevice::newVersionNumber();
    }
    OSNumber *newLocationIDNumber() const override
    {
        return kind == Light ? OSNumber::withNumber(0x02000041, 32) : IOHIDDevice::newLocationIDNumber();
    }
    using IOHIDDevice::getReport;
    using IOHIDDevice::setReport;
    IOReturn getReport(IOMemoryDescriptor *report, IOHIDReportType type, IOOptionBits options) override
    {
        if (kind != Light) {
            return IOHIDDevice::getReport(report, type, options);
        }
        if (!report || (type != kIOHIDReportTypeFeature && type != kIOHIDReportTypeInput)) {
            return kIOReturnUnsupported;
        }
        uint8_t bytes[sizeof(lightSettings)];
        IOByteCount length = sizeof(lightSettings);
        if (type == kIOHIDReportTypeFeature) {
            memcpy(bytes, lightSettings, sizeof(bytes));
        } else {
            length = lightReport(bytes, __atomic_load_n(&lightNow, __ATOMIC_ACQUIRE));
        }
        length = report->getLength() < length ? report->getLength() : length;
        return report->writeBytes(0, bytes, length) == length ? kIOReturnSuccess : kIOReturnNoSpace;
    }
    IOReturn setReport(IOMemoryDescriptor *report, IOHIDReportType type, IOOptionBits options) override
    {
        if (kind != Light) {
            return IOHIDDevice::setReport(report, type, options);
        }
        uint8_t bytes[8];
        if (!report || type != kIOHIDReportTypeFeature) {
            return kIOReturnUnsupported;
        }
        if (report->getLength() >= sizeof(bytes) && report->readBytes(0, bytes, sizeof(bytes)) == sizeof(bytes) && bytes[0] == 1) {
            memcpy(lightSettings, bytes, sizeof(bytes));   // only given back: the hub sends when the light changes
        }
        return kIOReturnSuccess;
    }
    static IOByteCount lightReport(uint8_t *bytes, uint32_t mlux)
    {
        bytes[0] = 1;
        for (unsigned i = 0; i < 4; ++i) {
            bytes[1 + i] = uint8_t(mlux >> (8 * i));
        }
        return 5;
    }
    IOReturn postLight(uint32_t mlux)
    {
        uint8_t report[5];
        __atomic_store_n(&lightNow, mlux, __ATOMIC_RELEASE);
        return post(report, lightReport(report, mlux));
    }
    bool lightTaken()
    {
        return hasEventDriver(this, 4, "AppleUSBALSService") || hasEventDriver(this, 4, "IOHIDEventService");
    }
    IOReturn newReportDescriptor(IOMemoryDescriptor **descriptor) const override
    {
        if (!descriptor) {
            return kIOReturnBadArgument;
        }
        *descriptor = kind == Screen
            ? IOBufferMemoryDescriptor::withBytes(tb321futouch::kScreenDescriptor.bytes, tb321futouch::kScreenDescriptor.length, kIODirectionNone)
            : kind == Keyboard
            ? IOBufferMemoryDescriptor::withBytes(kKeyboardDescriptor, sizeof(kKeyboardDescriptor), kIODirectionNone)
            : kind == Light
            ? IOBufferMemoryDescriptor::withBytes(kLightDescriptor, sizeof(kLightDescriptor), kIODirectionNone)
            : kind == Buttons
            ? IOBufferMemoryDescriptor::withBytes(kButtonsDescriptor, sizeof(kButtonsDescriptor), kIODirectionNone)
            : IOBufferMemoryDescriptor::withBytes(kDescriptor, sizeof(kDescriptor), kIODirectionNone);
        return *descriptor ? kIOReturnSuccess : kIOReturnNoMemory;
    }
    bool listening()
    {
        if (!ready) {
            ready = hasEventDriver(this, 4);
        }
        return ready;
    }
    IOReturn post(void *report, size_t bytes)
    {
        return loop->runAction(&Tb321fuPointer::send, this, report, &bytes);
    }
    IOReturn post(uint8_t buttons, uint32_t x, uint32_t y, int8_t wheel = 0)
    {
        x = x > 0x7fff ? 0x7fff : x;
        y = y > 0x7fff ? 0x7fff : y;
        uint8_t report[kReportBytes] = {buttons, uint8_t(x), uint8_t(x >> 8), uint8_t(y), uint8_t(y >> 8), uint8_t(wheel)};
        return post(report, sizeof(report));
    }
    IOReturn post(tb321futouch::NativeContact *fingers, unsigned count, bool cable)
    {
        return loop->runAction(&Tb321fuPointer::touch, this, fingers, &count, cable ? this : nullptr);
    }
    void tell() const
    {
        printf("tb321fu input: touch screen reports %u failed %u, fingers down %u up %u, most at once %u, dropped %u\n", sent, failed, router.downs,
               router.ups, router.maxFingers, dropped);
    }
    void counts(uint32_t *good, uint32_t *bad) const
    {
        *good = sent;
        *bad = failed;
    }
};

OSDefineMetaClassAndStructors(Tb321fuPointer, IOHIDDevice)

static Tb321fuPointer *pointer, *keyboard, *screen, *buttons, *light;

bool Tb321fuPointer::start(IOService *provider)
{
    loop = IOWorkLoop::workLoop();
    // The light sensor goes without the generic driver, or Apple's light service would not get it.
    if (!loop || (kind == Light ? !setProperty("Built-In", true) || !setProperty("SensorLocation", 0ULL, 32)
                                : !setProperty("HIDDefaultBehavior", true))) {
        return false;
    }
    if (kind == Screen) {
        for (unsigned tries = 0; !findDisplay(); ++tries) {   // the display starts a few seconds after the pointer
            if (tries == 120) {
                return false;
            }
            IOSleep(500);
        }
        describe(this);
        setProperty("DigitizerCollectionDispatch", kOSBooleanTrue);   // one event with all fingers, not one event for each
        OSDictionary *match = IOService::serviceMatching("IOHIDEventService");
        notice = match ? IOService::addMatchingNotification(gIOFirstPublishNotification, match, &Tb321fuPointer::published, this) : nullptr;
        OSSafeReleaseNULL(match);
    }
    return IOHIDDevice::start(provider);
}

// With the picture turned, macOS believes it is drawn a twentieth smaller (36,103 1528 by 2443 of 1600 by 2560) and stretches the fingers'
// places to match, up to 26 points off and beyond the edges. The panel shows the picture whole, so the places go into that frame first.
// A frame of another shape than the panel has borders (from: where on the panel it begins, shown: how much of it that is, 0 for all).
static int inPicture(int place, int last, uint32_t start, uint32_t size, uint32_t whole, uint32_t from, uint32_t shown)
{
    if (shown && from + shown <= whole && shown < whole) {
        place = int((int64_t(place) * whole - int64_t(from) * last) / shown);
        place = place < 0 ? 0 : place > last ? last : place;
    }
    return size && start + size <= whole ? int((int64_t(start) * last + int64_t(place) * size + whole / 2) / whole) : place;
}

static bool screenPost(const struct native_finger *fingers, unsigned count, bool cable)
{
    Tb321fuPointer *device = __atomic_load_n(&screen, __ATOMIC_ACQUIRE);
    if (!device || !device->listening()) {
        return false;
    }
    tb321fu_clocks_touched();
    if (__improbable(tb321fu_trace_on)) {
        tb321fu_trace_add(kTraceFinger, count | (count ? uint64_t(fingers[0].x * 0x7fff / (kNativeTouchWidth - 1)) << 8 | uint64_t(fingers[0].y * 0x7fff / (kNativeTouchHeight - 1)) << 24 : 0));
    }
    const uint64_t picture = native_legacy_picture, shown = native_legacy_shown;
    tb321futouch::NativeContact all[tb321futouch::kScreenSlots];
    count = count > tb321futouch::kScreenSlots ? tb321futouch::kScreenSlots : count;
    for (unsigned i = 0; i < count; ++i) {
        all[i] = {uint8_t(fingers[i].id), false,
                  inPicture(fingers[i].x, kNativeTouchWidth - 1, uint32_t(picture >> 48), uint32_t(picture >> 16) & 0xffff, 1600,
                            uint32_t(shown >> 48), uint32_t(shown >> 16) & 0xffff),
                  inPicture(fingers[i].y, kNativeTouchHeight - 1, uint32_t(picture >> 32) & 0xffff, uint32_t(picture) & 0xffff, 2560,
                            uint32_t(shown >> 32) & 0xffff, uint32_t(shown) & 0xffff)};
    }
    return device->post(all, count, cable) == kIOReturnSuccess;
}

#include "FingerPlay.h"

extern "C" bool native_screen_wanted(void)
{
    Tb321fuPointer *device = __atomic_load_n(&screen, __ATOMIC_ACQUIRE);
    return tb321fu_tune[0] && device && device->listening();
}

extern "C" bool native_pointer_post(uint32_t buttons, uint32_t x, uint32_t y)
{
    Tb321fuPointer *device = __atomic_load_n(&pointer, __ATOMIC_ACQUIRE);
    tb321fu_clocks_touched();
    return device && device->listening() && device->post(uint8_t(buttons), x, y) == kIOReturnSuccess;
}

extern "C" bool native_buttons_post(uint32_t mask)
{
    Tb321fuPointer *device = __atomic_load_n(&buttons, __ATOMIC_ACQUIRE);
    uint8_t report[2] = {2, uint8_t(mask & 0x1f)};
    return device && device->listening() && device->post(report, sizeof(report)) == kIOReturnSuccess;
}

static int make(Tb321fuPointer::Kind kind, Tb321fuPointer **made);

extern "C" int native_light_start(void)
{
    Tb321fuPointer *device = nullptr;
    if (native_pointer_state != 1) {
        return 1;   // the HID family is not up
    }
    const int step = light ? 0 : make(Tb321fuPointer::Light, &device);
    if (device) {
        __atomic_store_n(&light, device, __ATOMIC_RELEASE);
    }
    return step;
}

extern "C" bool native_light_post(uint32_t mlux)
{
    Tb321fuPointer *device = __atomic_load_n(&light, __ATOMIC_ACQUIRE);
    return device && device->postLight(mlux) == kIOReturnSuccess;
}

extern "C" bool native_light_taken(void)
{
    Tb321fuPointer *device = __atomic_load_n(&light, __ATOMIC_ACQUIRE);
    return device && device->lightTaken();
}

__attribute__((noreturn)) static void finish()
{
    thread_terminate(current_thread());
    __builtin_unreachable();
}

__attribute__((noreturn)) static void refuse(int step)
{
    native_pointer_state = -step;
    printf("tb321fu input: pointer not started (%d)\n", -step);
    finish();
}

static int make(Tb321fuPointer::Kind kind, Tb321fuPointer **made)
{
    OSObject *object = OSMetaClass::allocClassWithName("Tb321fuPointer");
    Tb321fuPointer *device = OSDynamicCast(Tb321fuPointer, object);
    IOService *parent = IOService::getResourceService();
    if (!device || !parent || !device->init(nullptr)) {
        OSSafeReleaseNULL(object);
        return 2;
    }
    device->kind = kind;
    if (!device->attach(parent)) {
        device->release();
        return 3;
    }
    if (!device->start(parent)) {
        device->detach(parent);
        device->release();
        return 4;
    }
    *made = device;
    return 0;
}

// Messages from the USB console: 0xa5, type, length, the bytes, and the sum of type, length and bytes. Type 'P' is buttons, x, y (16 bits,
// low byte first) and wheel; type 'K' is a keyboard report; type 'T' is the fingers on the touch screen, five bytes each (number, x, y) or one byte for none; type 'R'
// is the seconds left until the tablet restarts (16 bits); type 'C' is a setting and its value (tb321fu_tune in Display.cpp); type 'B' is a
// press of the tablet's buttons (Tb321fuPower.h); type 'W' is the seconds after which a sleeping tablet wakes by itself (16 bits, 0 never). What is typed is never printed: it may be a password.
__attribute__((noreturn)) static void remote(void *, wait_result_t)
{
    enum {Idle, Type, Length, Body, Sum} state = Idle;
    uint8_t in[64], body[16] = {}, type = 0, length = 0, have = 0, sum = 0;
    uint32_t good = 0, bad = 0, lost = 0, quiet = 0, shown = 0;
    bool pressed = false;
    for (;;) {
        const uint32_t n = tb321fu_usb_console_read(in, sizeof(in));
        if (!n) {
            IOSleep(2);
            // A key whose release got lost must not repeat for ever.
            if (pressed && ++quiet > 1000) {
                uint8_t none[Tb321fuPointer::kKeyboardBytes] = {};
                (void)keyboard->post(none, sizeof(none));
                pressed = false;
            }
            continue;
        }
        quiet = 0;
        for (uint32_t i = 0; i < n; ++i) {
            const uint8_t c = in[i];
            if (state == Idle) {
                state = c == 0xa5 ? Type : Idle;
                continue;
            }
            if (state == Sum) {
                state = Idle;
                if (c != sum) {
                    ++bad;
                    continue;
                }
                ++good;
                if (type == 'K' && length == Tb321fuPointer::kKeyboardBytes) {
                    pressed = false;
                    for (unsigned k = 0; k < length; ++k) {
                        pressed = pressed || body[k];
                    }
                    if (!keyboard->listening() || keyboard->post(body, length)) {
                        ++lost;
                    }
                } else if (type == 'P' && length == 6) {
                    if (!pointer->listening() || pointer->post(body[0] & 7, uint32_t(body[1] | body[2] << 8),
                                                               uint32_t(body[3] | body[4] << 8), int8_t(body[5]))) {
                        ++lost;
                    }
                } else if (type == 'T' && (length == 1 || length % 5 == 0)) {
                    struct native_finger fingers[3];
                    const unsigned count = length / 5;
                    for (unsigned k = 0; k < count; ++k) {
                        const uint8_t *f = body + 5 * k;
                        fingers[k] = {f[0] + 100, int(uint32_t(f[1] | f[2] << 8) * (kNativeTouchWidth - 1) / 0x7fff),
                                      int(uint32_t(f[3] | f[4] << 8) * (kNativeTouchHeight - 1) / 0x7fff)};
                    }
                    lost += !screenPost(fingers, count, true);
                } else if (type == 'R' && length == 2) {
                    const uint32_t left = uint32_t(body[0] | body[1] << 8), end = tb321fu_wdt_end_in(left);
                    printf("tb321fu input: restart in %u s asked, deadline %u s\n", left, end);
                } else if (type == 'S' && length == 12) {
                    lost += !playAsk(body);
                } else if (type == 'C' && length == 2 && tb321fu_beat_set(body[0], body[1])) {
                    tb321fu_trace(kTraceMark, uint32_t(body[0]) << 8 | body[1]);
                } else if (type == 'C' && length == 2 && body[0] < 7) {
                    tb321fu_trace(kTraceMark, uint32_t(body[0]) << 8 | body[1]);
                    tb321fu_tune[body[0]] = body[1];
                } else if (type == 'C' && length == 2 && body[0] >= 8 && body[0] < 16) {
                    tb321fu_trace(kTraceMark, uint32_t(body[0]) << 8 | body[1]);
                    tb321fu_clocks_set(body[0] - 8u, body[1]);
                } else if (type == 'C' && length == 2 && body[0] >= 16 && body[0] < 48) {
                    tb321fu_extras_set(body[0] - 16u, body[1]);
                    printf("tb321fu input: setting %u is %u\n", body[0], body[1]);
                } else if (type == 'B' && length == 1) {
                    tb321fu_buttons_press(body[0]);
                } else if (type == 'W' && length == 2) {
                    const uint32_t seconds = uint32_t(body[0] | body[1] << 8);
                    tb321fu_sleep_wake_after(seconds);
                    printf("tb321fu input: a sleep ends after %u s\n", seconds);
                }
                continue;
            }
            sum = state == Type ? c : uint8_t(sum + c);
            if (state == Type) {
                type = c;
                state = Length;
            } else if (state == Length) {
                length = c;
                have = 0;
                state = !length || length > sizeof(body) ? Idle : Body;
                bad += state == Idle;
            } else {
                body[have++] = c;
                state = have == length ? Sum : Body;
            }
        }
        if (good + bad >= shown) {
            printf("tb321fu input: remote messages %u bad %u lost %u\n", good, bad, lost);
            if (screen) {
                screen->tell();
            }
            shown = good + bad + 200;
        }
    }
}

static void startPointer(void *, wait_result_t)
{
    unsigned mode = 0, remotes = 0;
    PE_parse_boot_argn("tb321fu-pointer", &mode, sizeof(mode));
    PE_parse_boot_argn("tb321fu-remote", &remotes, sizeof(remotes));
    if (native_pointer_state) {
        refuse(1);
    }
    Tb321fuPointer *device = nullptr;
    if (const int step = make(Tb321fuPointer::Pointer, &device)) {
        refuse(step);
    }
    native_pointer_state = 1;
    __atomic_store_n(&pointer, device, __ATOMIC_RELEASE);
    printf("tb321fu input: pointer started\n");
    Tb321fuPointer *edge = nullptr;
    if (const int step = make(Tb321fuPointer::Buttons, &edge)) {
        printf("tb321fu input: buttons not started (%d)\n", step);
    } else {
        __atomic_store_n(&buttons, edge, __ATOMIC_RELEASE);
    }
    if (remotes == 1) {
        thread_t thread = nullptr;
        const int step = make(Tb321fuPointer::Keyboard, &keyboard);
        const bool runs = !step && kernel_thread_start(remote, nullptr, &thread) == KERN_SUCCESS;
        if (runs) {
            thread_deallocate(thread);
        }
        printf("tb321fu input: keyboard %s (%d)\n", runs ? "started" : "not started", step);
    }
    unsigned touches = 0;
    if (PE_parse_boot_argn("tb321fu-touch-screen", &touches, sizeof(touches)) && touches) {
        Tb321fuPointer *made = nullptr;
        const int step = make(Tb321fuPointer::Screen, &made);
        if (!step) {
            tb321fu_tune[0] = touches == 1;
            __atomic_store_n(&screen, made, __ATOMIC_RELEASE);
        }
        printf("tb321fu input: touch screen %s (%d)\n", step ? "not started" : "started", step);
    }
    unsigned waited = 0;
    while (!device->listening() && waited < 300) {
        IOSleep(1000);
        ++waited;
    }
    printf("tb321fu input: pointer event driver %s after %u s\n", device->listening() ? "attached" : "absent", waited);
    if (mode == 2 && device->listening()) {
        // A slow rectangle, one side in four seconds, for about four minutes.
        static const uint32_t corners[5][2] = {{0x1800, 0x1800}, {0x6800, 0x1800}, {0x6800, 0x6800}, {0x1800, 0x6800},
                                               {0x1800, 0x1800}};
        for (unsigned lap = 0; lap < 15; ++lap) {
            for (unsigned side = 0; side < 4; ++side) {
                for (unsigned step = 0; step < 100; ++step) {
                    const uint32_t *a = corners[side], *b = corners[side + 1];
                    device->post(0, (a[0] * (100 - step) + b[0] * step) / 100, (a[1] * (100 - step) + b[1] * step) / 100);
                    IOSleep(40);
                }
            }
            uint32_t good = 0, bad = 0;
            device->counts(&good, &bad);
            printf("tb321fu input: pointer lap %u, reports %u failed %u\n", lap, good, bad);
        }
    }
    finish();
}

extern "C" bool native_pointer_load(OSReturn *result)
{
    unsigned mode = 0;
    *result = kOSReturnSuccess;
    if (!PE_parse_boot_argn("tb321fu-pointer", &mode, sizeof(mode)) || !mode) {
        return false;
    }
    OSReturn loaded = OSKextLoadKextWithIdentifier("com.apple.iokit.IOHIDFamily");
    *result = loaded;
    if (loaded != kOSReturnSuccess && loaded != kOSKextReturnStartStopError) {
        native_pointer_state = -1;
        return false;
    }
    return true;
}

extern "C" void native_pointer_start(void)
{
    unsigned mode = 0;
    thread_t thread = nullptr;
    if (!PE_parse_boot_argn("tb321fu-pointer", &mode, sizeof(mode)) || !mode) {
        return;
    }
    if (kernel_thread_start(startPointer, nullptr, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    } else {
        native_pointer_state = -5;
        printf("tb321fu input: pointer not started (-5)\n");
    }
}

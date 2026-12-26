// Touchpad Helper: makes the touchpad of the A1916 Bluetooth keyboard work in macOS.
// It reads only the touchpad's reports (number 6); key presses are thrown away unread. Nothing is stored or sent.
#import <AppKit/AppKit.h>
#import <IOKit/hid/IOHIDManager.h>
#import <IOKit/hidsystem/IOHIDLib.h>
#include "engine.h"

static Engine gEngine;
static CGPoint gAt; static int gHeld = -1, gClicks; static double gClickTime; static CGPoint gClickAt; static bool gNatural = true;
static double gRestX, gRestY; static long gReports, gMoves; static CGEventSourceRef gSource; static dispatch_source_t gTimer; static bool gFast;

static double now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e9; }
static void say(NSString *s) {
  static NSDateFormatter *f; if (!f) { f = [NSDateFormatter new]; f.dateFormat = @"HH:mm:ss"; }
  printf("%s %s\n", [f stringFromDate:NSDate.date].UTF8String, s.UTF8String); fflush(stdout);
}
static void whereIsPointer(void) { CGEventRef e = CGEventCreate(NULL); if (e) { gAt = CGEventGetLocation(e); CFRelease(e); } }

static void postMouse(CGEventType type, int button, double dx, double dy) {
  CGEventRef e = CGEventCreateMouseEvent(gSource, type, gAt, button ? kCGMouseButtonRight : kCGMouseButtonLeft);
  if (!e) return;
  if (type != kCGEventMouseMoved) CGEventSetIntegerValueField(e, kCGMouseEventClickState, gClicks);
  CGEventSetIntegerValueField(e, kCGMouseEventDeltaX, lround(dx)); CGEventSetIntegerValueField(e, kCGMouseEventDeltaY, lround(dy));
  CGEventPost(kCGHIDEventTap, e); CFRelease(e);
}
static void doMove(double dx, double dy) {
  CGPoint to = { gAt.x + dx, gAt.y + dy }; CGDirectDisplayID d[8]; uint32_t n = 0;
  if (CGGetDisplaysWithPoint(to, 8, d, &n) != kCGErrorSuccess || !n) {  // off the edge: stay on the screen it is on
    if (CGGetDisplaysWithPoint(gAt, 8, d, &n) != kCGErrorSuccess || !n) d[0] = CGMainDisplayID();
    CGRect b = CGDisplayBounds(d[0]);
    to.x = fmin(fmax(to.x, CGRectGetMinX(b)), CGRectGetMaxX(b) - 1); to.y = fmin(fmax(to.y, CGRectGetMinY(b)), CGRectGetMaxY(b) - 1);
  }
  gAt = to; gMoves++;
  postMouse(gHeld < 0 ? kCGEventMouseMoved : gHeld ? kCGEventRightMouseDragged : kCGEventLeftMouseDragged, gHeld, dx, dy);
}
static void doButton(int which, bool down) {
  if (down) {
    if (gHeld < 0) whereIsPointer();
    double t = now();
    gClicks = t - gClickTime < NSEvent.doubleClickInterval && hypot(gAt.x - gClickAt.x, gAt.y - gClickAt.y) < 5 ? gClicks + 1 : 1;
    gClickTime = t; gClickAt = gAt; gHeld = which;
  }
  postMouse(which ? (down ? kCGEventRightMouseDown : kCGEventRightMouseUp) : (down ? kCGEventLeftMouseDown : kCGEventLeftMouseUp), which, 0, 0);
  if (!down) gHeld = -1;
}
static void doScroll(double dx, double dy, int phase, int momentum) {
  if (!gNatural) { dx = -dx; dy = -dy; }
  if (phase == ScrollBegan || momentum == 1) gRestX = gRestY = 0;
  gRestX += dx; gRestY += dy;
  int x = (int)gRestX, y = (int)gRestY; gRestX -= x; gRestY -= y;
  if (!x && !y && (phase == ScrollChanged || momentum == 2)) return;
  CGEventRef e = CGEventCreateScrollWheelEvent2(gSource, kCGScrollEventUnitPixel, 2, y, x, 0);
  if (!e) return;
  CGEventSetIntegerValueField(e, kCGScrollWheelEventIsContinuous, 1);
  CGEventSetIntegerValueField(e, kCGScrollWheelEventScrollPhase, phase);
  CGEventSetIntegerValueField(e, kCGScrollWheelEventMomentumPhase, momentum);
  CGEventPost(kCGHIDEventTap, e); CFRelease(e);
}
static void postKey(CGKeyCode key, bool down, CGEventFlags flags) {
  CGEventRef e = CGEventCreateKeyboardEvent(gSource, key, down);
  if (!e) return;
  CGEventSetFlags(e, flags); CGEventPost(kCGHIDEventTap, e); CFRelease(e);
}
// The same as Control and an arrow key. macOS keeps the modifiers of the last key event until the next one, so Control has to be let go
// as a key of its own: without that every later click was a right click.
static void doSwipe(Swipe way) {
  CGKeyCode key = (CGKeyCode[]){ 124, 123, 126, 125 }[way];
  const CGEventFlags all = kCGEventFlagMaskControl | kCGEventFlagMaskCommand | kCGEventFlagMaskAlternate | kCGEventFlagMaskShift;
  CGEventFlags before = CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState) & all, with = before | kCGEventFlagMaskControl;
  bool held = before & kCGEventFlagMaskControl;                        // by the user's own finger: leave it
  if (!held) postKey(59, true, with);
  for (int down = 1; down >= 0; down--) postKey(key, down, with | kCGEventFlagMaskSecondaryFn | kCGEventFlagMaskNumericPad);
  if (held) return;
  postKey(59, false, before);
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 60 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
    say(CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState) & kCGEventFlagMaskControl ? @"swipe sent, Control is down" : @"swipe sent, Control is up");
  });
}
static void loadSettings(void) {                                       // defaults write local.touchpad-helper speed 1.3
  CFPreferencesAppSynchronize(kCFPreferencesCurrentApplication);
  NSUserDefaults *u = NSUserDefaults.standardUserDefaults;
  id g = CFBridgingRelease(CFPreferencesCopyValue(CFSTR("com.apple.swipescrolldirection"), kCFPreferencesAnyApplication,
                                                  kCFPreferencesCurrentUser, kCFPreferencesAnyHost));
  gNatural = g ? [g boolValue] : true;
  gEngine.set = (Settings){ fmin(fmax([u doubleForKey:@"speed"], 0.2), 5), fmin(fmax([u doubleForKey:@"scroll"], 0.2), 5),
                            [u boolForKey:@"tap"], [u boolForKey:@"swipes"] };
}
static void pace(void) {                                               // quick only while a scroll coasts
  bool fast = gEngine.coasting;
  if (fast == gFast) return;
  gFast = fast;
  dispatch_source_set_timer(gTimer, DISPATCH_TIME_NOW, (fast ? 8 : 250) * NSEC_PER_MSEC, (fast ? 1 : 50) * NSEC_PER_MSEC);
}
static void onReport(void *c, IOReturn r, void *sender, IOHIDReportType type, uint32_t number, uint8_t *data, CFIndex size) {
  Contact f[4]; int buttons;
  if (number != 6 || r != kIOReturnSuccess || !decodeA1916(data, size, f, &buttons)) return;
  if (!gReports++) say(@"first touch arrived");
  if (!gEngine.count) { static double at; if (now() - at > 2) { at = now(); loadSettings(); } if (gHeld < 0) whereIsPointer(); }
  engineReport(&gEngine, f, 4, buttons, now());
  pace();
}
static void onAdd(void *c, IOReturn r, void *s, IOHIDDeviceRef d) {
  static uint8_t buffer[64];
  IOHIDDeviceRegisterInputReportCallback(d, buffer, sizeof buffer, onReport, NULL);
  say(@"keyboard connected");
}
static void onRemove(void *c, IOReturn r, void *s, IOHIDDeviceRef d) {
  say([NSString stringWithFormat:@"keyboard gone after %ld touch reports, %ld moves", gReports, gMoves]);
  engineReport(&gEngine, NULL, 0, 0, now() + 1); gReports = gMoves = 0; pace();
}

int main(int argc, char **argv) {
  @autoreleasepool {
    [NSApplication sharedApplication]; [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [NSUserDefaults.standardUserDefaults registerDefaults:@{ @"speed": @1, @"scroll": @1, @"tap": @YES, @"swipes": @YES }];
    bool see = IOHIDCheckAccess(kIOHIDRequestTypeListenEvent) == kIOHIDAccessTypeGranted, act = CGPreflightPostEventAccess();
    say([NSString stringWithFormat:@"started; Input Monitoring %s, Accessibility %s", see ? "yes" : "no", act ? "yes" : "no"]);
    if (!see || !act) {                                                // ask once, then wait; launchd starts it again afterwards
      if (!see) IOHIDRequestAccess(kIOHIDRequestTypeListenEvent);
      if (!act) CGRequestPostEventAccess();
      [NSTimer scheduledTimerWithTimeInterval:2 repeats:YES block:^(NSTimer *t) {
        bool s = IOHIDCheckAccess(kIOHIDRequestTypeListenEvent) == kIOHIDAccessTypeGranted, a = CGPreflightPostEventAccess() || AXIsProcessTrusted();  // the first keeps its old answer
        if (s && a) { say(@"both permissions are there, starting again"); exit(0); }
      }];
      [NSApp run];
    }
    gSource = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
    CGEventSourceSetLocalEventsSuppressionInterval(gSource, 0);
    gEngine.act = (Actions){ doMove, doButton, doScroll, doSwipe }; loadSettings();
    gTimer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler(gTimer, ^{ engineTick(&gEngine, now()); pace(); });
    dispatch_source_set_timer(gTimer, DISPATCH_TIME_NOW, 250 * NSEC_PER_MSEC, 50 * NSEC_PER_MSEC); dispatch_resume(gTimer);
    IOHIDManagerRef m = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
    IOHIDManagerSetDeviceMatching(m, (__bridge CFDictionaryRef)@{ @kIOHIDVendorIDKey: @0x21ce, @kIOHIDProductIDKey: @0xb907 });
    IOHIDManagerRegisterDeviceMatchingCallback(m, onAdd, NULL); IOHIDManagerRegisterDeviceRemovalCallback(m, onRemove, NULL);
    IOHIDManagerScheduleWithRunLoop(m, CFRunLoopGetMain(), kCFRunLoopCommonModes);
    IOReturn r = IOHIDManagerOpen(m, kIOHIDOptionsTypeNone);
    if (r) say([NSString stringWithFormat:@"could not listen: %x", r]);
    [NSApp run];
  }
}

// touchtest - targets to tap on the tablet; measures how far from each one macOS puts the finger. Then a page to draw on with several fingers.
// Each event is a line on standard output. Closes with its Close button, Escape, or after ten minutes.
#import <AppKit/AppKit.h>
#include <sys/stat.h>
static double now(void) { return NSProcessInfo.processInfo.systemUptime; }
#define SAY(...) do { printf(__VA_ARGS__); printf("\n"); fflush(stdout); } while (0)
@interface Page : NSView
@end
@implementation Page {
    NSMutableArray<NSValue *> *targets, *hits; NSUInteger at; BOOL free_; NSPoint down; double downAt, lastTap; double far;
    NSMutableArray *trails; NSMutableDictionary *open_; NSUInteger most, clicks, touches; NSRect closeBox, againBox; NSArray *notes;
}
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (BOOL)isFlipped { return YES; }
- (void)start {
    double w = self.bounds.size.width, h = self.bounds.size.height; NSMutableArray *a = [NSMutableArray new];
    // Small things to hit are mostly near the edges, so the outer targets sit where the menu bar, the Dock and scroll bars are.
    double xs[] = {27, .27 * w, .5 * w, .73 * w, w - 27}, ys[] = {15, .27 * h, .5 * h, .73 * h, h - 27};
    int order[][2] = {{2, 2}, {0, 0}, {4, 4}, {1, 3}, {4, 0}, {2, 1}, {0, 4}, {3, 3}, {0, 2}, {3, 1}, {2, 0}, {4, 2}, {1, 1}, {2, 4}};
    for (int round = 0; round < 2; round++) for (int i = 0; i < 14; i++) [a addObject:@(NSMakePoint(xs[order[i][0]], ys[order[i][1]]))];
    targets = a; hits = [NSMutableArray new]; at = 0; free_ = NO; trails = [NSMutableArray new]; open_ = [NSMutableDictionary new]; most = clicks = touches = 0; notes = nil;
    closeBox = NSMakeRect(w / 2 + 20, h * .62, 160, 54); againBox = NSMakeRect(w / 2 - 180, h * .62, 160, 54);
    self.allowedTouchTypes = NSTouchTypeMaskDirect | NSTouchTypeMaskIndirect;
    SAY("start %.0fx%.0f", w, h); self.needsDisplay = YES;
}
- (void)tapAt:(NSPoint)p from:(const char *)what {
    if (free_ || now() - lastTap < 0.25) return;
    lastTap = now(); NSPoint t = targets[at].pointValue;
    SAY("target %lu %.0f %.0f hit %.1f %.1f off %+.1f %+.1f by %s", (unsigned long)at, t.x, t.y, p.x, p.y, p.x - t.x, p.y - t.y, what);
    [hits addObject:@(p)];
    if (++at == targets.count) [self finish];
    self.needsDisplay = YES;
}
- (void)finish {
    free_ = YES; NSMutableArray *dx = [NSMutableArray new], *dy = [NSMutableArray new]; int close = 0; NSUInteger n = targets.count;
    for (NSUInteger i = 0; i < n; i++) {
        NSPoint t = targets[i].pointValue, p = hits[i].pointValue; [dx addObject:@(p.x - t.x)]; [dy addObject:@(p.y - t.y)];
        close += hypot(p.x - t.x, p.y - t.y) <= 11;
    }
    [dx sortUsingSelector:@selector(compare:)]; [dy sortUsingSelector:@selector(compare:)];
    double mx = ([dx[n / 2] doubleValue] + [dx[n / 2 - 1] doubleValue]) / 2, my = ([dy[n / 2] doubleValue] + [dy[n / 2 - 1] doubleValue]) / 2;
    SAY("result middle %+.1f %+.1f within 11 points %d of %lu", mx, my, close, (unsigned long)n);
    notes = @[[NSString stringWithFormat:@"%d of %lu taps were close. Typical miss: %.0f points %@ and %.0f points %@.", close, (unsigned long)n,
               fabs(mx), mx < 0 ? @"left" : @"right", fabs(my), my < 0 ? @"high" : @"low"],
              @"Lines go from each target to where your finger was seen.", @"Now draw with one or more fingers to look for gaps or jumps."];
}
- (BOOL)button:(NSPoint)p {
    if (!free_) return NO;
    if (NSPointInRect(p, closeBox)) { SAY("closed, most fingers at once %lu", (unsigned long)most); [NSApp terminate:nil]; return YES; }
    if (NSPointInRect(p, againBox)) { [self start]; lastTap = now(); return YES; }
    return NO;
}
- (void)mouseDown:(NSEvent *)e {
    down = [self convertPoint:e.locationInWindow fromView:nil]; downAt = now(); far = 0; clicks++;
    if ([self button:down]) return;
    [self tapAt:down from:"click"];
    if (free_ && !open_.count) { open_[@"m"] = [NSMutableArray arrayWithObject:@(down)]; [trails addObject:open_[@"m"]]; self.needsDisplay = YES; }
}
- (void)mouseDragged:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil]; far = MAX(far, hypot(p.x - down.x, p.y - down.y));
    if (open_[@"m"]) { [open_[@"m"] addObject:@(p)]; self.needsDisplay = YES; }
}
- (void)mouseUp:(NSEvent *)e { [open_ removeObjectForKey:@"m"]; SAY("press %.0f ms moved %.1f", (now() - downAt) * 1000, far); }
- (void)fingers:(NSEvent *)e phase:(const char *)what {
    NSSet<NSTouch *> *all = [e touchesMatchingPhase:NSTouchPhaseTouching inView:self]; most = MAX(most, all.count);
    for (NSTouch *t in [e touchesMatchingPhase:NSTouchPhaseAny inView:self]) {
        if (t.type != NSTouchTypeDirect) continue;
        NSPoint p = [t locationInView:self]; id key = [NSString stringWithFormat:@"%lu", (unsigned long)[(NSObject *)t.identity hash]];
        if (t.phase == NSTouchPhaseBegan) {
            touches++; SAY("finger down %.1f %.1f, %lu at once", p.x, p.y, (unsigned long)all.count);
            if (all.count <= 1 && ![self button:p]) [self tapAt:p from:"touch"];
            if (free_) { open_[key] = [NSMutableArray arrayWithObject:@(p)]; [trails addObject:open_[key]]; }
        } else if (t.phase == NSTouchPhaseMoved) {
            NSPoint q = [[open_[key] lastObject] pointValue]; if (open_[key] && hypot(p.x - q.x, p.y - q.y) > 120) SAY("jump %.0f %.0f to %.0f %.0f", q.x, q.y, p.x, p.y);
            [open_[key] addObject:@(p)];
        } else if (t.phase & (NSTouchPhaseEnded | NSTouchPhaseCancelled)) [open_ removeObjectForKey:key];
    }
    if (free_) self.needsDisplay = YES;
}
- (void)touchesBeganWithEvent:(NSEvent *)e { [self fingers:e phase:"began"]; }
- (void)touchesMovedWithEvent:(NSEvent *)e { [self fingers:e phase:"moved"]; }
- (void)touchesEndedWithEvent:(NSEvent *)e { [self fingers:e phase:"ended"]; }
- (void)touchesCancelledWithEvent:(NSEvent *)e { SAY("finger cancelled"); [self fingers:e phase:"cancelled"]; }
- (void)keyDown:(NSEvent *)e { if (e.keyCode == 53) { SAY("closed with escape"); [NSApp terminate:nil]; } }
- (void)text:(NSString *)s y:(double)y size:(double)size {
    NSDictionary *a = @{NSFontAttributeName: [NSFont systemFontOfSize:size], NSForegroundColorAttributeName: NSColor.whiteColor};
    [s drawAtPoint:NSMakePoint((self.bounds.size.width - [s sizeWithAttributes:a].width) / 2, y) withAttributes:a];
}
- (void)cross:(NSPoint)t color:(NSColor *)c {
    [c set]; NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(t.x - 11, t.y - 11, 22, 22)];
    [b moveToPoint:NSMakePoint(t.x - 17, t.y)]; [b lineToPoint:NSMakePoint(t.x + 17, t.y)]; [b moveToPoint:NSMakePoint(t.x, t.y - 17)]; [b lineToPoint:NSMakePoint(t.x, t.y + 17)];
    b.lineWidth = 1.5; [b stroke];
}
- (void)drawRect:(NSRect)r {
    [[NSColor colorWithWhite:.1 alpha:1] set]; NSRectFill(self.bounds); double h = self.bounds.size.height;
    if (!free_) {
        [self text:@"Tap the middle of each cross, the way you normally would." y:h * .36 size:22];
        [self text:[NSString stringWithFormat:@"%lu of %lu", (unsigned long)at + 1, (unsigned long)targets.count] y:h * .41 size:17];
        [self cross:targets[at].pointValue color:NSColor.systemYellowColor]; return;
    }
    for (NSUInteger i = 0; i < hits.count; i++) {
        NSPoint t = targets[i].pointValue, p = hits[i].pointValue; [self cross:t color:NSColor.systemGrayColor];
        NSBezierPath *b = [NSBezierPath new]; [b moveToPoint:t]; [b lineToPoint:p]; b.lineWidth = 2; [NSColor.systemOrangeColor set]; [b stroke];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(p.x - 4, p.y - 4, 8, 8)] fill];
    }
    NSArray<NSColor *> *colors = @[NSColor.systemBlueColor, NSColor.systemGreenColor, NSColor.systemPinkColor, NSColor.systemTealColor, NSColor.systemPurpleColor]; int k = 0;
    for (NSArray<NSValue *> *trail in trails) {
        [colors[k++ % 5] set]; NSBezierPath *b = [NSBezierPath new]; [b moveToPoint:trail[0].pointValue]; for (NSValue *v in trail) [b lineToPoint:v.pointValue];
        b.lineWidth = 3; [b stroke]; NSPoint e = trail.lastObject.pointValue; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(e.x - 6, e.y - 6, 12, 12)] fill];
    }
    double y = h * .36; for (NSString *s in notes) { [self text:s y:y size:19]; y += 30; }
    [self text:[NSString stringWithFormat:@"Fingers now: %lu   most: %lu", (unsigned long)open_.count, (unsigned long)most] y:y size:17];
    NSArray *names = @[@"Again", @"Close"]; NSRect boxes[] = {againBox, closeBox};
    for (int i = 0; i < 2; i++) {
        [[NSColor colorWithWhite:.3 alpha:1] set]; [[NSBezierPath bezierPathWithRoundedRect:boxes[i] xRadius:14 yRadius:14] fill];
        NSDictionary *a = @{NSFontAttributeName: [NSFont systemFontOfSize:20], NSForegroundColorAttributeName: NSColor.whiteColor}; NSSize z = [names[i] sizeWithAttributes:a];
        [names[i] drawAtPoint:NSMakePoint(NSMidX(boxes[i]) - z.width / 2, NSMidY(boxes[i]) - z.height / 2) withAttributes:a];
    }
}
@end
@interface Window : NSWindow
@end
@implementation Window
- (BOOL)canBecomeKeyWindow { return YES; }
@end
int main(void) { @autoreleasepool {
    struct stat a, b;   // opened from the Finder there is no terminal, so the lines go to a file
    if (!fstat(1, &a) && !stat("/dev/null", &b) && a.st_rdev == b.st_rdev) freopen([NSHomeDirectory() stringByAppendingPathComponent:@"touchtest.log"].fileSystemRepresentation, "a", stdout);
    NSApplication *app = NSApplication.sharedApplication; app.activationPolicy = NSApplicationActivationPolicyRegular;
    NSScreen *screen = NSScreen.mainScreen;
    Window *w = [[Window alloc] initWithContentRect:screen.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    w.level = NSScreenSaverWindowLevel; Page *p = [[Page alloc] initWithFrame:NSMakeRect(0, 0, screen.frame.size.width, screen.frame.size.height)];
    w.contentView = p; [p start]; [w makeKeyAndOrderFront:nil]; [w makeFirstResponder:p]; [app activateIgnoringOtherApps:YES];
    [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationDidChangeScreenParametersNotification object:nil queue:nil usingBlock:^(NSNotification *n) {
        NSRect f = NSScreen.mainScreen.frame; if (NSEqualSizes(f.size, w.frame.size)) return;
        [w setFrame:f display:YES]; [p start];
    }];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 600 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ SAY("closed after ten minutes"); [NSApp terminate:nil]; });
    [app run];
} return 0; }

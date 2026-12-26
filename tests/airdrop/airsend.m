// airsend.m - opens macOS's own AirDrop window for the file named in /tmp/airsend.path (or the first argument) and writes what came of it to /tmp/airsend.log.
#import <AppKit/AppKit.h>
static void say(NSString *s) { FILE *f = fopen("/tmp/airsend.log", "a"); fprintf(f, "%s\n", s.UTF8String); fclose(f); }
@interface D : NSObject <NSApplicationDelegate, NSSharingServiceDelegate> @end
@implementation D
- (void)applicationDidFinishLaunching:(NSNotification *)n {
    NSString *p = NSProcessInfo.processInfo.arguments.count > 1 ? NSProcessInfo.processInfo.arguments[1] : [[NSString stringWithContentsOfFile:@"/tmp/airsend.path" encoding:4 error:nil] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    NSSharingService *s = [NSSharingService sharingServiceNamed:NSSharingServiceNameSendViaAirDrop]; NSArray *i = @[[NSURL fileURLWithPath:p]]; s.delegate = self;
    say([NSString stringWithFormat:@"%@ can send: %d", p, [s canPerformWithItems:i]]); [NSApp activateIgnoringOtherApps:YES]; [s performWithItems:i]; }
- (void)sharingService:(NSSharingService *)s didShareItems:(NSArray *)i { say(@"SENT"); [NSApp terminate:nil]; }
- (void)sharingService:(NSSharingService *)s didFailToShareItems:(NSArray *)i error:(NSError *)e { say([NSString stringWithFormat:@"FAILED %@ %ld", e.localizedDescription, e.code]); [NSApp terminate:nil]; }
@end
int main(void) { @autoreleasepool { [NSApplication sharedApplication]; D *d = [D new]; NSApp.delegate = d; [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular]; [NSApp run]; } }

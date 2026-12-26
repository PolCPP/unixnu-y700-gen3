// readonly.c - for the drive test: while it runs, macOS mounts nothing from an external drive but CD and DVD file systems, which it can only read.
#include <DiskArbitration/DiskArbitration.h>
#include <stdio.h>
#include <stdlib.h>
static DADissenterRef ask(DADiskRef disk, void *x)
{
    (void)x; CFDictionaryRef d = DADiskCopyDescription(disk); if (!d) return NULL;
    CFStringRef kind = CFDictionaryGetValue(d, kDADiskDescriptionVolumeKindKey); CFBooleanRef in = CFDictionaryGetValue(d, kDADiskDescriptionDeviceInternalKey);
    CFStringRef bus = CFDictionaryGetValue(d, kDADiskDescriptionDeviceProtocolKey);
    char k[64] = "", b[64] = ""; if (kind) CFStringGetCString(kind, k, 64, kCFStringEncodingUTF8); if (bus) CFStringGetCString(bus, b, 64, kCFStringEncodingUTF8);
    const int usb = !strcmp(b, "USB") || (in && !CFBooleanGetValue(in) && strcmp(b, "Virtual Interface") && strcmp(b, "Disk Image")); CFRelease(d);
    const int no = usb && strcmp(k, "cd9660") && strcmp(k, "udf");
    printf("%s kind '%s' bus '%s': %s\n", DADiskGetBSDName(disk), k, b, no ? "not mounted" : "may mount"); fflush(stdout);
    return no ? DADissenterCreate(NULL, kDAReturnNotPermitted, CFSTR("read only test")) : NULL;
}
static void seen(DADiskRef disk, void *x) { (void)x; printf("appeared %s\n", DADiskGetBSDName(disk)); fflush(stdout); }
int main(int n, char **v)
{
    DASessionRef s = DASessionCreate(NULL);
    DARegisterDiskMountApprovalCallback(s, NULL, ask, NULL); DARegisterDiskAppearedCallback(s, NULL, seen, NULL);
    DASessionScheduleWithRunLoop(s, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, n > 1 ? atoi(v[1]) : 600, 0); return 0;
}

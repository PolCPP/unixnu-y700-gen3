// where.c [owner] - the windows on the screen, front first: owner, layer, place as parts of the screen
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
int main(void){CGRect s=CGDisplayBounds(CGMainDisplayID());CFArrayRef a=CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly|kCGWindowListExcludeDesktopElements,0);
for(CFIndex i=0;a&&i<CFArrayGetCount(a);++i){CFDictionaryRef w=CFArrayGetValueAtIndex(a,i);char n[64]="?";CFStringRef o=CFDictionaryGetValue(w,kCGWindowOwnerName);if(o)CFStringGetCString(o,n,64,kCFStringEncodingUTF8);
CGRect r;CGRectMakeWithDictionaryRepresentation(CFDictionaryGetValue(w,kCGWindowBounds),&r);int l=0;CFNumberGetValue(CFDictionaryGetValue(w,kCGWindowLayer),kCFNumberIntType,&l);
printf("%s layer %d: %.3f %.3f to %.3f %.3f\n",n,l,r.origin.x/s.size.width,r.origin.y/s.size.height,CGRectGetMaxX(r)/s.size.width,CGRectGetMaxY(r)/s.size.height);}}

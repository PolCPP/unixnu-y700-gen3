// voluuid.c - what macOS answers about the volume a path is on (the cache cleaner needs all of these).
#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <sys/attr.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>
#include <uuid/uuid.h>
int main(int c,char**v){for(int i=1;i<c;i++){struct statfs s;struct stat st;if(statfs(v[i],&s)||stat(v[i],&st)){perror(v[i]);continue;}
  printf("%s: on %s from %s type %s flags %x\n",v[i],s.f_mntonname,s.f_mntfromname,s.f_fstypename,s.f_flags);
  struct attrlist a={.bitmapcount=5,.volattr=ATTR_VOL_INFO|ATTR_VOL_UUID};struct{uint32_t n;uuid_t u;}__attribute__((packed))r={0};
  char t[40]="-";int e=getattrlist(s.f_mntonname,&a,&r,sizeof r,0);if(!e)uuid_unparse(r.u,t);printf("  getattrlist %d uuid %s\n",e,t);
  CFUUIDRef f=FSEventsCopyUUIDForDevice(st.st_dev);CFStringRef fs=f?CFUUIDCreateString(0,f):0;char b[64]="NULL";if(fs)CFStringGetCString(fs,b,64,kCFStringEncodingUTF8);printf("  FSEvents uuid %s\n",b);
  DASessionRef da=DASessionCreate(0);DADiskRef d=da?DADiskCreateFromBSDName(0,da,s.f_mntfromname):0;CFDictionaryRef q=d?DADiskCopyDescription(d):0;
  printf("  DiskArbitration disk %p description %p\n",(void*)d,(void*)q);if(q){CFTypeRef u=CFDictionaryGetValue(q,kDADiskDescriptionVolumeUUIDKey),p=CFDictionaryGetValue(q,kDADiskDescriptionVolumePathKey);
    CFStringRef o=CFStringCreateWithFormat(0,0,CFSTR("  DA uuid %@ path %@"),u,p);char l[400]="?";CFStringGetCString(o,l,400,kCFStringEncodingUTF8);puts(l);}}}

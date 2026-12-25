#import <Foundation/Foundation.h>
#include <fcntl.h>
#include <sys/attr.h>
#include <sys/param.h>
#include <unistd.h>
#include <sys/mount.h>
static void full(const char *p, unsigned long opt, const char *name){
  struct attrlist a={.bitmapcount=ATTR_BIT_MAP_COUNT,.commonattr=ATTR_CMN_FULLPATH};
  struct {uint32_t n; attrreference_t r; char b[1024];} __attribute__((packed)) o={0};
  int e=getattrlist(p,&a,&o,sizeof o,opt); printf("  %s %s\n",name,e?strerror(errno):(char*)&o.r+o.r.attr_dataoffset);
}
int main(int c,char**v){
  for(int i=1;i<c;i++){ printf("%s\n",v[i]); char b[1024]="?"; int f=open(v[i],O_RDONLY);
    fcntl(f,F_GETPATH,b); printf("  F_GETPATH %s\n",b); strcpy(b,"?"); fcntl(f,F_GETPATH_NOFIRMLINK,b); printf("  NOFIRMLINK %s\n",b);
    printf("  realpath %s\n",realpath(v[i],b)?b:"-"); full(v[i],0,"FULLPATH"); full(v[i],0x20/*FSOPT_NOFOLLOW_ANY?*/,"FULLPATH+20");
    struct attrlist a; (void)a; struct statfs s; statfs(v[i],&s); printf("  mnt %s\n",s.f_mntonname);
    NSURL*u=[NSURL fileURLWithPath:@(v[i])]; NSString*q=nil; [u getResourceValue:&q forKey:NSURLCanonicalPathKey error:nil]; NSURL *vol=nil; [u getResourceValue:&vol forKey:NSURLVolumeURLKey error:nil]; id ref=[u fileReferenceURL];
    NSData*bm=[u bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil relativeToURL:nil error:nil]; BOOL st; NSURL*r=bm?[NSURL URLByResolvingBookmarkData:bm options:0 relativeToURL:nil bookmarkDataIsStale:&st error:nil]:nil;
    printf("  canonical %s\n  volume %s\n  reference->path %s\n  bookmark %s\n",q.UTF8String,vol.path.UTF8String,[[ref filePathURL] path].UTF8String,r.path.UTF8String);
  } }

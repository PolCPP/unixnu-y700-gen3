// selgap.m - the methods AppleMetalOpenGLRenderer (OpenCL, OpenGL) calls that our Metal classes lack while Apple's have them.
#import <Metal/Metal.h>
#import <objc/runtime.h>
#import <mach-o/dyld.h>
#import <mach-o/getsect.h>
#import <dlfcn.h>
int main(int c,char**v){@autoreleasepool{
  id<MTLDevice> d=MTLCreateSystemDefaultDevice();
  const char*p="/System/Library/Extensions/AppleMetalOpenGLRenderer.bundle/Contents/MacOS/AppleMetalOpenGLRenderer";
  void*h=dlopen(p,RTLD_NOW); if(!h){printf("dlopen %s\n",dlerror());return 1;}
  const struct mach_header_64*m=0; for(uint32_t i=0;i<_dyld_image_count();i++) if(strstr(_dyld_get_image_name(i),"AppleMetalOpenGLRenderer")) m=(void*)_dyld_get_image_header(i);
  unsigned long n=0; SEL*s=0; const char*seg[]={"__DATA","__DATA_CONST","__AUTH_CONST","__DATA_DIRTY"};
  for(int i=0;i<4&&!s;i++) s=(SEL*)getsectiondata(m,seg[i],"__objc_selrefs",&n);
  n/=8; printf("selectors %lu, device %s\n",n,object_getClassName(d));
  if(c>1){for(unsigned long i=0;i<n;i++)printf("%s\n",sel_getName(s[i]));return 0;}
  // every selector no class of ours has, though a Metal.framework class or protocol has it
  unsigned k=0; Class*all=objc_copyClassList(&k); NSMutableArray*ours=[NSMutableArray new],*metal=[NSMutableArray new];
  for(unsigned i=0;i<k;i++){const char*im=class_getImageName(all[i]),*nm=class_getName(all[i]); if(!strncmp(nm,"NMV2",4))[ours addObject:all[i]]; else if(im&&strstr(im,"/Metal.framework/"))[metal addObject:all[i]];}
  printf("ours %lu, metal %lu\n",ours.count,metal.count);
  for(unsigned long i=0;i<n;i++){int o=0;NSMutableString*w=[NSMutableString new];
    if(class_getInstanceMethod([NSObject class],s[i])) continue;
    for(Class x in ours) if(class_getInstanceMethod(x,s[i])) o++;
    for(Class x in metal) if(class_getInstanceMethod(x,s[i])) [w appendFormat:@" %s",class_getName(x)];
    if(!o) printf("MISSING %s |%s\n",sel_getName(s[i]),[w substringToIndex:MIN(w.length,200)].UTF8String);
  }}return 0;}

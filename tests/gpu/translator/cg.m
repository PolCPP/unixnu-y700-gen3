// cg SRC OUT ARGS... : MTLCompiler request 13 in-process, as the driver does it
#import <Foundation/Foundation.h>
#include <dlfcn.h>
typedef void (^R)(int32_t,const void*,size_t,const char*);
int main(int c,char**v){@autoreleasepool{NSString*base=@"/System/Library/PrivateFrameworks/MTLCompiler.framework";void*l=dlopen([base stringByAppendingString:@"/MTLCompiler"].UTF8String,RTLD_NOW);
 if(!l)for(NSString*e in [[[NSFileManager defaultManager]contentsOfDirectoryAtPath:[base stringByAppendingString:@"/Versions"] error:nil] sortedArrayUsingSelector:@selector(compare:)])if(!l)l=dlopen([NSString stringWithFormat:@"%@/Versions/%@/MTLCompiler",base,e].UTF8String,RTLD_NOW);
 if(!l){puts(dlerror());return 1;}void*(*mk)(const char*)=dlsym(l,"MTLCodeGenServiceCreate");void(*bd)(void*,void*,uint32_t,const void*,size_t,R)=dlsym(l,"MTLCodeGenServiceBuildRequest");void*s=mk("cg");
 NSData*src=[NSData dataWithContentsOfFile:@(v[1])];const char*o=v[3];uint64_t sb=(src.length+4)&~3ull,ob=strlen(o)+1;NSMutableData*r=[NSMutableData dataWithLength:16+sb+ob];char*p=r.mutableBytes;memcpy(p,&sb,8);memcpy(p+8,&ob,8);memcpy(p+16,src.bytes,src.length);memcpy(p+16+sb,o,ob);
 dispatch_semaphore_t w=dispatch_semaphore_create(0);[NSThread detachNewThreadWithBlock:^{}];
 bd(s,0,13,r.bytes,r.length,^(int32_t st,const void*q,size_t n,const char*m){printf("status %d, %zu bytes, %s\n",st,n,m?m:"");if(q&&n)[[NSData dataWithBytes:q length:n] writeToFile:@(v[2]) atomically:NO];dispatch_semaphore_signal(w);});dispatch_semaphore_wait(w,dispatch_time(0,20e9));}}

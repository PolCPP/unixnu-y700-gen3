// SPDX-License-Identifier: BSD-2-Clause-Patent
// window [seconds per size] - the GPU reads areas of growing size again and again, through its caches: below its own cache, inside the chip's shared
// cache and beyond it, as bytes, words and vectors. Every sum is checked. The one that stopped the tablet lives between 1 and 3 MB.
// Run with NM_AIR_STRETCHES=0, or the loads take the other path.
#import <Metal/Metal.h>
#import <mach/mach_time.h>
static NSString *src = @"#include <metal_stdlib>\nusing namespace metal;\n"
"#define WALK(T,SUM,STEP) uint a=0,at=((i*2654435761u)%(k.x/4096))*4096/sizeof(T);for(uint n=0;n<256;n++)a+=SUM(s[at+n*STEP]);o[i]=a;\n"
"kernel void w1(device const uchar*s[[buffer(0)]],device uint*o[[buffer(1)]],constant uint2&k[[buffer(2)]],uint i[[thread_position_in_grid]]){WALK(uchar,uint,1)}\n"
"kernel void w4(device const uint*s[[buffer(0)]],device uint*o[[buffer(1)]],constant uint2&k[[buffer(2)]],uint i[[thread_position_in_grid]]){WALK(uint,uint,1)}\n"
"inline uint all(uint4 v){return v.x+v.y+v.z+v.w;}\n"
"kernel void w16(device const uint4*s[[buffer(0)]],device uint*o[[buffer(1)]],constant uint2&k[[buffer(2)]],uint i[[thread_position_in_grid]]){WALK(uint4,all,1)}\n"
"kernel void same(device const uint*s[[buffer(0)]],device uint*o[[buffer(1)]],constant uint2&k[[buffer(2)]],uint i[[thread_position_in_grid]]){uint a=0,at=((i*2654435761u)%(k.x/4096))*1024;for(uint n=0;n<256;n++)a+=s[at+(n>>2)];o[i]=a;}\n";
static double now(void){static mach_timebase_info_data_t t;if(!t.denom)mach_timebase_info(&t);return (double)mach_absolute_time()*t.numer/t.denom/1e9;}
int main(int argc,char**argv){@autoreleasepool{ setvbuf(stdout,NULL,_IONBF,0);
 const double each=argc>1?atof(argv[1]):0.5; id<MTLDevice> d=MTLCreateSystemDefaultDevice(); NSError *e=nil; id<MTLLibrary> l=[d newLibraryWithSource:src options:nil error:&e]; if(!l){puts(e.description.UTF8String);return 1;}
 id<MTLCommandQueue> q=[d newCommandQueue]; const uint32_t B=32<<20,T=1<<16; id<MTLBuffer> s=[d newBufferWithLength:B options:0],o=[d newBufferWithLength:T*4 options:0];
 uint8_t *p=s.contents; for(uint32_t i=0;i<B;i++)p[i]=(uint8_t)(i*31+(i>>12)*7);
 const char *f[]={"w1","w4","w16","same"}; const int width[]={1,4,16,4}; const uint32_t kib[]={64,512,1024,1536,2048,3072,6144,24576}; int bad=0; const double t0=now();
 const char *only=getenv("ONLY"),*big=getenv("KIB");                                       // ONLY=w16 one kind, KIB=2048 one size
 for(int j=0;j<4;j++){ if(only&&strcmp(only,f[j]))continue; id<MTLComputePipelineState> pso=[d newComputePipelineStateWithFunction:[l newFunctionWithName:@(f[j])] error:&e]; if(!pso){puts(e.description.UTF8String);return 1;}
  for(int w=0;w<8;w++){ if(big&&atoi(big)!=(int)kib[w])continue; printf("> %s %u KiB:",f[j],kib[w]); uint32_t k[2]={kib[w]<<10,0}; long jobs=0,wrong=0; double g=0; const double began=now();
   while(now()-began<each||!jobs){@autoreleasepool{ id<MTLCommandBuffer> c=[q commandBuffer]; id<MTLComputeCommandEncoder> x=[c computeCommandEncoder]; [x setComputePipelineState:pso];[x setBuffer:s offset:0 atIndex:0];[x setBuffer:o offset:0 atIndex:1];[x setBytes:k length:8 atIndex:2];
     for(int r=0;r<8;r++)[x dispatchThreadgroups:MTLSizeMake(T/64,1,1) threadsPerThreadgroup:MTLSizeMake(64,1,1)]; [x endEncoding];[c commit];[c waitUntilCompleted]; g+=c.GPUEndTime-c.GPUStartTime; jobs++; if(c.status!=MTLCommandBufferStatusCompleted)wrong+=1000000;
     const uint32_t *r=o.contents; for(uint32_t i=(uint32_t)jobs%61;i<T;i+=61){ const uint32_t at=((i*2654435761u)%(k[0]/4096))*4096; uint32_t a=0; for(uint32_t n=0;n<256;n++){ if(j==0)a+=p[at+n]; else if(j==3)a+=((const uint32_t*)(p+at))[n>>2]; else for(int m=0;m<width[j]/4;m++)a+=((const uint32_t*)(p+at))[n*width[j]/4+m]; } wrong+=a!=r[i]; } }}
   printf(" %.1f GB/s, %ld jobs, %ld wrong\n",(double)jobs*8*T*256*width[j]/g/1e9,jobs,wrong); bad+=wrong!=0; } }
 printf("window: %s, %.0f s\n",bad?"WRONG":"all right",now()-t0); return bad!=0; }}

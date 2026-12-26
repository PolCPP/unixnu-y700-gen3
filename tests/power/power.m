// power.m [part ...] - what the GPU gives by kind of work, each part about 2 s: multiply-adds, buffer and texture speed, cost of a job and of a dispatch.
// Best of the repeats, timed by the GPU's own clock where it gives one (g) and by the wall (w).
#import <Metal/Metal.h>
#import <mach/mach_time.h>
static NSString *src = @"#include <metal_stdlib>\nusing namespace metal;\n"
"template<typename T,typename S> T mad4(uint i,constant float&k){T a=T(S(i&7)*S(0.1)),b=T(S(i&3)*S(0.2)),c=T(S(i&5)*S(0.3)),d=T(S(0.4));T m=T(S(k));\n"
" for(int n=0;n<128;n++){a=fma(a,m,b);b=fma(b,m,c);c=fma(c,m,d);d=fma(d,m,a);a=fma(a,m,c);b=fma(b,m,d);c=fma(c,m,a);d=fma(d,m,b);} return a+b+c+d;}\n"
"kernel void mad32(device float4*o[[buffer(0)]],constant float&k[[buffer(1)]],uint i[[thread_position_in_grid]]){o[i&65535]=mad4<float4,float>(i,k);}\n"
"kernel void mad16(device float4*o[[buffer(0)]],constant float&k[[buffer(1)]],uint i[[thread_position_in_grid]]){o[i&65535]=float4(mad4<half4,half>(i,k));}\n"
"kernel void imul(device uint4*o[[buffer(0)]],constant float&k[[buffer(1)]],uint i[[thread_position_in_grid]]){uint4 a=i,b=i+1;uint m=uint(k*7)|1;for(int n=0;n<256;n++){a=a*m+b;b=b*m+a;}o[i&65535]=a+b;}\n"
"kernel void copy(device const float4*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){o[i]=s[i];}\n"
"kernel void fill(device const float4*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){o[i]=float4(i);}\n"
"kernel void sum(device const float4*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){float4 a=0;for(uint n=0;n<64;n++)a+=s[i*64+n];o[i&1023]=a;}\n"
"kernel void sum1(device const float*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){float a=0;for(uint n=0;n<256;n++)a+=s[i*256+n];o[i&1023]=a;}\n"
"kernel void bytes(device const uchar*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){uint a=0;for(uint n=0;n<256;n++)a+=s[i*256+n];o[i&1023]=a;}\n"
"kernel void hot(device const float4*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){float4 a=0;for(uint n=0;n<256;n++)a+=s[(i*7+n*5)&4095];o[i&1023]=a;}\n"
"kernel void group(device float4*o[[buffer(1)]],threadgroup float4*g[[threadgroup(0)]],uint i[[thread_index_in_threadgroup]]){g[i]=i;threadgroup_barrier(mem_flags::mem_threadgroup);float4 a=0;for(uint n=0;n<256;n++)a+=g[(i+n)&63];o[i]=a;}\n"
"kernel void texr(texture2d<float,access::read>t[[texture(0)]],device float4*o[[buffer(1)]],uint2 i[[thread_position_in_grid]]){float4 a=0;for(uint n=0;n<32;n++)a+=t.read((i+uint2(n&7,n>>3))&2047);o[(i.x+i.y)&1023]=a;}\n"
"kernel void texs(texture2d<float>t[[texture(0)]],device float4*o[[buffer(1)]],uint2 i[[thread_position_in_grid]]){constexpr sampler s(filter::linear);float4 a=0;for(uint n=0;n<32;n++)a+=t.sample(s,(float2(i)+float2(n&7,n>>3)*1.3)/2048);o[(i.x+i.y)&1023]=a;}\n"
"kernel void texw(texture2d<float,access::write>t[[texture(0)]],device float4*o[[buffer(1)]],uint2 i[[thread_position_in_grid]]){t.write(float4(i.x),i);}\n"
"kernel void atom(device atomic_uint*o[[buffer(1)]],uint i[[thread_position_in_grid]]){for(uint n=0;n<32;n++)atomic_fetch_add_explicit(o+((i*13+n)&4095),1,memory_order_relaxed);}\n"
"kernel void mad16m(device float4*o[[buffer(0)]],constant float&k[[buffer(1)]],uint i[[thread_position_in_grid]]){half4 a=half4(half(i&7)*0.1h),b=half4(half(i&3)*0.2h),c=half4(half(i&5)*0.3h),d=0.4h;half m=half(k);for(int n=0;n<128;n++){a=a*m+b;b=b*m+c;c=c*m+d;d=d*m+a;a=a*m+c;b=b*m+d;c=c*m+a;d=d*m+b;}o[i&65535]=float4(a+b+c+d);}\n"
"kernel void mad16f(device float4*o[[buffer(0)]],constant float&k[[buffer(1)]],uint i[[thread_position_in_grid]]){half4 a=half4(half(i&7)*0.1h),b=half4(half(i&3)*0.2h),c=half4(half(i&5)*0.3h),d=0.4h;half4 m=half4(half(k));\n#define F(x,y,z) half4(float4(x)*float4(y)+float4(z))\nfor(int n=0;n<128;n++){a=F(a,m,b);b=F(b,m,c);c=F(c,m,d);d=F(d,m,a);a=F(a,m,c);b=F(b,m,d);c=F(c,m,a);d=F(d,m,b);}o[i&65535]=float4(a+b+c+d);}\n"
"kernel void sumc(constant float4*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){float4 a=0;for(uint n=0;n<64;n++)a+=s[i*64+n];o[i&1023]=a;}\n"
"kernel void sum1c(constant float*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){float a=0;for(uint n=0;n<256;n++)a+=s[i*256+n];o[i&1023]=a;}\n"
"kernel void bytesc(constant uchar*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){uint a=0;for(uint n=0;n<256;n++)a+=s[i*256+n];o[i&1023]=a;}\n"
"kernel void hotc(constant float4*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){float4 a=0;for(uint n=0;n<256;n++)a+=s[(i*7+n*5)&4095];o[i&1023]=a;}\n"
"kernel void copyc(constant float4*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){o[i]=s[i];}\n"
"kernel void near(device const float4*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){float4 a=0;for(uint n=0;n<64;n++)a+=s[i+n*2048];o[i&1023]=a;}\n"
"kernel void nearc(constant float4*s[[buffer(0)]],device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){float4 a=0;for(uint n=0;n<64;n++)a+=s[i+n*2048];o[i&1023]=a;}\n"
"kernel void none(device float4*o[[buffer(1)]],uint i[[thread_position_in_grid]]){if(i==99)o[0]=1;}\n";
static double now(void){static mach_timebase_info_data_t t;if(!t.denom)mach_timebase_info(&t);return (double)mach_absolute_time()*t.numer/t.denom/1e9;}
int main(int argc,char**argv){@autoreleasepool{ setvbuf(stdout,NULL,_IONBF,0);
 id<MTLDevice> d=MTLCreateSystemDefaultDevice(); if(!d){puts("no Metal device");return 1;} printf("%s\n",d.name.UTF8String); NSError *e=nil;
 id<MTLLibrary> l=[d newLibraryWithSource:src options:nil error:&e]; if(!l){printf("shaders: %s\n",e.description.UTF8String);return 1;}
 id<MTLCommandQueue> q=[d newCommandQueue]; const size_t B=128<<20;
 id<MTLBuffer> a=[d newBufferWithLength:B options:MTLResourceStorageModeShared],b=[d newBufferWithLength:B options:MTLResourceStorageModeShared],pa=[d newBufferWithLength:B options:MTLResourceStorageModePrivate],pb=[d newBufferWithLength:B options:MTLResourceStorageModePrivate];
 memset(a.contents,1,B); memset(b.contents,1,B);
 MTLTextureDescriptor *td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:2048 height:2048 mipmapped:NO]; td.usage=MTLTextureUsageShaderRead|MTLTextureUsageShaderWrite; td.storageMode=MTLStorageModePrivate; id<MTLTexture> tx=[d newTextureWithDescriptor:td];
 // name, function, threads, per thread amount, unit, buffers private, grid 2D, group width
 struct{const char*n,*f;double threads,each;const char*u;int priv,two,tg;}J[]={
  {"mad32","mad32",1<<18,128*8*4*2,"GFLOPS",0,0,64},{"mad16","mad16",1<<18,128*8*4*2,"GFLOPS",0,0,64},{"mad16m","mad16m",1<<18,128*8*4*2,"GFLOPS",0,0,64},{"mad16f","mad16f",1<<18,128*8*4*2,"GFLOPS",0,0,64},{"imul","imul",1<<17,256*2*4,"G mul+add/s",0,0,64},
  {"copy","copy",B/16,32,"GB/s",0,0,64},{"copy-private","copy",B/16,32,"GB/s",1,0,64},{"fill","fill",B/16,16,"GB/s",0,0,64},
  {"read16","sum",B/1024,1024,"GB/s",0,0,64},{"read4","sum1",B/1024,1024,"GB/s",0,0,64},{"read1","bytes",B/1024,256,"GB/s",0,0,64},{"hot64k","hot",1<<17,4096,"GB/s",0,0,64},{"near","near",1<<20,1024,"GB/s",0,0,64},{"copy-c","copyc",B/16,32,"GB/s",0,0,64},{"read16c","sumc",B/1024,1024,"GB/s",0,0,64},{"read4c","sum1c",B/1024,1024,"GB/s",0,0,64},{"read1c","bytesc",B/1024,256,"GB/s",0,0,64},{"hot64kc","hotc",1<<17,4096,"GB/s",0,0,64},{"nearc","nearc",1<<20,1024,"GB/s",0,0,64},{"group","group",1<<18,4096,"GB/s",0,0,64},
  {"texread","texr",2048*2048,32,"Gtexel/s",0,1,8},{"texlinear","texs",2048*2048,32,"Gtexel/s",0,1,8},{"texwrite","texw",2048*2048,1,"Gtexel/s",0,1,8},{"atomic","atom",1<<18,32,"G/s",0,0,64}};
 for(int j=0;j<(int)(sizeof J/sizeof*J);j++){ bool want=argc<2;for(int i=1;i<argc;i++)want|=!strcmp(argv[i],J[j].n); if(!want)continue;
  if(getenv("NAMES"))printf("> %s\n",J[j].n);
  id<MTLComputePipelineState> p=[d newComputePipelineStateWithFunction:[l newFunctionWithName:@(J[j].f)] error:&e]; if(!p){printf("%-13s %s\n",J[j].n,e.description.UTF8String);continue;}
  double bg=1e9,bw=1e9;int n=0,bad=0; for(double t0=now();now()-t0<0.8||n<4;){@autoreleasepool{
   id<MTLCommandBuffer> c=[q commandBuffer]; id<MTLComputeCommandEncoder> x=[c computeCommandEncoder]; [x setComputePipelineState:p]; float k=0.37f;
   if(!strcmp(J[j].u,"GFLOPS")||!strcmp(J[j].n,"imul")){[x setBuffer:b offset:0 atIndex:0];[x setBytes:&k length:4 atIndex:1];}else{[x setBuffer:J[j].priv?pa:a offset:0 atIndex:0];[x setBuffer:J[j].priv?pb:b offset:0 atIndex:1];}
   [x setTexture:tx atIndex:0]; if(!strcmp(J[j].n,"group"))[x setThreadgroupMemoryLength:1024 atIndex:0];
   int reps=4; for(int r=0;r<reps;r++){ if(J[j].two)[x dispatchThreadgroups:MTLSizeMake(256,256,1) threadsPerThreadgroup:MTLSizeMake(8,8,1)]; else [x dispatchThreadgroups:MTLSizeMake(J[j].threads/64,1,1) threadsPerThreadgroup:MTLSizeMake(64,1,1)]; }
   [x endEncoding]; double t=now(); [c commit]; [c waitUntilCompleted]; t=now()-t; if(c.status!=MTLCommandBufferStatusCompleted)bad++; double g=c.GPUEndTime-c.GPUStartTime; if(n++){if(t/reps<bw)bw=t/reps;if(g>0&&g/reps<bg)bg=g/reps;} }}
  printf("%-13s %8.1f %s (g %.2f ms, w %.2f ms; width %lu, max group %lu)%s\n",J[j].n,J[j].threads*J[j].each/(bg<1e8?bg:bw)/1e9,J[j].u,bg*1e3,bw*1e3,(unsigned long)p.threadExecutionWidth,(unsigned long)p.maxTotalThreadsPerThreadgroup,bad?" FAILED":""); fflush(stdout);}
 id<MTLComputePipelineState> p=[d newComputePipelineStateWithFunction:[l newFunctionWithName:@"none"] error:&e];
 for(int mode=0;mode<3&&argc<2;mode++){ int N=mode==0?1:1000; double best=1e9,bg=1e9,enc=1e9; for(int n=0;n<(mode?12:300);n++){@autoreleasepool{ id<MTLCommandBuffer> c=[q commandBuffer]; double t1=now(); id<MTLComputeCommandEncoder> x=nil;
   for(int i=0;i<N;i++){ if(!x||mode==2){[x endEncoding];x=[c computeCommandEncoder];[x setComputePipelineState:p];[x setBuffer:b offset:0 atIndex:1];} [x dispatchThreadgroups:MTLSizeMake(1,1,1) threadsPerThreadgroup:MTLSizeMake(64,1,1)]; }
   [x endEncoding]; double t=now(); if(t-t1<enc)enc=t-t1; [c commit]; [c waitUntilCompleted]; t=now()-t; if(t<best)best=t; double g=c.GPUEndTime-c.GPUStartTime; if(g>0&&g<bg)bg=g; }}
  printf("%s: %.1f us encode, %.1f us commit to done, %.1f us on the GPU\n",mode==0?"one empty job":mode==1?"1000 small dispatches, one encoder":"1000 small dispatches, an encoder each",enc*1e6,best*1e6,bg*1e6); fflush(stdout);}
}return 0;}

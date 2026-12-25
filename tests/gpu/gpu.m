// gpu.m - times of three full-size (2560x1600) GPU jobs: plain layers, blended textured layers, a 49-tap blur.
#import <Metal/Metal.h>
#import <mach/mach_time.h>
static NSString *src = @"#include <metal_stdlib>\nusing namespace metal; struct V{float4 p[[position]];float2 t;};"
"vertex V v(uint i[[vertex_id]]){float2 q=float2((i<<1)&2,i&2);V o;o.p=float4(q*2-1,0,1);o.t=q;return o;}"
"fragment float4 plain(V i[[stage_in]]){return float4(i.t,0.3,1);}"
"fragment float4 tex(V i[[stage_in]],texture2d<float> a[[texture(0)]]){constexpr sampler s(filter::linear);return a.sample(s,i.t)*0.5;}"
"fragment float4 blur(V i[[stage_in]],texture2d<float> a[[texture(0)]]){constexpr sampler s(filter::linear);float4 c=0;"
"for(int y=-3;y<=3;y++)for(int x=-3;x<=3;x++)c+=a.sample(s,i.t+float2(x,y)*0.0012);return c/49;}";
static double now(void){static mach_timebase_info_data_t t;if(!t.denom)mach_timebase_info(&t);return (double)mach_absolute_time()*t.numer/t.denom/1e6;}
int main(void){@autoreleasepool{
 id<MTLDevice> d=MTLCreateSystemDefaultDevice(); if(!d){puts("no Metal device");return 1;}
 printf("%s\n",d.name.UTF8String); NSError *e=nil;
 id<MTLLibrary> l=[d newLibraryWithSource:src options:nil error:&e]; if(!l){printf("shaders: %s\n",e.description.UTF8String);return 1;}
 MTLTextureDescriptor *td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:2560 height:1600 mipmapped:NO];
 td.usage=MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead; td.storageMode=MTLStorageModePrivate;
 id<MTLTexture> a=[d newTextureWithDescriptor:td],b=[d newTextureWithDescriptor:td]; id<MTLCommandQueue> q=[d newCommandQueue];
 struct{const char*n,*f;int layers;bool blend;}jobs[]={{"plain, 10 layers","plain",10,false},{"textured and blended, 10 layers","tex",10,true},{"blur of 49 samples","blur",1,false}};
 for(int j=0;j<3;j++){
  MTLRenderPipelineDescriptor *pd=[MTLRenderPipelineDescriptor new]; pd.vertexFunction=[l newFunctionWithName:@"v"]; pd.fragmentFunction=[l newFunctionWithName:@(jobs[j].f)];
  pd.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm; if(jobs[j].blend){pd.colorAttachments[0].blendingEnabled=YES;pd.colorAttachments[0].destinationRGBBlendFactor=MTLBlendFactorOneMinusSourceAlpha;pd.colorAttachments[0].destinationAlphaBlendFactor=MTLBlendFactorOneMinusSourceAlpha;}
  id<MTLRenderPipelineState> p=[d newRenderPipelineStateWithDescriptor:pd error:&e]; if(!p){printf("%s: %s\n",jobs[j].n,e.description.UTF8String);continue;}
  double best=1e9,sum=0;int n=0,bad=0; for(double t0=now();now()-t0<4000||n<8;){ @autoreleasepool{
   id<MTLCommandBuffer> c=[q commandBuffer]; MTLRenderPassDescriptor *r=[MTLRenderPassDescriptor new]; r.colorAttachments[0].texture=b; r.colorAttachments[0].loadAction=MTLLoadActionClear; r.colorAttachments[0].storeAction=MTLStoreActionStore;
   id<MTLRenderCommandEncoder> x=[c renderCommandEncoderWithDescriptor:r]; [x setRenderPipelineState:p]; [x setFragmentTexture:a atIndex:0];
   for(int k=0;k<jobs[j].layers;k++)[x drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
   [x endEncoding]; double t=now(); [c commit]; [c waitUntilCompleted]; t=now()-t; if(c.status!=MTLCommandBufferStatusCompleted)bad++; if(n++>2){sum+=t;if(t<best)best=t;}
   if(n>4000)break;}}
  printf("%s: %.2f ms mean, %.2f ms best, %d jobs, %d failed\n",jobs[j].n,sum/(n-3),best,n,bad);}
}return 0;}

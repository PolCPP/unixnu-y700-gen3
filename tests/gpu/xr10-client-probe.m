// SPDX-License-Identifier: BSD-2-Clause-Patent
// Synthetic drawable/PSO and actual rendered pixel readback.
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#import <QuartzCore/CAMetalLayer.h>
#include <stdio.h>
#include <string.h>
static int draw(id<MTLDevice> dev,id<MTLCommandQueue> queue,id<MTLLibrary> lib,
                NSUInteger requested,NSUInteger physical,const uint8_t expected[4]) {
 MTLRenderPipelineDescriptor *desc=[MTLRenderPipelineDescriptor new];
 desc.vertexFunction=[lib newFunctionWithName:@"vr"];desc.fragmentFunction=[lib newFunctionWithName:@"fr"];
 desc.colorAttachments[0].pixelFormat=(MTLPixelFormat)requested;
 NSError *err=nil;id<MTLRenderPipelineState> p=[dev newRenderPipelineStateWithDescriptor:desc error:&err];
 if(!p){NSLog(@"pipeline %lu: %@",(unsigned long)requested,err);return 1;}
 MTLTextureDescriptor *td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:(MTLPixelFormat)physical width:8 height:8 mipmapped:NO];
 td.storageMode=MTLStorageModeShared;td.usage=MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead;
 id<MTLTexture> tex=[dev newTextureWithDescriptor:td];if(!tex)return 1;
 MTLRenderPassDescriptor *pass=[MTLRenderPassDescriptor renderPassDescriptor];
 pass.colorAttachments[0].texture=tex;pass.colorAttachments[0].loadAction=MTLLoadActionClear;pass.colorAttachments[0].storeAction=MTLStoreActionStore;
 pass.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,0);
 id<MTLCommandBuffer> cb=[queue commandBuffer];id<MTLRenderCommandEncoder> enc=[cb renderCommandEncoderWithDescriptor:pass];
 if(!enc)return 1;[enc setRenderPipelineState:p];[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];[enc endEncoding];[cb commit];[cb waitUntilCompleted];
 if(cb.status!=MTLCommandBufferStatusCompleted){NSLog(@"GPU %@",cb.error);return 1;}
 uint8_t color[4]={0};[tex getBytes:color bytesPerRow:4 fromRegion:MTLRegionMake2D(3,3,1,1) mipmapLevel:0];
 printf("format %lu -> %lu bytes %02x %02x %02x %02x\n",(unsigned long)requested,(unsigned long)physical,color[0],color[1],color[2],color[3]);return memcmp(color,expected,4)!=0;
}
int main(void) {@autoreleasepool {
 id<MTLDevice> dev=MTLCreateSystemDefaultDevice();if(!dev)return 1;[NSApplication sharedApplication];
 NSString *src=@"#include <metal_stdlib>\nusing namespace metal;\n"
 @"vertex float4 vr(uint i [[vertex_id]]) {const float2 p[3]={float2(-1,-1),float2(3,-1),float2(-1,3)}; return float4(p[i],0,1);}\n"
 @"fragment float4 fr(){return float4(0.25,0.5,0.75,1);}\n";
 NSError *err=nil;id<MTLLibrary> lib=[dev newLibraryWithSource:src options:nil error:&err];id<MTLCommandQueue> queue=[dev newCommandQueue];
 if(!lib||!queue){NSLog(@"shader %@",err);return 1;}
 CAMetalLayer *layer=[CAMetalLayer layer];layer.device=dev;
 MTKView *view=[[MTKView alloc]initWithFrame:NSMakeRect(0,0,32,32) device:dev];
 const uint8_t linear[4]={0xbf,0x80,0x40,0xff},srgb[4]={0xe1,0xbc,0x89,0xff};
 for(NSUInteger fmt=552;fmt<=555;fmt++){
   NSUInteger physical=(fmt==553||fmt==555)?81:80;
   @try{layer.pixelFormat=(MTLPixelFormat)fmt;view.colorPixelFormat=(MTLPixelFormat)fmt;}
   @catch(NSException *e){NSLog(@"format %lu rejected %@",(unsigned long)fmt,e.name);return 1;}
   if(layer.pixelFormat!=physical||view.colorPixelFormat!=physical)return 1;
   if(draw(dev,queue,lib,fmt,physical,physical==81?srgb:linear))return 1;
   MTLTextureDescriptor *xr=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:(MTLPixelFormat)fmt width:8 height:8 mipmapped:NO];
   @try {if([dev newTextureWithDescriptor:xr]){fprintf(stderr,"unexpected XR texture\n");return 1;}} @catch(NSException *e){(void)e;}
 }
 if(draw(dev,queue,lib,80,80,linear)||draw(dev,queue,lib,81,81,srgb))return 1;
 puts("PASS: XR drawable-property / physical PSO pixel readback");} return 0;
}

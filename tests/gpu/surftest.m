// surftest: an app draws into an IOSurface, the GPU copies it, again and again. Counts the 64-byte blocks where the GPU
// saw the picture that was there before (stale) or something else (other).
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#import <Metal/Metal.h>
int main(int argc, char **argv) {
  @autoreleasepool {
    int rounds = argc > 1 ? atoi(argv[1]) : 100, wrongTotal = 0;
    id<MTLDevice> d = MTLCreateSystemDefaultDevice(); id<MTLCommandQueue> q = [d newCommandQueue];
    if (!q) { puts("no Metal"); return 2; }
    struct { const char *name; MTLTextureUsage use; } kinds[] = { { "read only ", MTLTextureUsageShaderRead },
      { "read+write", MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget | MTLTextureUsageShaderWrite } };
    int sizes[] = { 64, 256, 1024 };
    for (int k = 0; k < 2; k++) for (int z = 0; z < 3; z++) {
      int n = sizes[z], row = n * 4, stale = 0, other = 0, bad = 0, first = -1; double t = CFAbsoluteTimeGetCurrent();
      IOSurfaceRef s = IOSurfaceCreate((__bridge CFDictionaryRef)@{ (id)kIOSurfaceWidth: @(n), (id)kIOSurfaceHeight: @(n),
        (id)kIOSurfaceBytesPerElement: @4, (id)kIOSurfaceBytesPerRow: @(row), (id)kIOSurfacePixelFormat: @((uint32_t)'BGRA') });
      MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:n height:n mipmapped:NO];
      td.usage = kinds[k].use; td.storageMode = MTLStorageModeShared;
      id<MTLTexture> x = [d newTextureWithDescriptor:td iosurface:s plane:0];
      id<MTLBuffer> b = [d newBufferWithLength:row * n options:MTLResourceStorageModeShared];
      if (!x || !b) { printf("%s %4d: no texture\n", kinds[k].name, n); continue; }
      uint32_t old = 0;
      for (int r = 1; r <= rounds; r++) {
        uint32_t color = 0xff000000u | (uint32_t)r * 0x010305u;
        IOSurfaceLock(s, 0, NULL); uint32_t *p = IOSurfaceGetBaseAddress(s); size_t step = IOSurfaceGetBytesPerRow(s) / 4;
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) p[i * step + j] = color;
        IOSurfaceUnlock(s, 0, NULL);
        @autoreleasepool {
          id<MTLCommandBuffer> c = [q commandBuffer]; id<MTLBlitCommandEncoder> e = [c blitCommandEncoder];
          [e copyFromTexture:x sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(n, n, 1)
                    toBuffer:b destinationOffset:0 destinationBytesPerRow:row destinationBytesPerImage:row * n];
          [e endEncoding]; [c commit]; [c waitUntilCompleted];
          if (c.status != MTLCommandBufferStatusCompleted) { printf("%s %4d: command failed\n", kinds[k].name, n); bad++; break; }
        }
        const uint32_t *g = b.contents; int here = 0;
        for (int i = 0; i < n * n; i += 16) if (g[i] != color) { g[i] == old ? stale++ : other++; here++; }
        if (here) { bad++; if (first < 0) first = r; }
        old = color;
      }
      printf("%s %4d: %3d of %d rounds wrong, stale blocks %d, other %d, first round %d, %.0f us a round\n", kinds[k].name, n, bad, rounds,
             stale, other, first, (CFAbsoluteTimeGetCurrent() - t) * 1e6 / rounds); fflush(stdout);
      wrongTotal += bad; CFRelease(s);
    }
    printf("%s\n", wrongTotal ? "WRONG PICTURES" : "ALL RIGHT"); return wrongTotal != 0;
  }
}

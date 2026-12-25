// surfback: the GPU draws into an IOSurface and the CPU reads it, again and again. Counts the 64-byte blocks where the CPU saw something else.
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#import <Metal/Metal.h>
int main(int argc, char **argv) {
  @autoreleasepool {
    int rounds = argc > 1 ? atoi(argv[1]) : 60, total = 0; id<MTLDevice> d = MTLCreateSystemDefaultDevice(); id<MTLCommandQueue> q = [d newCommandQueue];
    if (!q) return 2;
    const char *how[] = { "copy, lock      ", "clear, lock     ", "clear, getBytes ", "draw+redraw, lock" }; int sizes[] = { 64, 256, 1024 };
    for (int k = 0; k < 4; k++) for (int z = 0; z < 3; z++) {
      int n = sizes[z], row = n * 4, stale = 0, other = 0, bad = 0, first = -1;
      IOSurfaceRef s = IOSurfaceCreate((__bridge CFDictionaryRef)@{ (id)kIOSurfaceWidth: @(n), (id)kIOSurfaceHeight: @(n),
        (id)kIOSurfaceBytesPerElement: @4, (id)kIOSurfaceBytesPerRow: @(row), (id)kIOSurfacePixelFormat: @((uint32_t)'BGRA') });
      MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:n height:n mipmapped:NO];
      td.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget; td.storageMode = MTLStorageModeShared;
      id<MTLTexture> x = [d newTextureWithDescriptor:td iosurface:s plane:0]; id<MTLBuffer> b = [d newBufferWithLength:row * n options:MTLResourceStorageModeShared];
      uint32_t *g = malloc(row * n), old = 0;
      for (int r = 1; r <= rounds; r++) @autoreleasepool {
        int c = r % 250; uint32_t color = 0xff000000u | c << 16 | (255 - c) << 8 | (c ^ 85);
        if (k == 3) { IOSurfaceLock(s, 0, NULL); uint32_t *p = IOSurfaceGetBaseAddress(s); for (int i = 0; i < n * n; i++) p[i] = 0xff112233; IOSurfaceUnlock(s, 0, NULL); old = 0xff112233; }
        id<MTLCommandBuffer> cb = [q commandBuffer];
        if (k == 0) {
          uint32_t *p = b.contents; for (int i = 0; i < n * n; i++) p[i] = color;
          id<MTLBlitCommandEncoder> e = [cb blitCommandEncoder];
          [e copyFromBuffer:b sourceOffset:0 sourceBytesPerRow:row sourceBytesPerImage:row * n sourceSize:MTLSizeMake(n, n, 1) toTexture:x destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
          [e endEncoding];
        } else {
          MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor renderPassDescriptor]; p.colorAttachments[0].texture = x;
          p.colorAttachments[0].loadAction = MTLLoadActionClear; p.colorAttachments[0].storeAction = MTLStoreActionStore;
          p.colorAttachments[0].clearColor = MTLClearColorMake(c / 255.0, (255 - c) / 255.0, (c ^ 85) / 255.0, 1);
          [[cb renderCommandEncoderWithDescriptor:p] endEncoding];
        }
        [cb commit]; [cb waitUntilCompleted];
        if (k == 2) [x getBytes:g bytesPerRow:row fromRegion:MTLRegionMake2D(0, 0, n, n) mipmapLevel:0];
        else { IOSurfaceLock(s, kIOSurfaceLockReadOnly, NULL); memcpy(g, IOSurfaceGetBaseAddress(s), row * n); IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, NULL); }
        int here = 0; for (int i = 0; i < n * n; i += 16) if (g[i] != color) { g[i] == old ? stale++ : other++; here++; }
        if (here) { bad++; if (first < 0) first = r; } old = color;
      }
      printf("%s %4d: %3d of %d rounds wrong, stale %d other %d, first %d\n", how[k], n, bad, rounds, stale, other, first); total += bad; free(g); CFRelease(s);
    }
    puts(total ? "WRONG PICTURES" : "ALL RIGHT"); return total != 0;
  }
}

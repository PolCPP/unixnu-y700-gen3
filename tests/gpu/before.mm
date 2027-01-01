// SPDX-License-Identifier: MIT
// before.mm - what a thread reads and then overwrites itself must be what was there before (0075). Everything is calculated.
//   ./before [-v] [WORD]     exit code 0 if all is right
#import <Metal/Metal.h>
#include <cstring>
#include <functional>
#include <string>
typedef uint32_t U;
static const char *kSource =
#include "before_source.inc"
;
int main(int argc, char **argv) { @autoreleasepool { setvbuf(stdout, nullptr, _IOLBF, 0); bool talk = false; const char *only = nullptr; for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-v")) talk = true; else only = argv[i];
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice(); if (!dev) return 3; NSError *e = nil; id<MTLLibrary> lib = [dev newLibraryWithSource:@(kSource) options:nil error:&e]; if (!lib) { printf("BUILD %s\n", e.localizedDescription.UTF8String); return 3; } id<MTLCommandQueue> q = [dev newCommandQueue]; printf("%s\n", dev.name.UTF8String); int bad = 0, all = 0;
    const U N = 1 << 20; auto A = [](U i) { return i * 2654435761u ^ i >> 7; }; auto B = [](U i) { return i * 40503u + 77; }; typedef std::function<bool(U i, const U *a, const U *b)> Right;
    // n threads; words of a and b for each, words looked at for each thread
    struct Case { const char *f; U words, looks; Right right; }; const Case cases[] = {
        {"swap2", 1, 1, [=](U i, const U *a, const U *b) { return a[i] == B(i) && b[i] == A(i); }}, {"mirror", 2, 2, [=](U i, const U *a, const U *) { return a[i] == A(2 * N - 1 - i); }},
        {"clearafter", 1, 1, [=](U i, const U *a, const U *b) { return a[i] == 0 && b[i] == A(i) * 3 + 1; }}, {"clearafter4", 4, 4, [=](U i, const U *a, const U *b) { return a[i] == 0 && b[i] == A(i) * 3 + 1; }},
        {"clearsome", 1, 1, [=](U i, const U *a, const U *b) { return a[i] == (i % 3 ? i : A(i)) && b[i] == A(i) * 3 + 1; }}, {"countdown", 1, 1, [=](U i, const U *a, const U *b) { return a[i] == A(i) + 5 && b[i] == A(i) * 3 + 1; }},
        {"member", 8, 8, [=](U i, const U *a, const U *) { return i & 4 ? ((const float *)a)[i] == (float)(A(i) >> 8) * 2 : ((const float *)a)[i] == (float)((i / 8 & 3) * 4 + (i & 3)); }},
        {"inplace", 1, 1, [=](U i, const U *a, const U *) { return a[i] == A(i) * 3 + 1; }}, {"sortpair", 2, 2, [=](U i, const U *a, const U *) { const U x = A(i & ~1u), y = A(i | 1); return a[i] == (i & 1 ? std::max(x, y) : std::min(x, y)); }},
        {"sum", 16, 1, [=](U i, const U *a, const U *) { U s = 0; for (U k = 0; k < 16; k++) s += A(i * 16 + k); return a[i * 16] == s; }},
        {"swap2byte", 1, 1, [=](U i, const U *a, const U *b) { return i >= N / 4 || (a[i] == B(i) && b[i] == A(i)); }}, {"swap2half", 2, 2, [=](U i, const U *a, const U *b) { return a[i] == (B(i) & 0x3fff3fff) && b[i] == (A(i) & 0x3fff3fff); }},
        {"textures", 4, 4, [=](U i, const U *a, const U *b) { return a[i] == A(i) * 3 + 1 && b[i] == 0; }}};
    for (const Case &c : cases) { if (only && !strstr(c.f, only)) continue; all++; const std::string f = c.f; const bool tex = f == "textures", member = f == "member", half = f == "swap2half"; id<MTLComputePipelineState> p = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@(c.f)] error:&e]; if (!p) { printf("%-12s WRONG no pipeline: %s\n", c.f, e.localizedDescription.UTF8String); bad++; continue; }
        const U threads = f == "mirror" ? N : f == "sum" || member ? N / 4 : N, words = f == "sum" || member ? N / 4 * c.words : N * c.words; U wrong = 0, told = 0; const int rounds = 3;
        for (int r = 0; r < rounds; r++) { id<MTLBuffer> a = [dev newBufferWithLength:words * 4 options:0], b = [dev newBufferWithLength:words * 4 options:0]; U *pa = (U *)a.contents, *pb = (U *)b.contents; for (U i = 0; i < words; i++) { pa[i] = A(i); pb[i] = B(i); if (half) { pa[i] &= 0x3fff3fff; pb[i] &= 0x3fff3fff; } if (member) ((float *)pa)[i] = (float)(A(i) >> 8); } if (member) for (U i = 0; i < 16; i++) ((float *)pb)[i] = (float)i;
            id<MTLTexture> t = nil; id<MTLCommandBuffer> cb = [q commandBuffer]; if (tex) { MTLTextureDescriptor *k = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Uint width:1024 height:1024 mipmapped:NO]; k.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite; k.storageMode = MTLStorageModePrivate; t = [dev newTextureWithDescriptor:k]; id<MTLBlitCommandEncoder> l = [cb blitCommandEncoder]; [l copyFromBuffer:a sourceOffset:0 sourceBytesPerRow:16384 sourceBytesPerImage:0 sourceSize:MTLSizeMake(1024, 1024, 1) toTexture:t destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)]; [l endEncoding]; }
            id<MTLComputeCommandEncoder> d = [cb computeCommandEncoder]; [d setComputePipelineState:p]; [d setBuffer:a offset:0 atIndex:0]; if (!tex) [d setBuffer:b offset:0 atIndex:1]; if (t) [d setTexture:t atIndex:0]; if (tex) [d dispatchThreads:MTLSizeMake(1024, 1024, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)]; else [d dispatchThreads:MTLSizeMake(threads, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [d endEncoding];
            if (tex) { id<MTLBlitCommandEncoder> l = [cb blitCommandEncoder]; [l copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(1024, 1024, 1) toBuffer:b destinationOffset:0 destinationBytesPerRow:16384 destinationBytesPerImage:0]; [l endEncoding]; }
            [cb commit]; [cb waitUntilCompleted]; if (cb.error) { printf("%-12s WRONG run: %s\n", c.f, cb.error.localizedDescription.UTF8String); wrong++; break; }
            const U looks = threads * c.looks; for (U i = 0; i < looks; i++) if (!c.right(i, pa, pb)) { wrong++; if (talk && told++ < 4) printf("    %u: %08x %08x\n", i, pa[i], pb[i]); } }
        bad += wrong != 0; printf("%-12s %s %u of %u\n", c.f, wrong ? "WRONG" : " ok  ", wrong, threads * c.looks * rounds); }
    printf("RESULT %s: %d of %d wrong\n", bad ? "WRONG" : "ok", bad, all); return bad ? 1 : 0; } }

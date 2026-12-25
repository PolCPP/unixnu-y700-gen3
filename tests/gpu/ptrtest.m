// ptrtest.m - pointers that shaders make out of numbers, and pointers that change in loops, in every way data can be bound.
#import <Metal/Metal.h>
int main(void) { @autoreleasepool { id<MTLDevice> d = MTLCreateSystemDefaultDevice(); id<MTLCommandQueue> q = [d newCommandQueue]; int bad = 0, n = 0; NSError *e;
  struct { const char *n, *s; } T[] = {
   {"added to a number", "constant float*p=(constant float*)((ulong)R+z.x);O[i]=p[i%24];"},
   {"added to a pointer", "constant float*p=(constant float*)((constant char*)R+z.x);O[i]=p[i%24];"},
   {"number, moved in a loop", "constant float*p=(constant float*)((ulong)R+z.x);float s=0;for(uint k=0;k<=i%6;k++){s=p[i%4];p+=z.y;}O[i]=s;"},
   {"pointer, moved in a loop", "constant float*p=(constant float*)((constant char*)R+z.x);float s=0;for(uint k=0;k<=i%6;k++){s=p[i%4];p+=z.y;}O[i]=s;"},
   {"number, moved now and then", "constant float*p=(constant float*)((ulong)R+z.x);float s=0;ushort k=0;for(;k<ushort(6);k++){if((i>>k)&1)continue;s+=p[i%4];p+=z.y;if(s>1e6f)break;}O[i]=s;"},
   {"device buffer, number", "device const float*p=(device const float*)((ulong)D+z.x);O[i]=p[i%24];"},
   {"device buffer, number, loop", "device const float*p=(device const float*)((ulong)D+z.x);float s=0;for(uint k=0;k<=i%6;k++){s=p[i%4];p+=z.y;}O[i]=s;"},
   {"one of two buffers", "constant float*p=(i&1)?(constant float*)((constant char*)R+z.x):(constant float*)((constant char*)Q+z.x);O[i]=p[i%24];"},
   {"one of two, by number", "ulong a=(i&1)?(ulong)R:(ulong)Q;O[i]=((constant float*)(a+z.x))[i%24];"},
   {"rows, then table", "constant float*p=(constant float*)((ulong)R+z.x);float s=0;for(ushort k=0;k<ushort(z.w);k++){for(ushort c=R[k].a;c<R[k].b;c++)s+=p[c]*(k+1);p+=z.y;}O[i]=s+i;"},
  };
  struct { ushort a, b; } rows[8] = {{0, 4}, {1, 3}, {2, 4}, {0, 1}, {3, 4}, {1, 2}, {0, 4}, {0, 0}}; char data[8 * 4 + 24 * 4], data2[sizeof data]; memcpy(data, rows, 32); memcpy(data2, rows, 32); for (int i = 0; i < 24; i++) { float v = 100 + i, w = 200 + i; memcpy(data + 32 + i * 4, &v, 4); memcpy(data2 + 32 + i * 4, &w, 4); }
  unsigned z[4] = {32, 4, 0, 6};
  for (int m = 0; m < 3; m++) for (int k = 0; k < sizeof T / sizeof *T; k++) { n++; id<MTLLibrary> l = [d newLibraryWithSource:[NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;struct Row{ushort a,b;};kernel void k(constant Row*R[[buffer(0)]],constant Row*Q[[buffer(1)]],device const Row*D[[buffer(2)]],constant uint4&z[[buffer(3)]],device float*O[[buffer(4)]],uint i[[thread_position_in_grid]]){%s}", T[k].s] options:nil error:&e]; id<MTLComputePipelineState> p = l ? [d newComputePipelineStateWithFunction:[l newFunctionWithName:@"k"] error:&e] : nil; if (!p) { bad++; printf("%s: %s\n", T[k].n, e.localizedDescription.UTF8String); continue; }
    id<MTLBuffer> O = [d newBufferWithLength:256 * 4 options:0], A = [d newBufferWithLength:4096 options:0], B = [d newBufferWithLength:4096 options:0]; memcpy(A.contents + 256, data, sizeof data); memcpy(B.contents + 512, data2, sizeof data);
    id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder]; [c setComputePipelineState:p]; if (m == 0) { [c setBytes:data length:sizeof data atIndex:0]; [c setBytes:data2 length:sizeof data atIndex:1]; [c setBytes:data length:sizeof data atIndex:2]; } else { [c setBuffer:A offset:256 atIndex:0]; [c setBuffer:B offset:512 atIndex:1]; [c setBuffer:A offset:256 atIndex:2]; } if (m == 2) { [c setBuffer:A offset:0 atIndex:0]; [c setBufferOffset:256 atIndex:0]; } [c setBytes:z length:16 atIndex:3]; [c setBuffer:O offset:0 atIndex:4]; [c dispatchThreads:MTLSizeMake(256, 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)]; [c endEncoding]; [cb commit]; [cb waitUntilCompleted];
    float *o = O.contents; int w = 0, at = -1; float want = 0; for (int i = 0; i < 256; i++) { float x = 0; switch (k) { case 0: case 1: case 5: x = 100 + i % 24; break; case 2: case 3: case 6: x = 100 + i % 4 + 4 * (i % 6); break; case 4: { int at2 = 0; for (int b = 0; b < 6; b++) if (!((i >> b) & 1)) { x += 100 + at2 + i % 4; at2 += 4; } break; } case 7: case 8: x = ((i & 1) ? 100 : 200) + i % 24; break; case 9: for (int r = 0; r < 6; r++) for (int c = rows[r].a; c < rows[r].b; c++) x += (100 + r * 4 + c) * (r + 1); x += i; } if (o[i] != x) { w++; if (at < 0) at = i, want = x; } }
    if (w) { bad++; printf("%-30s %s: %d of 256 wrong, first %d: %g, not %g\n", T[k].n, m == 0 ? "setBytes " : m == 1 ? "buffer   " : "setOffset", w, at, o[at], want); } }
  printf("%d tests, %d WRONG\n", n, bad); return bad != 0; } }

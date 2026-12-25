// orbtest.m - an ORB feature matcher (Rublee et al. 2011) written for this port, stage by stage, on the GPU and in C on the processor.
// Prints for every stage how many results differ. Exact integer stages must agree fully. Variants cover textures, samplers,
// atomics appends, indirect dispatch, blits, function constants and argument passing. "orbtest" needs no reference file.
#import <Metal/Metal.h>
#include <math.h>
static int W = 512, H = 384;
#define MAXK 65535
static const char *src =
"#include <metal_stdlib>\nusing namespace metal;\n"
"constant int C[16][2]={{0,-3},{1,-3},{2,-2},{3,-1},{3,0},{3,1},{2,2},{1,3},{0,3},{-1,3},{-2,2},{-3,1},{-3,0},{-3,-1},{-2,-2},{-1,-3}};\n"
"constant int TH [[function_constant(0)]];\n"
"static int corner(texture2d<float,access::read> t,int2 p){int c=int(round(t.read(uint2(p)).r*255));int b=0,d=0;for(int k=0;k<16;k++){int v=int(round(t.read(uint2(p+int2(C[k][0],C[k][1]))).r*255));if(v>c+TH)b|=1<<k;if(v<c-TH)d|=1<<k;}b|=b<<16;d|=d<<16;int s=0;for(int k=0;k<16;k++)if(((b>>k)&0x1ff)==0x1ff||((d>>k)&0x1ff)==0x1ff)s=1;if(!s)return 0;int a=0;for(int k=0;k<16;k++)a+=abs(int(round(t.read(uint2(p+int2(C[k][0],C[k][1]))).r*255))-c);return a;}\n"
"kernel void score(texture2d<float,access::read> t[[texture(0)]],texture2d<ushort,access::write> o[[texture(1)]],uint2 g[[thread_position_in_grid]]){int2 p=int2(g);int s=0;if(p.x>=16&&p.y>=16&&p.x<int(t.get_width())-16&&p.y<int(t.get_height())-16)s=corner(t,p);o.write(ushort4(ushort(s)),g);}\n"
"kernel void scorebuf(device const uchar*t[[buffer(0)]],device ushort*o[[buffer(1)]],constant int2&z[[buffer(2)]],uint2 g[[thread_position_in_grid]]){int2 p=int2(g);int s=0;if(p.x>=16&&p.y>=16&&p.x<z.x-16&&p.y<z.y-16){device const uchar*q=t+p.y*z.x+p.x;int c=*q,b=0,d=0,a=0;for(int k=0;k<16;k++){int v=q[C[k][0]+C[k][1]*z.x];if(v>c+TH)b|=1<<k;if(v<c-TH)d|=1<<k;a+=abs(v-c);}b|=b<<16;d|=d<<16;for(int k=0;k<16;k++)if(((b>>k)&0x1ff)==0x1ff||((d>>k)&0x1ff)==0x1ff)s=a;}o[p.y*z.x+p.x]=ushort(s);}\n"
"struct K{short x,y;ushort s;ushort l;float a;};\n"
"kernel void nms(texture2d<ushort,access::read> t[[texture(0)]],device K*k[[buffer(0)]],device atomic_uint*n[[buffer(1)]],uint2 g[[thread_position_in_grid]]){int s=t.read(g).r;if(!s)return;for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)if(x||y){int v=t.read(uint2(int2(g)+int2(x,y))).r;if(v>s||(v==s&&(y<0||(y==0&&x<0))))return;}uint i=atomic_fetch_add_explicit(n,1u,memory_order_relaxed);if(i<65535u){k[i].x=short(g.x);k[i].y=short(g.y);k[i].s=ushort(s);k[i].l=0;k[i].a=0;}}\n"
"kernel void args(device const uint*n[[buffer(0)]],device uint*a[[buffer(1)]]){uint m=min(n[0],65535u);a[0]=(m+63)/64;a[1]=1;a[2]=1;a[3]=m;}\n"
"kernel void orient(texture2d<float,access::sample> t[[texture(0)]],device K*k[[buffer(0)]],constant uint&m[[buffer(1)]],device int2*mo[[buffer(2)]],sampler sm[[sampler(0)]],uint i[[thread_position_in_grid]]){if(i>=m)return;int2 c=int2(k[i].x,k[i].y);int a=0,b=0;for(int v=-15;v<=15;v++)for(int u=-15;u<=15;u++)if(u*u+v*v<=240){int p=int(round(t.sample(sm,float2(c+int2(u,v))+0.5f).r*255));a+=u*p;b+=v*p;}mo[i]=int2(a,b);k[i].a=atan2(float(b),float(a));}\n"
"kernel void blurh(texture2d<float,access::read> t[[texture(0)]],texture2d<float,access::write> o[[texture(1)]],uint2 g[[thread_position_in_grid]]){float s=0;const float w[4]={0.25f,0.1875f,0.125f,0.0625f};for(int k=-3;k<=3;k++)s+=w[abs(k)]*t.read(uint2(clamp(int(g.x)+k,0,int(t.get_width())-1),g.y)).r;o.write(float4(s),g);}\n"
"kernel void blurv(texture2d<float,access::read> t[[texture(0)]],texture2d<float,access::write> o[[texture(1)]],uint2 g[[thread_position_in_grid]]){float s=0;const float w[4]={0.25f,0.1875f,0.125f,0.0625f};for(int k=-3;k<=3;k++)s+=w[abs(k)]*t.read(uint2(g.x,clamp(int(g.y)+k,0,int(t.get_height())-1))).r;o.write(float4(s),g);}\n"
"kernel void shrink(texture2d<float,access::sample> t[[texture(0)]],texture2d<float,access::write> o[[texture(1)]],uint2 g[[thread_position_in_grid]]){constexpr sampler s(coord::normalized,address::clamp_to_edge,filter::linear);o.write(t.sample(s,(float2(g)+0.5f)/float2(o.get_width(),o.get_height())),g);}\n"
"kernel void brief(texture2d<float,access::read> t[[texture(0)]],device const K*k[[buffer(0)]],device uint*d[[buffer(1)]],device const char4*pt[[buffer(2)]],constant uint&m[[buffer(3)]],uint i[[thread_position_in_grid]]){if(i>=m)return;float c=cos(k[i].a),s=sin(k[i].a);int2 q=int2(k[i].x,k[i].y);uint r[8]={0,0,0,0,0,0,0,0};for(int j=0;j<256;j++){char4 e=pt[j];int2 a=q+int2(int(round(e.x*c-e.y*s)),int(round(e.x*s+e.y*c))),b=q+int2(int(round(e.z*c-e.w*s)),int(round(e.z*s+e.w*c)));if(t.read(uint2(a)).r<t.read(uint2(b)).r)r[j>>5]|=1u<<(j&31);}for(int j=0;j<8;j++)d[i*8+j]=r[j];}\n"
"kernel void match(device const uint*p[[buffer(0)]],device const uint*b[[buffer(1)]],device int4*o[[buffer(2)]],constant uint2&m[[buffer(3)]],device atomic_uint*good[[buffer(4)]],uint i[[thread_position_in_grid]]){if(i>=m.x)return;device const uint*a=p+i*8;int b1=999,b2=999,at=-1;for(uint j=0;j<m.y;j++){int d=0;for(int w=0;w<8;w++)d+=popcount(a[w]^b[j*8+w]);if(d<b1){b2=b1;b1=d;at=int(j);}else if(d<b2)b2=d;}bool g=b1<64&&float(b1)<0.8f*float(b2);if(g)atomic_fetch_add_explicit(good,1u,memory_order_relaxed);o[i]=int4(at,b1,b2,g);}\n"
"kernel void match4(device const uint4*a[[buffer(0)]],device const uint4*b[[buffer(1)]],device int4*o[[buffer(2)]],constant uint2&m[[buffer(3)]],device atomic_uint*good[[buffer(4)]],uint i[[thread_position_in_grid]]){if(i>=m.x)return;ushort b1=999,b2=999;int at=-1;for(uint j=0;j<m.y;j++){uint4 v=popcount(a[i*2]^b[j*2])+popcount(a[i*2+1]^b[j*2+1]);ushort d=ushort(v.x+v.y+v.z+v.w);b2=select(min(b2,d),b1,d<b1);at=select(at,int(j),d<b1);b1=min(b1,d);}bool g=b1<64&&float(b1)<0.8f*float(b2);if(g)atomic_fetch_add_explicit(good,1u,memory_order_relaxed);o[i]=int4(at,b1,b2,g);}\n";
#undef K
typedef struct { short x, y; unsigned short s, l; float a; } K;
static const int C[16][2] = {{0,-3},{1,-3},{2,-2},{3,-1},{3,0},{3,1},{2,2},{1,3},{0,3},{-1,3},{-2,2},{-3,1},{-3,0},{-3,-1},{-2,-2},{-1,-3}};
static id<MTLDevice> dev; static id<MTLCommandQueue> q; static id<MTLLibrary> lib; static int bad;
static id<MTLComputePipelineState> P(const char *n) {
  NSError *e = nil; MTLFunctionConstantValues *v = [MTLFunctionConstantValues new]; int th = 20; [v setConstantValue:&th type:MTLDataTypeInt atIndex:0];
  id<MTLFunction> f = [lib newFunctionWithName:@(n) constantValues:v error:&e]; id<MTLComputePipelineState> p = f ? [dev newComputePipelineStateWithFunction:f error:&e] : nil;
  if (!p) { printf("%s: BUILD %.300s\n", n, e.localizedDescription.UTF8String); exit(1); } return p;
}
static id<MTLBuffer> B(size_t n) { return [dev newBufferWithLength:n options:0]; }
static id<MTLTexture> T(MTLPixelFormat f, int w, int h, int priv) {
  MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:w height:h mipmapped:NO];
  d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite; d.storageMode = priv ? MTLStorageModePrivate : MTLStorageModeShared; return [dev newTextureWithDescriptor:d];
}
static int still; static void say(const char *what, int wrong, int of) { if (!still || wrong) printf("%-34s %d of %d wrong\n", what, wrong, of); if (wrong) bad++; }
typedef void (^Enc)(id<MTLComputeCommandEncoder>);
static void run(NSArray *steps) { // Enc blocks, all in one command buffer, one encoder each
  id<MTLCommandBuffer> cb = [q commandBuffer]; for (Enc s in steps) { id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder]; s(c); [c endEncoding]; }
  [cb commit]; [cb waitUntilCompleted]; if (cb.error) { printf("RUN %s\n", cb.error.localizedDescription.UTF8String); bad++; }
}
static void grid(id<MTLComputeCommandEncoder> c, int w, int h) { [c dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(h > 1 ? 8 : 64, h > 1 ? 8 : 1, 1)]; }
static NSData *back(id<MTLTexture> t, int bpp) { // through a blit, for private textures
  int w = (int)t.width, h = (int)t.height, bpr = (w * bpp + 255) & ~255; id<MTLBuffer> b = B(bpr * h); id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLBlitCommandEncoder> e = [cb blitCommandEncoder];
  [e copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(w, h, 1) toBuffer:b destinationOffset:0 destinationBytesPerRow:bpr destinationBytesPerImage:bpr * h]; [e endEncoding]; [cb commit]; [cb waitUntilCompleted];
  NSMutableData *o = [NSMutableData dataWithLength:w * h * bpp]; for (int y = 0; y < h; y++) memcpy((char *)o.mutableBytes + y * w * bpp, (char *)b.contents + y * bpr, w * bpp); return o;
}
static int cmpk(const void *a, const void *b) { const K *p = a, *r = b; return p->y != r->y ? p->y - r->y : p->x - r->x; }
static int R(float v) { return (int)roundf(v); }
static signed char pt[256][4];
static int features(const unsigned char *im, int w, int h, int priv, id<MTLBuffer> keys, id<MTLBuffer> desc) {
  id<MTLTexture> t = T(MTLPixelFormatR8Unorm, w, h, priv), sc = T(MTLPixelFormatR16Uint, w, h, priv), b1 = T(MTLPixelFormatR8Unorm, w, h, priv), b2 = T(MTLPixelFormatR8Unorm, w, h, priv), hf = T(MTLPixelFormatR8Unorm, w / 2, h / 2, priv);
  id<MTLBuffer> raw = [dev newBufferWithBytes:im length:w * h options:0], cnt = B(16), ind = B(16), mo = B(8 * MAXK), pts = [dev newBufferWithBytes:pt length:1024 options:0], sb = B(2 * w * h);
  if (priv) { id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLBlitCommandEncoder> e = [cb blitCommandEncoder]; [e copyFromBuffer:raw sourceOffset:0 sourceBytesPerRow:w sourceBytesPerImage:w * h sourceSize:MTLSizeMake(w, h, 1) toTexture:t destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)]; [e endEncoding]; [cb commit]; }
  else [t replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0 withBytes:im bytesPerRow:w];
  MTLSamplerDescriptor *sd = [MTLSamplerDescriptor new]; sd.normalizedCoordinates = NO; id<MTLSamplerState> sm = [dev newSamplerStateWithDescriptor:sd];
  id<MTLComputePipelineState> p1 = P("score"), p2 = P("nms"), p3 = P("args"), p4 = P("orient"), p5 = P("blurh"), p6 = P("blurv"), p7 = P("brief"), p8 = P("shrink"), p9 = P("scorebuf");
  memset(cnt.contents, 0, 16); MTLSize g = MTLSizeMake(64, 1, 1); int z[2] = {w, h}; int *zp = z;
  run(@[^(id<MTLComputeCommandEncoder> c) { [c setComputePipelineState:p1]; [c setTexture:t atIndex:0]; [c setTexture:sc atIndex:1]; grid(c, w, h);
          [c setComputePipelineState:p9]; [c setBuffer:raw offset:0 atIndex:0]; [c setBuffer:sb offset:0 atIndex:1]; [c setBytes:zp length:8 atIndex:2]; grid(c, w, h); },
        ^(id<MTLComputeCommandEncoder> c) { [c setComputePipelineState:p2]; [c setTexture:sc atIndex:0]; [c setBuffer:keys offset:0 atIndex:0]; [c setBuffer:cnt offset:0 atIndex:1]; grid(c, w, h); },
        ^(id<MTLComputeCommandEncoder> c) { [c setComputePipelineState:p3]; [c setBuffer:cnt offset:0 atIndex:0]; [c setBuffer:ind offset:0 atIndex:1]; grid(c, 1, 1); },
        ^(id<MTLComputeCommandEncoder> c) { [c setComputePipelineState:p4]; [c setTexture:t atIndex:0]; [c setSamplerState:sm atIndex:0]; [c setBuffer:keys offset:0 atIndex:0]; [c setBuffer:ind offset:12 atIndex:1]; [c setBuffer:mo offset:0 atIndex:2]; [c dispatchThreadgroupsWithIndirectBuffer:ind indirectBufferOffset:0 threadsPerThreadgroup:g]; },
        ^(id<MTLComputeCommandEncoder> c) { [c setComputePipelineState:p5]; [c setTexture:t atIndex:0]; [c setTexture:b1 atIndex:1]; grid(c, w, h); [c setComputePipelineState:p6]; [c setTexture:b1 atIndex:0]; [c setTexture:b2 atIndex:1]; grid(c, w, h);
          [c setComputePipelineState:p8]; [c setTexture:t atIndex:0]; [c setTexture:hf atIndex:1]; grid(c, w / 2, h / 2); },
        ^(id<MTLComputeCommandEncoder> c) { [c setComputePipelineState:p7]; [c setTexture:b2 atIndex:0]; [c setBuffer:keys offset:0 atIndex:0]; [c setBuffer:desc offset:0 atIndex:1]; [c setBuffer:pts offset:0 atIndex:2]; [c setBuffer:ind offset:12 atIndex:3]; [c dispatchThreadgroupsWithIndirectBuffer:ind indirectBufferOffset:0 threadsPerThreadgroup:g]; }]);
  // the same on the processor
  unsigned short *s = calloc(w * h, 2); K *k = malloc(sizeof(K) * MAXK); int n = 0;
  for (int y = 16; y < h - 16; y++) for (int x = 16; x < w - 16; x++) { const unsigned char *o = im + y * w + x; int c = *o, b = 0, d = 0, a = 0; for (int j = 0; j < 16; j++) { int v = o[C[j][0] + C[j][1] * w]; if (v > c + 20) b |= 1 << j; if (v < c - 20) d |= 1 << j; a += abs(v - c); } b |= b << 16; d |= d << 16; for (int j = 0; j < 16; j++) if (((b >> j) & 511) == 511 || ((d >> j) & 511) == 511) s[y * w + x] = a; }
  for (int y = 1; y < h - 1; y++) for (int x = 1; x < w - 1; x++) { int v = s[y * w + x], ok = v > 0; for (int j = -1; j <= 1 && ok; j++) for (int i = -1; i <= 1; i++) if (i || j) { int u = s[(y + j) * w + x + i]; if (u > v || (u == v && (j < 0 || (j == 0 && i < 0)))) { ok = 0; break; } } if (ok && n < MAXK) k[n++] = (K){x, y, v, 0, 0}; }
  int m = MIN(*(int *)cnt.contents, MAXK), e = 0; char l[80]; const char *kind = priv ? "private" : "shared";
#define SAY(what, wrong, of) (snprintf(l, 80, "%dx%d %s %s", w, h, kind, what), say(l, wrong, of))
  const unsigned short *gs = back(sc, 2).bytes, *gb = sb.contents; for (int i = 0; i < w * h; i++) e += gs[i] != s[i]; SAY("corner scores, texture", e, w * h);
  e = 0; for (int i = 0; i < w * h; i++) e += gb[i] != s[i]; SAY("corner scores, buffer", e, w * h);
  K *gk = malloc(sizeof(K) * MAXK); int *gi = malloc(4 * MAXK); memcpy(gk, keys.contents, sizeof(K) * m); for (int i = 0; i < m; i++) gk[i].l = i; qsort(gk, m, sizeof(K), cmpk);
  e = abs(m - n); for (int i = 0; i < MIN(m, n); i++) e += gk[i].x != k[i].x || gk[i].y != k[i].y || gk[i].s != k[i].s; SAY("corners kept", e, n);
  int *gm = mo.contents, e2 = 0; e = 0; for (int i = 0; i < MIN(m, n); i++) { int a = 0, b = 0; for (int v = -15; v <= 15; v++) for (int u = -15; u <= 15; u++) if (u * u + v * v <= 240) { int p = im[(k[i].y + v) * w + k[i].x + u]; a += u * p; b += v * p; } e += gm[gk[i].l * 2] != a || gm[gk[i].l * 2 + 1] != b; k[i].a = atan2f(b, a); float da = fabsf(gk[i].a - k[i].a); e2 += !(da < 1e-3f || fabsf(da - 2 * (float)M_PI) < 1e-3f); } SAY("moments, indirect + sampler", e, n); SAY("angles", e2, n);
  unsigned char *h1 = malloc(w * h), *h2 = malloc(w * h); const float wt[4] = {0.25f, 0.1875f, 0.125f, 0.0625f}; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float v = 0; for (int j = -3; j <= 3; j++) v += wt[abs(j)] * im[y * w + MAX(0, MIN(w - 1, x + j))]; h1[y * w + x] = R(v); } for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float v = 0; for (int j = -3; j <= 3; j++) v += wt[abs(j)] * h1[MAX(0, MIN(h - 1, y + j)) * w + x]; h2[y * w + x] = R(v); }
  const unsigned char *g2 = back(b2, 1).bytes; e = 0; for (int i = 0; i < w * h; i++) e += abs(g2[i] - h2[i]) > 2; SAY("blur (more than 2 off)", e, w * h);
  const unsigned char *gh = back(hf, 1).bytes; e = 0; for (int y = 0; y < h / 2; y++) for (int x = 0; x < w / 2; x++) { float fx = (x + 0.5f) * w / (w / 2) - 0.5f, fy = (y + 0.5f) * h / (h / 2) - 0.5f; int ix = fx, iy = fy; fx -= ix; fy -= iy; const unsigned char *o = im + iy * w + ix; float v = (o[0] * (1 - fx) + o[1] * fx) * (1 - fy) + (o[w] * (1 - fx) + o[w + 1] * fx) * fy; e += fabsf(gh[y * (w / 2) + x] - v) > 2; } SAY("half size (more than 2 off)", e, w * h / 4);
  unsigned *gd = desc.contents; e = 0; long bits = 0; for (int i = 0; i < MIN(m, n); i++) { float c = cosf(gk[i].a), si = sinf(gk[i].a); for (int j = 0; j < 256; j++) { int ax = k[i].x + R(pt[j][0] * c - pt[j][1] * si), ay = k[i].y + R(pt[j][0] * si + pt[j][1] * c), bx = k[i].x + R(pt[j][2] * c - pt[j][3] * si), by = k[i].y + R(pt[j][2] * si + pt[j][3] * c); int v = g2[ay * w + ax] < g2[by * w + bx]; bits += v != (int)((gd[gk[i].l * 8 + j / 32] >> (j & 31)) & 1); } } SAY("descriptor bits, over 1 in 1000", bits * 1000 > n * 256L ? (int)bits : 0, n * 256);
  return m;
}
int main(int argc, char **argv) { @autoreleasepool {
  if (argc > 2) { W = atoi(argv[1]); H = atoi(argv[2]); } still = argc > 3;
  dev = MTLCreateSystemDefaultDevice(); q = [dev newCommandQueue]; NSError *e = nil; lib = [dev newLibraryWithSource:@(src) options:nil error:&e]; if (!lib) { printf("BUILD %s\n", e.localizedDescription.UTF8String); return 1; }
  unsigned s = 7; for (int i = 0; i < 256; i++) for (int j = 0; j < 4; j++) { s = s * 1103515245 + 12345; pt[i][j] = (int)((s >> 16) % 19) - 9; }
  int S = (int)(1.5 * MAX(W, H)) + 40, half = S / 2; float *base = malloc(4 * S * S); for (int i = 0; i < S * S; i++) base[i] = 110; // random boxes, seen straight and turned
  for (int r = 0; r < S * S / 540; r++) { s = s * 1103515245 + 12345; int x = ((s >> 9) ^ (s << 9 >> 12)) % S; s = s * 1103515245 + 12345; int y = ((s >> 9) ^ (s << 9 >> 12)) % S; s = s * 1103515245 + 12345; int a = 6 + (s >> 12) % 34, b = 6 + (s >> 20) % 34; float v = (s >> 8) & 255; for (int j = y; j < MIN(S, y + b); j++) for (int i = x; i < MIN(S, x + a); i++) base[j * S + i] = v; }
  unsigned char *im[2] = {malloc(W * H), malloc(W * H)}; for (int k = 0; k < 2; k++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float t = k * 0.2f, u = x - W / 2, v = y - H / 2, fx = half + u * cosf(t) - v * sinf(t), fy = half + u * sinf(t) + v * cosf(t); int ix = fx, iy = fy; fx -= ix; fy -= iy; float *o = base + iy * S + ix; im[k][y * W + x] = R((o[0] * (1 - fx) + o[1] * fx) * (1 - fy) + (o[S] * (1 - fx) + o[S + 1] * fx) * fy); }
  for (int priv = 0; priv < 2; priv++) { id<MTLBuffer> k0 = B(sizeof(K) * MAXK), k1 = B(sizeof(K) * MAXK), d0 = B(32 * MAXK), d1 = B(32 * MAXK), o1 = B(16 * MAXK), o2 = B(16 * MAXK), good = B(8);
    unsigned m[2] = {features(im[0], W, H, priv, k0, d0), features(im[1], W, H, priv, k1, d1)}; unsigned *mp = m; id<MTLComputePipelineState> a = P("match"), b = P("match4"); memset(good.contents, 0, 8);
    run(@[^(id<MTLComputeCommandEncoder> c) { [c setComputePipelineState:a]; [c setBuffer:d0 offset:0 atIndex:0]; [c setBuffer:d1 offset:0 atIndex:1]; [c setBuffer:o1 offset:0 atIndex:2]; [c setBytes:mp length:8 atIndex:3]; [c setBuffer:good offset:0 atIndex:4]; grid(c, mp[0], 1);
            [c setComputePipelineState:b]; [c setBuffer:o2 offset:0 atIndex:2]; [c setBuffer:good offset:4 atIndex:4]; grid(c, mp[0], 1); }]);
    unsigned *A = d0.contents, *D = d1.contents; int *r1 = o1.contents, *r2 = o2.contents, w1 = 0, w2 = 0, cpu = 0; for (unsigned i = 0; i < m[0]; i++) { int x1 = 999, x2 = 999, at = -1; for (unsigned j = 0; j < m[1]; j++) { int d = 0; for (int w = 0; w < 8; w++) d += __builtin_popcount(A[i * 8 + w] ^ D[j * 8 + w]); if (d < x1) { x2 = x1; x1 = d; at = j; } else if (d < x2) x2 = d; } int g = x1 < 64 && (float)x1 < 0.8f * (float)x2; cpu += g; w1 += r1[i * 4] != at || r1[i * 4 + 1] != x1 || r1[i * 4 + 2] != x2 || r1[i * 4 + 3] != g; w2 += r2[i * 4] != at || r2[i * 4 + 1] != x1 || r2[i * 4 + 2] != x2 || r2[i * 4 + 3] != g; }
    say(priv ? "private: best matches" : "shared: best matches", w1, m[0]); say(priv ? "private: best matches, vectors" : "shared: best matches, vectors", w2, m[0]); printf("   good matches: GPU %u and %u, processor %d (corners %u and %u)\n", ((unsigned *)good.contents)[0], ((unsigned *)good.contents)[1], cpu, m[0], m[1]); }
  printf("%s\n", bad ? "WRONG" : "ALL RIGHT"); return bad != 0; } }

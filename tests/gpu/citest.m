// citest FILE - draws a picture through Core Image on the GPU in the ways Preview does, and says how much of it came out.
#import <Foundation/Foundation.h>
#import <CoreImage/CoreImage.h>
#import <Metal/Metal.h>
static void check(CIContext *c, const char *n, CIImage *i, CGRect r) {
    if (!i) { printf("%-12s NO IMAGE\n", n); return; }
    size_t w = r.size.width, h = r.size.height; NSMutableData *d = [NSMutableData dataWithLength:w * h * 4];
    CGColorSpaceRef s = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CFAbsoluteTime t = CFAbsoluteTimeGetCurrent();
    [c render:i toBitmap:d.mutableBytes rowBytes:w * 4 bounds:r format:kCIFormatRGBA8 colorSpace:s];
    t = CFAbsoluteTimeGetCurrent() - t;
    const uint8_t *p = d.bytes; double m[3] = {0}, v = 0; size_t set = 0;
    for (size_t k = 0; k < w * h; k++) { set += p[k * 4 + 3] != 0; for (int j = 0; j < 3; j++) m[j] += p[k * 4 + j]; }
    for (int j = 0; j < 3; j++) m[j] /= w * h;
    for (size_t k = 0; k < w * h; k++) { double e = p[k * 4] - m[0]; v += e * e; }
    printf("%-12s %s mean %3.0f %3.0f %3.0f spread %5.1f filled %3.0f%% %.0f ms\n", n, set && v > 0 ? "OK   " : "EMPTY", m[0], m[1], m[2],
           sqrt(v / (w * h)), 100.0 * set / (w * h), t * 1000);
}
int main(int argc, char **argv) { @autoreleasepool {
    CIImage *i = [CIImage imageWithContentsOfURL:[NSURL fileURLWithPath:@(argv[1])]];
    if (!i) { puts("cannot read the file"); return 1; }
    CGRect r = CGRectMake(0, 0, 800, 500);
    CIImage *small = [i imageByApplyingTransform:CGAffineTransformMakeScale(800 / i.extent.size.width, 500 / i.extent.size.height)];
    CIContext *cpu = [CIContext contextWithOptions:@{kCIContextUseSoftwareRenderer: @YES}];
    CIContext *gpu = [CIContext contextWithMTLDevice:MTLCreateSystemDefaultDevice()];
    printf("GPU: %s\n", MTLCreateSystemDefaultDevice().name.UTF8String);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CIColorKernel *k = [CIColorKernel kernelWithString:@"kernel vec4 swap(__sample s) { return vec4(s.b, s.g, s.r, s.a); }"];
#pragma clang diagnostic pop
    printf("kernel from source: %s\n", k ? "OK" : "FAILED");
    CIImage *sw = [k applyWithExtent:small.extent arguments:@[small]];
    CIImage *blur = [[small imageByClampingToExtent] imageByApplyingGaussianBlurWithSigma:8];
    CIImage *sharp = [small imageByApplyingFilter:@"CILanczosScaleTransform" withInputParameters:@{@"inputScale": @1.0}];
    CIImage *tone = [small imageByApplyingFilter:@"CIColorControls" withInputParameters:@{@"inputSaturation": @0.5, @"inputContrast": @1.2}];
    check(cpu, "cpu plain", small, r); check(gpu, "gpu plain", small, r); check(gpu, "gpu source", sw, r);
    check(gpu, "gpu blur", blur, r); check(gpu, "gpu lanczos", sharp, r); check(gpu, "gpu tone", tone, r);
} return 0; }

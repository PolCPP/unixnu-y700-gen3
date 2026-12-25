// scene.m - SceneKit scenes drawn off screen: a picture of each for comparing with a Mac, and how long a picture takes.
// cc -fobjc-arc -framework SceneKit -framework Metal -framework AppKit -framework ModelIO scene.m -o scene ; ./scene OUTDIR [WIDTH HEIGHT]
#import <SceneKit/SceneKit.h>
#import <Metal/Metal.h>
#import <AppKit/AppKit.h>
static NSImage *checker(int n, uint32_t a, uint32_t b, BOOL bump) {
    const int s = 512; NSBitmapImageRep *r = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:s pixelsHigh:s bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:s * 4 bitsPerPixel:32];
    uint8_t *p = r.bitmapData;
    for (int y = 0; y < s; ++y) for (int x = 0; x < s; ++x, p += 4) {
        if (bump) { float dx = sinf(x * .2f) * .5f, dy = cosf(y * .2f) * .5f; p[0] = 127 + 127 * dx; p[1] = 127 + 127 * dy; p[2] = 230; }
        else { uint32_t c = ((x * n / s) ^ (y * n / s)) & 1 ? a : b; p[0] = c >> 16; p[1] = c >> 8; p[2] = c; } p[3] = 255; }
    NSImage *i = [[NSImage alloc] initWithSize:NSMakeSize(s, s)]; [i addRepresentation:r]; return i;
}
static NSImage *sky(void) {
    const int w = 512, h = 256; NSBitmapImageRep *r = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:w * 4 bitsPerPixel:32];
    uint8_t *p = r.bitmapData; for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x, p += 4) { float t = y / (float)h; p[0] = 255 * (.25f + .6f * t); p[1] = 255 * (.45f + .35f * t); p[2] = 255 * (.95f - .5f * t); p[3] = 255; }
    NSImage *i = [[NSImage alloc] initWithSize:NSMakeSize(w, h)]; [i addRepresentation:r]; return i;
}
static SCNMaterial *pbr(id colour, float metal, float rough) { SCNMaterial *m = [SCNMaterial material]; m.lightingModelName = SCNLightingModelPhysicallyBased; m.diffuse.contents = colour; m.metalness.contents = @(metal); m.roughness.contents = @(rough); return m; }
static SCNScene *base(SCNCamera **cam, BOOL shadows) {
    SCNScene *s = [SCNScene scene]; s.background.contents = sky(); s.lightingEnvironment.contents = sky();
    SCNNode *c = [SCNNode node]; c.name = @"camera"; c.camera = *cam = [SCNCamera camera]; c.position = SCNVector3Make(0, 5, 14); c.eulerAngles = SCNVector3Make(-.28, 0, 0); (*cam).zFar = 200; [s.rootNode addChildNode:c];
    SCNNode *l = [SCNNode node]; l.light = [SCNLight light]; l.light.type = SCNLightTypeDirectional; l.light.intensity = 900; l.light.castsShadow = shadows; l.light.shadowMapSize = CGSizeMake(2048, 2048); l.light.shadowSampleCount = 8; l.light.shadowRadius = 4; l.light.orthographicScale = 18; l.position = SCNVector3Make(8, 14, 8); l.eulerAngles = SCNVector3Make(-.9, .7, 0); [s.rootNode addChildNode:l];
    SCNFloor *f = [SCNFloor floor]; f.reflectivity = 0; f.firstMaterial = pbr(checker(16, 0xb0b0b0, 0x404850, NO), 0, .7); f.firstMaterial.diffuse.contentsTransform = SCNMatrix4MakeScale(4, 4, 4); f.firstMaterial.diffuse.wrapS = f.firstMaterial.diffuse.wrapT = SCNWrapModeRepeat; f.firstMaterial.diffuse.mipFilter = SCNFilterModeLinear; f.firstMaterial.diffuse.maxAnisotropy = 8; [s.rootNode addChildNode:[SCNNode nodeWithGeometry:f]];
    return s;
}
static SCNScene *make(int k, NSString **name) {
    SCNCamera *cam; SCNScene *s = base(&cam, k != 0);
    NSArray *g = @[[SCNSphere sphereWithRadius:1], [SCNTorus torusWithRingRadius:1 pipeRadius:.35], [SCNBox boxWithWidth:1.6 height:1.6 length:1.6 chamferRadius:.2], [SCNCone coneWithTopRadius:0 bottomRadius:1 height:2], [SCNCapsule capsuleWithCapRadius:.5 height:2]];
    if (k <= 1) { *name = k ? @"shadows" : @"materials";
        for (int i = 0; i < 25; ++i) { SCNGeometry *o = [g[i % 5] copy]; o.materials = @[pbr([NSColor colorWithDeviceHue:i / 25. saturation:.7 brightness:.9 alpha:1], (i % 5) / 4., (i / 5) / 4.)]; if (i % 3 == 0) o.firstMaterial.normal.contents = checker(8, 0, 0, YES);
            SCNNode *n = [SCNNode nodeWithGeometry:o]; n.position = SCNVector3Make((i % 5 - 2) * 2.8, 1.1, (i / 5 - 2) * 2.8); n.eulerAngles = SCNVector3Make(i * .3, i * .5, 0); [s.rootNode addChildNode:n]; } }
    else if (k == 2) { *name = @"effects"; cam.wantsHDR = YES; cam.bloomIntensity = 1; cam.bloomThreshold = .8; cam.bloomBlurRadius = 12; cam.screenSpaceAmbientOcclusionIntensity = 1.5; cam.screenSpaceAmbientOcclusionRadius = 1; cam.wantsDepthOfField = YES; cam.focusDistance = 13; cam.fStop = .4; cam.vignettingIntensity = .6; cam.vignettingPower = 1;
        for (int i = 0; i < 16; ++i) { SCNGeometry *o = [g[i % 5] copy]; o.materials = @[pbr([NSColor colorWithDeviceHue:i / 16. saturation:.8 brightness:1 alpha:1], .1, .4)]; if (i % 4 == 0) { o.firstMaterial.emission.contents = [NSColor orangeColor]; o.firstMaterial.emission.intensity = 3; } SCNNode *n = [SCNNode nodeWithGeometry:o]; n.position = SCNVector3Make((i % 4 - 1.5) * 3, 1.1, (i / 4 - 2) * 4); [s.rootNode addChildNode:n]; } }
    else if (k == 3) { *name = @"glass-and-text"; SCNText *t = [SCNText textWithString:@"TB321FU" extrusionDepth:1]; t.font = [NSFont boldSystemFontOfSize:3]; t.chamferRadius = .1; t.flatness = .1; t.firstMaterial = pbr([NSColor colorWithRed:.9 green:.7 blue:.2 alpha:1], 1, .25); SCNNode *n = [SCNNode nodeWithGeometry:t]; n.position = SCNVector3Make(-6.5, 0, -2); [s.rootNode addChildNode:n];
        for (int i = 0; i < 7; ++i) { SCNSphere *o = [SCNSphere sphereWithRadius:1.1]; o.segmentCount = 64; o.firstMaterial = pbr([NSColor colorWithDeviceHue:i / 7. saturation:.6 brightness:1 alpha:1], 0, .05); o.firstMaterial.transparency = .45; o.firstMaterial.transparencyMode = SCNTransparencyModeDualLayer; SCNNode *b = [SCNNode nodeWithGeometry:o]; b.position = SCNVector3Make((i - 3) * 2, 1.2, 2 + (i % 2)); [s.rootNode addChildNode:b]; } }
    else if (k == 4) { *name = @"many"; for (int i = 0; i < 3000; ++i) { SCNGeometry *o = g[i % 5]; SCNNode *n = [SCNNode nodeWithGeometry:o]; float a = i * .39f, r = 2 + i * .012f; n.scale = SCNVector3Make(.3, .3, .3); n.position = SCNVector3Make(cosf(a) * r, .4 + (i % 17) * .35, sinf(a) * r - 10); n.eulerAngles = SCNVector3Make(i, i * 2, 0); [s.rootNode addChildNode:n]; } for (int i = 0; i < 5; ++i) ((SCNGeometry *)g[i]).firstMaterial = pbr([NSColor colorWithDeviceHue:i / 5. saturation:.7 brightness:.9 alpha:1], .3, .4); }
    else { *name = @"shader"; cam.wantsHDR = NO; SCNSphere *o = [SCNSphere sphereWithRadius:3]; o.segmentCount = 200; o.firstMaterial = pbr([NSColor redColor], .2, .3);
        o.shaderModifiers = @{ SCNShaderModifierEntryPointGeometry : @"_geometry.position.xyz += _geometry.normal * (0.25 * sin(6.0 * _geometry.position.y) * cos(5.0 * _geometry.position.x));", SCNShaderModifierEntryPointSurface : @"float2 p = _surface.diffuseTexcoord * 40.0; float d = length(fract(p) - 0.5); _surface.diffuse = mix(float4(0.9, 0.3, 0.1, 1.0), float4(0.1, 0.4, 0.9, 1.0), smoothstep(0.25, 0.3, d));" };
        SCNNode *n = [SCNNode nodeWithGeometry:o]; n.position = SCNVector3Make(0, 3.4, 0); [s.rootNode addChildNode:n]; }
    return s;
}
int main(int c, char **v) { @autoreleasepool {
    id<MTLDevice> d = MTLCreateSystemDefaultDevice(); id<MTLCommandQueue> q = [d newCommandQueue]; const int W = c > 3 ? atoi(v[2]) : 1280, H = c > 3 ? atoi(v[3]) : 800; setvbuf(stdout, NULL, _IONBF, 0);
    printf("%s %dx%d\n", d.name.UTF8String, W, H);
    for (int k = 0; k < 6; ++k) @autoreleasepool {
        NSString *name; SCNScene *s = make(k, &name); SCNRenderer *r = [SCNRenderer rendererWithDevice:d options:nil]; r.scene = s; r.pointOfView = [s.rootNode childNodeWithName:@"camera" recursively:NO];
        NSImage *i = [r snapshotAtTime:0 withSize:CGSizeMake(W, H) antialiasingMode:SCNAntialiasingModeMultisampling4X];
        [[[NSBitmapImageRep imageRepWithData:i.TIFFRepresentation] representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[NSString stringWithFormat:@"%s/%@.png", v[1], name] atomically:YES];
        MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm_sRGB width:W height:H mipmapped:NO]; td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead; td.storageMode = MTLStorageModePrivate; id<MTLTexture> t = [d newTextureWithDescriptor:td];
        __block int errors = 0; __block double gpu = 0; int n = 0; CFTimeInterval t0 = CACurrentMediaTime(); id<MTLCommandBuffer> last = nil;
        while (CACurrentMediaTime() - t0 < 3 && n < 600) { @autoreleasepool { MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor renderPassDescriptor]; p.colorAttachments[0].texture = t; p.colorAttachments[0].loadAction = MTLLoadActionClear; p.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLCommandBuffer> b = [q commandBuffer]; r.pointOfView.position = SCNVector3Make(sinf(n * .02f), 5, 14); [r renderAtTime:n / 60. viewport:CGRectMake(0, 0, W, H) commandBuffer:b passDescriptor:p]; [b addCompletedHandler:^(id<MTLCommandBuffer> x) { if (x.error) ++errors; gpu += x.GPUEndTime - x.GPUStartTime; }]; [b commit]; if (n % 3 == 2) [last waitUntilCompleted]; last = b; ++n; } }
        [last waitUntilCompleted]; double e = CACurrentMediaTime() - t0; usleep(20000);
        printf("%-15s %6.1f pictures/s, graphics chip %5.2f ms each, errors %d\n", name.UTF8String, n / e, gpu / n * 1000, errors); }
} }

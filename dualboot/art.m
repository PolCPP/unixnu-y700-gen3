// SPDX-License-Identifier: BSD-2-Clause-Patent
// cc -framework AppKit art.m && ./a.out > splash_art.h - the start screen's logo and hint, drawn with this Mac's own system font. The result is made at
// packing and is not part of the repository. 16 greys, run lengths: high nibble the grey, low nibble the length less one; turned onto the upright panel.
#import <AppKit/AppKit.h>
static void draw(const char *name, NSString *text, NSFont *font, int cx, int cy) {   // centred at cx, cy of the 2560 by 1600 picture
    NSDictionary *a = @{NSFontAttributeName: font, NSForegroundColorAttributeName: NSColor.whiteColor};
    NSSize s = [text sizeWithAttributes:a]; int w = ((int)ceil(s.width) + 9) & ~7, h = ((int)ceil(s.height) + 9) & ~7;
    NSMutableData *raw = [NSMutableData dataWithLength:w * h]; CGColorSpaceRef grey = CGColorSpaceCreateDeviceGray();
    CGContextRef c = CGBitmapContextCreate(raw.mutableBytes, w, h, 8, w, grey, kCGImageAlphaNone);
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:c flipped:NO];
    [text drawAtPoint:NSMakePoint((w - s.width) / 2, (h - s.height) / 2) withAttributes:a]; CGContextFlush(c);
    const unsigned char *p = raw.bytes; int left = cx - w / 2, top = cy - h / 2, n = 0, run = 0, last = -1;
    printf("static const uint32_t kSplash%sPlace[4] = {%du, %du, %du, %du};  /* x, y, width, height on the panel */\nstatic const uint8_t kSplash%s[] = {", name, top, 2560 - left - w, h, w, name);
    for (int y = 0; y < w; ++y) for (int x = 0; x <= h; ++x) {                       // panel line y is picture column w-1-y, panel column x is picture line x
        int v = x < h ? (p[x * w + (w - 1 - y)] + 8) / 17 : (y == w - 1 ? -2 : last); if (x == h && y < w - 1) continue;
        if (v == last && run < 16) { ++run; continue; }
        if (last >= 0) printf("%s0x%02x,", n++ % 24 ? "" : "\n", last << 4 | (run - 1)); last = v; run = 1;
    }
    printf("\n};\n"); fprintf(stderr, "%s %dx%d, %d bytes\n", name, w, h, n);
}
int main(void) { @autoreleasepool {
    printf("/* made by art.m; not for the repository */\n#include <stdint.h>\n");
    draw("Logo", @"\uF8FF", [NSFont systemFontOfSize:250], 1280, 720);
    draw("Hint", @"Android: press a volume button now", [NSFont systemFontOfSize:36 weight:NSFontWeightRegular], 1280, 1440);
} return 0; }

// raw2bmp.c - a MIPI raw 10 picture (4 pixels in 5 bytes) to a colour BMP: black level, grey-world white balance, simple demosaic at half size.
// raw2bmp IN OUT WIDTH HEIGHT STRIDE ORDER(0 BGGR 1 GRBG 2 RGGB 3 GBRG) [black]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
int main(int n, char **v)
{
    int w = atoi(v[3]), h = atoi(v[4]), s = atoi(v[5]), o = atoi(v[6]); double black = n > 7 ? atof(v[7]) : 64;
    unsigned char *d = calloc(1, (size_t)s * h); FILE *f = fopen(v[1], "rb"); size_t got = fread(d, 1, (size_t)s * h, f); fclose(f);
    static const int pos[4][4] = {{3, 1, 2, 0}, {1, 0, 3, 2}, {0, 1, 2, 3}, {2, 0, 3, 1}};      // place of R, G, G, B in the 2 x 2
    int W = w / 2, H = h / 2; float *p = malloc(sizeof(float) * 3 * W * H); double sum[3] = {0}, lo = 1e9, hi = 0, all = 0;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        double q[4];
        for (int k = 0; k < 4; ++k) { int X = 2 * x + (k & 1); unsigned char *l = d + (size_t)(2 * y + (k >> 1)) * s + X / 4 * 5; q[k] = l[X % 4] << 2 | (l[4] >> 2 * (X % 4) & 3); if (q[k] < lo) lo = q[k]; if (q[k] > hi) hi = q[k]; all += q[k]; }
        float c[3] = {q[pos[o][0]] - black, (q[pos[o][1]] + q[pos[o][2]]) / 2 - black, q[pos[o][3]] - black};
        for (int k = 0; k < 3; ++k) { if (c[k] < 0) c[k] = 0; p[3 * (y * W + x) + k] = c[k]; sum[k] += c[k]; }
    }
    printf("read %zu, lowest %.0f highest %.0f mean %.1f, red %.1f green %.1f blue %.1f\n", got, lo, hi, all / (4.0 * W * H), sum[0] / W / H, sum[1] / W / H, sum[2] / W / H);
    double g[3]; for (int k = 0; k < 3; ++k) g[k] = sum[k] > 0 ? sum[1] / sum[k] : 1;
    long hist[4096] = {0}; for (long i = 0; i < 3L * W * H; ++i) { int t = p[i] * g[i % 3]; hist[t > 4095 ? 4095 : t]++; }
    long c = 0; int top = 4095; for (; top > 1; --top) if ((c += hist[top]) > 3L * W * H / 200) break;
    int row = W * 3 + 3 & ~3; unsigned char *out = calloc(1, 54 + (size_t)row * H); memcpy(out, "BM", 2);
    *(int *)(out + 2) = 54 + row * H; *(int *)(out + 10) = 54; *(int *)(out + 14) = 40; *(int *)(out + 18) = W; *(int *)(out + 22) = H; *(short *)(out + 26) = 1; *(short *)(out + 28) = 24;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) for (int k = 0; k < 3; ++k) {
        double t = p[3 * (y * W + x) + 2 - k] * g[2 - k] / top; out[54 + (size_t)row * (H - 1 - y) + 3 * x + k] = t >= 1 ? 255 : 255 * pow(t, 1 / 2.2); }
    f = fopen(v[2], "wb"); fwrite(out, 1, 54 + (size_t)row * H, f); fclose(f); return 0;
}

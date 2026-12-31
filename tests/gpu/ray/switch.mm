// switch - which way rays go for the values of NATIVE_METAL_RAY_TRACING and NATIVE_METAL_RAY_HARDWARE; the function of the driver itself, no GPU.
#include "RayBuild.h"
#include <cstdio>
int main() {
    const char *ns[] = {"software, or no rays at all", "boxes and triangles by the chip", "boxes by the chip"}; int bad = 0, n = 0;
    const struct { const char *rays, *chip; NMRayChip want; } all[] = {
        {nullptr, nullptr, NMRayChipNone}, {nullptr, "0", NMRayChipNone}, {nullptr, "1", NMRayChipNone}, {nullptr, "2", NMRayChipNone}, {"0", nullptr, NMRayChipNone}, {"0", "2", NMRayChipNone}, {"", nullptr, NMRayChipNone}, {"2", nullptr, NMRayChipNone}, {"yes", "1", NMRayChipNone}, {"11", nullptr, NMRayChipNone},
        {"1", nullptr, NMRayChipInner}, {"1", "2", NMRayChipInner}, {"1", "1", NMRayChipAll},
        {"1", "0", NMRayChipNone}, {"1", "", NMRayChipNone}, {"1", "3", NMRayChipNone}, {"1", "-1", NMRayChipNone}, {"1", "yes", NMRayChipNone}, {"1", "2 ", NMRayChipNone}, {"1", " 1", NMRayChipNone}, {"1", "12", NMRayChipNone}, {"1", "02", NMRayChipNone}};
    for (auto &x : all) { const NMRayChip got = nm_ray_chip_wanted(x.rays, x.chip); ++n; bad += got != x.want; printf("%s RAY_TRACING=%-9s RAY_HARDWARE=%-9s %s\n", got == x.want ? "ok " : "BAD", x.rays ?: "(not set)", x.chip ?: "(not set)", ns[got]); }
    printf("RESULT: %d values, %d wrong\n", n, bad); return bad != 0;
}

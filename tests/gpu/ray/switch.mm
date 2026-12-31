// switch - which way rays go for the values of NATIVE_METAL_RAY_HARDWARE, where ray tracing is on and off; the function of the driver itself, no GPU.
#include "RayBuild.h"
#include <cstdio>
int main() {
    const char *ns[] = {"software, or no rays at all", "boxes and triangles by the chip", "boxes by the chip"}; int bad = 0, n = 0;
    const struct { bool rays; const char *chip; NMRayChip want; } all[] = {
        {false, nullptr, NMRayChipNone}, {false, "0", NMRayChipNone}, {false, "1", NMRayChipNone}, {false, "2", NMRayChipNone}, {false, "", NMRayChipNone},
        {true, nullptr, NMRayChipInner}, {true, "2", NMRayChipInner}, {true, "1", NMRayChipAll}, {true, "0", NMRayChipNone}, {true, "", NMRayChipNone}, {true, "3", NMRayChipNone},
        {true, "-1", NMRayChipNone}, {true, "yes", NMRayChipNone}, {true, "2 ", NMRayChipNone}, {true, " 1", NMRayChipNone}, {true, "12", NMRayChipNone}, {true, "02", NMRayChipNone}};
    for (auto &x : all) { const NMRayChip got = nm_ray_chip_wanted(x.rays, x.chip); ++n; bad += got != x.want; printf("%s rays %s RAY_HARDWARE=%-9s %s\n", got == x.want ? "ok " : "BAD", x.rays ? "on " : "off", x.chip ?: "(not set)", ns[got]); }
    printf("RESULT: %d values, %d wrong\n", n, bad); return bad != 0;
}

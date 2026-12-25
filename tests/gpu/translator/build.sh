#!/bin/zsh
# build.sh - the translator of ws/NativeMetal-preview for this Mac, with airtest. Compiles only what changed.
cd ~/unixnu-tb321fu; nm=$PWD/ws/NativeMetal-preview/cpp/air-to-nir; ms=$PWD/ws/nmbuild/UniXNU/.cache/mesa-work; mb=$PWD/ws/nmbuild/UniXNU/build/mesa-tu-macos27; t=arm64e-apple-macos27.0
f=(-target $t -isysroot $(xcrun --sdk macosx --show-sdk-path) -std=c++20 -O1 -g -DNDEBUG=1 -w -DNM_AIR_HAS_MESA=1 -DHAVE_FUNC_ATTRIBUTE_PACKED=1 -DUTIL_ARCH_LITTLE_ENDIAN=1 -DUTIL_ARCH_BIG_ENDIAN=0 -DHAVE_PTHREAD=1 -DHAVE_TIMESPEC_GET=1 -DHAVE_STRUCT_TIMESPEC=1 -I $nm/include -I $nm/src)
for s in include src src/compiler src/compiler/nir src/freedreno src/freedreno/common src/freedreno/ir3; do f+=(-isystem $ms/$s); done
for s in src src/compiler src/compiler/nir src/freedreno/ir3 src/freedreno/isa; do f+=(-isystem $mb/$s); done
new=$(ls -t $nm/include/air_to_nir/*(.) $nm/src/*.h*(N) | head -1)
for n in mtlb_parser bitcode_reader air_metadata air_to_nir ir3_pipeline air_to_nir_cabi air_cache; do
  o=airtest/obj/$n.o; [ $o -nt $nm/src/$n.cpp -a $o -nt $new ] || { clang++ $f -c $nm/src/$n.cpp -o $o 2>&1 | grep -E "error" & }
done; wait
a=(freedreno/ir3/libfreedreno_ir3.a freedreno/isa/libir3encode.a freedreno/isa/libir3decode.a freedreno/common/libfreedreno_common.a freedreno/fdl/libfreedreno_layout.a compiler/nir/libnir.a compiler/isaspec/libisaspec.a compiler/libcompiler.a util/libmesa_util.a c11/impl/libmesa_util_c11.a util/libmesa_util_simd.a util/blake3/libblake3.a)
clang++ $f airtest/airtest.cpp airtest/obj/*.o $mb/src/${^a} -lz -lm -o airtest/airtest 2>&1 | grep -E "error|ndefined|\"_" | head; codesign -s - -f airtest/airtest 2>/dev/null; ls -la airtest/airtest

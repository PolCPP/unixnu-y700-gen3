#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
import argparse,pathlib,re,subprocess,tempfile
p=argparse.ArgumentParser();p.add_argument("native_metal",type=pathlib.Path);root=p.parse_args().native_metal
rust=(root/"rust/native-metal-v2-ffi/src/lib.rs").read_text()
objc=(root/"objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm").read_text()
mapping=rust.split('pub extern "C" fn nm_v2_map_mtl_pixel_format(mtl_fmt: u64) -> u16 {',1)[1].split("\n}",1)[0]
table={}
for keys,target in re.findall(r"^\s*(\d+(?:\s*\|\s*\d+)*)\s*=>\s*PixelFormat::(\w+)\s+as u16,",mapping,re.M):
    for key in keys.split("|"):
        number=int(key);assert number not in table;table[number]=target
for fmt in range(552,556):
    assert fmt not in table,"reject packed XR storage"
for k,v in {80:"Bgra8Unorm",81:"Bgra8UnormSrgb",94:"Bgr10A2Unorm",115:"Rgba16Float"}.items():assert table.get(k)==v
assert re.search(r"- \(BOOL\)supportsBGR10A2\s*\{\s*return YES;\s*\}",objc)
cap=re.search(r"- \(BOOL\)supportsExtendedXR10Formats\s*\{(.*?)\}",objc,re.S)
assert cap and "return NO;" in cap[1] and "TARGET_OS_OSX" in cap[1]
func=re.search(r"static inline NSUInteger nm_v2_fallback_xr10_layer_format\(NSUInteger fmt\)\s*\{[^}]*\}",objc,re.S)
assert func
assert "if (nm_v2_is_window_server_proc()) return;" in objc
assert "if (!nm_v2_is_window_server_proc()) colorFormat = nm_v2_fallback_xr10_layer_format" in objc
assert "const uint16_t mapped = nm_v2_map_mtl_pixel_format(colorFormat);" in objc
for selector in ("setColorPixelFormat:atIndex:","setColorPixelFormat:","setPixelFormat:"):assert f'sel_registerName("{selector}")' in objc
with tempfile.TemporaryDirectory() as td:
    p=pathlib.Path(td)
    (p/"t.cpp").write_text("#include <cassert>\n#include <cstdint>\nusing NSUInteger=uint64_t;\n"+func[0]+"\nint main(){for(uint64_t i=0;i<1024;i++)assert(nm_v2_fallback_xr10_layer_format(i)==(i==552||i==554?80:i==553||i==555?81:i));assert(nm_v2_fallback_xr10_layer_format(UINT64_MAX)==UINT64_MAX);}\n")
    subprocess.run(["clang++","-std=c++17","-fsanitize=address,undefined",str(p/"t.cpp"),"-o",str(p/"t")],check=True)
    subprocess.run([str(p/"t")],check=True)
print("1025 mapping cases, matching pipeline and untouched packed texture formats PASS")

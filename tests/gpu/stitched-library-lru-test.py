# SPDX-License-Identifier: GPL-2.0-or-later
"""Source-bound host model: not an Objective-C runtime or GPU cache measurement."""
import argparse
from pathlib import Path
import os
import subprocess
import tempfile

p=argparse.ArgumentParser()
p.add_argument("--source", type=Path, required=True, help="prepared NativeAdrenoMetalV2.mm")
args=p.parse_args()
src=args.source.read_text()
candidate="_stitchedLibLRU" in src
start=src.index("if (lib && stitchSt && stitchCacheKey)")
end=src.index('nm_v2_diag_logf("MTLCompiler stitch (req 14) ok',start)
publish=src[start:end]
if candidate:
    assert "if (!retired && stitchSt->_stitchedLibCache.count >= 64u)" in publish
    assert "NSString *victim = stitchSt->_stitchedLibLRU.firstObject;" in publish
    assert "[stitchSt->_stitchedLibCache removeObjectForKey:victim]" in publish
    assert "__attribute__((objc_precise_lifetime))" in publish
    assert "retired = nil;" in publish
    assert "removeAllObjects" not in publish
    assert src.count("_stitchedLibLRU removeAllObjects") == 2
    hit=src[src.index("id<MTLLibrary> cached = stitchSt->_stitchedLibCache"):start]
    assert "removeObject:stitchCacheKey" in hit and "addObject:stitchCacheKey" in hit
else:
    assert "if (stitchSt->_stitchedLibCache.count >= 64u)" in publish
    assert "[stitchSt->_stitchedLibCache removeAllObjects]" in publish
with tempfile.TemporaryDirectory(prefix="stitch-lru-test-") as td:
    out=Path(td)/"model"
    model=Path(__file__).with_name("stitched-library-lru-model.cpp")
    subprocess.run([os.environ.get("CXX","c++"),"-std=c++17","-O1","-g","-pthread",
                    "-fsanitize=address,undefined","-fno-omit-frame-pointer",str(model),"-o",str(out)],check=True)
    subprocess.run([str(out)]+([] if candidate else ["--old"]),check=True)

# SPDX-License-Identifier: GPL-2.0-or-later
"""Source-bound host policy model; not Foundation execution."""
from dataclasses import dataclass
import argparse
from pathlib import Path
@dataclass
class URL:
    file:bool=False
    scheme:str|None=None
    host:str|None=None
    query:str|None=None
    fragment:str|None=None
    base:bool=False
    path:str|None=None

def original(u):
    return "reject" if u is None else "unchanged"

cases=[
(None,"reject"),(URL(file=True,scheme="file",path="/a"),"unchanged"),
(URL(file=True,scheme="file",host="old",query="old",fragment="old",path="/a"),"unchanged"),
(URL(path="/safe.metallib"),"file"),(URL(path="/"),"file"),
(URL(path="/a b"),"file"),(URL(path="/a/b"),"file"),
(URL(path=""),"reject"),(URL(path=None),"reject"),
(URL(path="relative"),"reject"),(URL(path="~/a"),"reject"),
(URL(path="/a",base=True),"reject"),
(URL(path="/a",host="example.invalid"),"reject"),(URL(path="/a",host=""),"reject"),
(URL(path="/a",query="ignored"),"reject"),(URL(path="/a",query=""),"reject"),
(URL(path="/a",fragment="ignored"),"reject"),(URL(path="/a",fragment=""),"reject"),
(URL(scheme="https",host="x",path="/a"),"unchanged")]

def normalize(u):
    if u is None:return "reject"
    if not u.file and u.scheme is None:
        if u.base or u.host is not None or u.query is not None or u.fragment is not None or not (u.path or "").startswith("/"):
            return "reject"
        return "file"
    return "unchanged"

if __name__ == "__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--source", type=Path, required=True, help="prepared NativeAdrenoMetalV2.mm")
    args=p.parse_args()
    src=args.source.read_text()
    anchor='if (error) *error = nm_make_error(NM_V2_ERR_INVALID_ARG, @"metallib URL is nil");'
    start=src.index(anchor)
    end=src.index("dataWithContentsOfURL:url", start)
    section=src[start:end]
    gate='if (!url.isFileURL && url.scheme == nil)'
    guard='if (url.baseURL || url.host || url.query || url.fragment || ![path hasPrefix:@"/"])'
    conversion='url = [NSURL fileURLWithPath:path];'
    if gate in section:
        assert guard in section and conversion in section, "incomplete normalization"
        assert section.index(gate)<section.index(guard)<section.index(conversion)
        fn=normalize
    else:
        assert guard not in section and conversion not in section
        fn=original
    bad=[(u,expected,fn(u)) for u,expected in cases if fn(u)!=expected]
    print(f"{len(cases)} model cases; {len(bad)} mismatches; policy={'candidate' if fn is normalize else 'original'}")
    assert not bad

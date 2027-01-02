# SPDX-License-Identifier: GPL-2.0-or-later
"""Source-bound host policy model; not Foundation execution or a file-existence test."""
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

def previous(u):
    if u is None:return "reject"
    if not u.file and u.scheme is None:
        if u.base or u.host is not None or u.query is not None or u.fragment is not None or not (u.path or "").startswith("/"):
            return "reject"
        return "file"
    return "unchanged"

# "file" means normalize using the decoded URL path; actual loading errors
# for absent files and empty paths remain the existing Foundation/loader path.
cases=[
(None,"reject"),(URL(file=True,scheme="file",path="/a"),"unchanged"),
(URL(file=True,scheme="file",host="old",query="old",fragment="old",path="/a"),"unchanged"),
(URL(path="/safe.metallib"),"file"),(URL(path="/"),"file"),
(URL(path="/a b"),"file"),(URL(path="/a/b"),"file"),
(URL(path=""),"unchanged"),(URL(path=None),"unchanged"),
(URL(path="relative.metallib"),"file"),(URL(path="~/a"),"file"),
(URL(path="/a",base=True),"file"),
(URL(path="/a",host="example.invalid"),"file"),(URL(path="/a",host=""),"file"),
(URL(path="/a",query="q=1"),"file"),(URL(path="/a",query=""),"file"),
(URL(path="/a",fragment="f"),"file"),(URL(path="/a",fragment=""),"file"),
(URL(scheme="https",host="x",path="/a"),"unchanged"),
(URL(path="/absent.metallib"),"file"),
(URL(path="relative space.metallib",query="q=1",fragment="f"),"file")]

def normalize(u):
    if u is None:return "reject"
    if not u.file and u.scheme is None and u.path:
        return "file"
    return "unchanged"

if __name__ == "__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--source",type=Path,required=True,help="prepared NativeAdrenoMetalV2.mm")
    args=p.parse_args()
    src=args.source.read_text()
    anchor='if (error) *error = nm_make_error(NM_V2_ERR_INVALID_ARG, @"metallib URL is nil");'
    start=src.index(anchor)
    end=src.index("dataWithContentsOfURL:url",start)
    section=src[start:end]
    gate='if (!url.isFileURL && !url.scheme && url.path.length)'
    conversion='url = [NSURL fileURLWithPath:url.path];'
    old_gate='if (!url.isFileURL && url.scheme == nil)'
    old_guard='if (url.baseURL || url.host || url.query || url.fragment || ![path hasPrefix:@"/"])'
    if gate in section:
        assert conversion in section and section.index(gate)<section.index(conversion)
        assert old_gate not in section and old_guard not in section
        fn=normalize
    elif old_gate in section:
        assert old_guard in section and 'url = [NSURL fileURLWithPath:path];' in section
        fn=previous
    else:
        assert gate not in section and conversion not in section and old_guard not in section
        fn=original
    bad=[(u,expected,fn(u)) for u,expected in cases if fn(u)!=expected]
    print(f"{len(cases)} model cases; {len(bad)} mismatches; policy={fn.__name__}")
    assert not bad

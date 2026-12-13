"""Export the draft cross-media relic contract for offline consumers."""
from __future__ import annotations
import argparse
import json
import re
from pathlib import Path
from . import SkellLangError
from .skellenese import canon
from .glyphs import SEALS

def registry():
    data=canon()["relic_network"]
    if data.get("schema")!="skell-relic-network-2" or data.get("status")!="draft":
        raise SkellLangError("unsupported relic registry")
    atlas=data["atlas"]
    if (atlas["legacy_count"],atlas["total_count"])!=(40,64):
        raise SkellLangError("unexpected rune atlas")
    ids,indices=set(),set()
    for e in data["relics"]:
        if not re.fullmatch(r"[a-z][a-z0-9-]{0,63}",e["id"]) or e["id"] in ids:
            raise SkellLangError("invalid or duplicate relic identity")
        index=e["rune_atlas_index"]
        if type(index) is not int or not 40<=index<64 or index in indices:
            raise SkellLangError("invalid or duplicate candidate rune")
        if e["seal"] not in SEALS or e["artwork_approved"] is not False or e["asset_status"]!="not inspected" or e["status"]!="proposed":
            raise SkellLangError("candidate status or seal invalid")
        for key in ("name","title","meaning","rune_motif"):
            if not isinstance(e[key],str) or not e[key] or len(e[key])>240 or not all(32<=ord(c)<=126 for c in e[key]):
                raise SkellLangError("invalid relic text")
        ids.add(e["id"]);indices.add(index)
    return data

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",type=Path,nargs="?")
    args=parser.parse_args()
    try:
        data=json.dumps(registry(),indent=2,ensure_ascii=True)+"\n"
        if args.output is None: print(data,end="")
        else:
            with args.output.open("x",encoding="utf-8",newline="\n") as f:f.write(data)
    except (SkellLangError,OSError) as exc:parser.exit(1,f"Skell Relics: {exc}\n")

if __name__=="__main__":main()

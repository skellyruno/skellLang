"""Export the draft cross-media relic contract for offline consumers."""
from __future__ import annotations
import argparse
import json
import re
from pathlib import Path
from . import SkellLangError
from .skellenese import canon
from .glyphs import SEALS

# This is the public v2 export boundary, not the private creative archive.
_CHANNELS = {"music":"Echoes","plugins":"Relics","websites":"Gates",
             "underground":"Expedition","book":"Chronicle","motion":"Visions",
             "language":"Codex"}
_ROOT_KEYS = {"schema","status","principle","story","channels","relics",
              "integration_rules","atlas"}
_RELIC_KEYS = {"id","name","seal","title","meaning","status","asset_status",
               "rune_atlas_index","rune_motif","artwork_approved"}
_ATLAS_KEYS = {"schema","source","revision","legacy_count","total_count","policy"}

def _record(value, keys):
    if type(value) is not dict or set(value) != keys:
        raise SkellLangError("unexpected public relic registry fields")

def _text(value, limit=512):
    if not isinstance(value,str) or not value.strip() or len(value)>limit or not all(32<=ord(c)<=126 for c in value):
        raise SkellLangError("invalid relic text")

def _list(value):
    if type(value) is not list:
        raise SkellLangError("expected relic registry list")

def validate_registry(data):
    """Validate the public v2 schema before exporting; reject unknown fields.

    Structural checks are not a substitute for editorial privacy review of
    permitted prose. Do not pass the private creative archive to this exporter.
    """
    _record(data,_ROOT_KEYS)
    if data["schema"]!="skell-relic-network-2" or data["status"]!="draft":
        raise SkellLangError("unsupported relic registry")
    for key in ("principle","story"):
        _text(data[key])
    atlas=data["atlas"]
    _record(atlas,_ATLAS_KEYS)
    if (atlas["schema"],atlas["source"])!=("skellcore-rune-atlas-1","skellyruno/skellcore-vst-template"):
        raise SkellLangError("unexpected rune atlas source")
    if type(atlas["revision"]) is not str or not re.fullmatch(r"[0-9a-f]{40}",atlas["revision"]):
        raise SkellLangError("invalid atlas revision")
    if any(type(atlas[key]) is not int for key in ("legacy_count","total_count")) or (atlas["legacy_count"],atlas["total_count"])!=(40,64):
        raise SkellLangError("unexpected rune atlas")
    _text(atlas["policy"])
    _list(data["channels"])
    channels={}
    for channel in data["channels"]:
        _record(channel,{"id","role","experience"})
        key=channel["id"]
        if type(key) is not str or key not in _CHANNELS or key in channels or channel["role"]!=_CHANNELS[key]:
            raise SkellLangError("unknown or duplicate relic channel")
        _text(channel["experience"])
        channels[key]=channel["role"]
    if channels!=_CHANNELS:
        raise SkellLangError("incomplete relic channels")
    _list(data["integration_rules"])
    if not data["integration_rules"]:
        raise SkellLangError("missing relic integration rules")
    for rule in data["integration_rules"]:
        _text(rule)
    _list(data["relics"])
    ids,indices=set(),set()
    for e in data["relics"]:
        _record(e,_RELIC_KEYS)
        if type(e["id"]) is not str or not re.fullmatch(r"[a-z][a-z0-9-]{0,63}",e["id"]) or e["id"] in ids:
            raise SkellLangError("invalid or duplicate relic identity")
        index=e["rune_atlas_index"]
        if type(index) is not int or not 40<=index<64 or index in indices:
            raise SkellLangError("invalid or duplicate candidate rune")
        if type(e["seal"]) is not str or e["seal"] not in SEALS or e["artwork_approved"] is not False or e["asset_status"]!="not inspected" or e["status"]!="proposed":
            raise SkellLangError("candidate status or seal invalid")
        for key in ("name","title","meaning","rune_motif"):
            _text(e[key],240)
        ids.add(e["id"]);indices.add(index)
    if not ids:
        raise SkellLangError("empty relic registry")
    return data

def registry():
    return validate_registry(canon()["relic_network"])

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

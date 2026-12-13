"""Explicit optional cultural spelling profile. Never rewrites normal source."""
import re
from . import SkellLangError

# Match quoted strings and comments before ASCII identifiers. A token boundary
# also protects Unicode identifier spellings; the underlying parser validates.
TOKEN=re.compile(r""" "(?:\\.|[^"\\])*" | '(?:\\.|[^'\\])*' | \#.* | \bno[ \t]+cap\b | \bcap\b """,re.X)
HEADERS={"skelly rune 2 kult":"skelly rune 2","skelly codex 2 kult":"skelly codex 2"}

def lower(source):
    if len(source.encode("utf-8"))>32768:
        raise SkellLangError("source exceeds 32 KiB")
    lines=source.splitlines()
    index=next((i for i,line in enumerate(lines) if line.strip() and not line.lstrip().startswith("#")),None)
    if index is None:return source
    header=lines[index].strip()
    if header not in HEADERS:return source
    lines[index]=HEADERS[header]
    rune=header.startswith("skelly rune")
    for i in range(index+1,len(lines)):
        line=lines[i]
        # Leave comments, quoted text and imported Crypt declarations intact.
        if not line.strip() or line.lstrip().startswith(("#","relic ")):continue
        if rune:
            line=re.sub(r"^([ \t]*)skell magic(?=[ \t])",r"\1skell recipe",line)
        else:
            line=re.sub(r"^([ \t]*)(?:necromancy|necro) zombie(?=[ \t])",r"\1vessel",line)
        def replace(m):
            word=m.group()
            if word=="cap":return "false"
            if word.startswith("no") and word.split()==["no","cap"]:return "true"
            return word
        lines[i]=TOKEN.sub(replace,line)
    return "\n".join(lines)+("\n" if source.endswith(("\n","\r")) else "")

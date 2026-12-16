"""Skell Glyphs R1: public reversible orthography, never encryption."""
from __future__ import annotations
import argparse
import html
from pathlib import Path
from . import SkellLangError

# Stable letter indices; each sign has a spine and a five-position branch pattern.
# All coordinates are fixed, never taken from user input. Read left to right.
ALPHABET="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
PUNCT=" .,!?:'-/"
SEALS={
 "flesh":"M16 3 Q3 9 5 19 Q8 27 16 29 Q24 27 27 19 Q29 9 16 3Z M16 10 L22 16 L16 23 L10 16Z",
 "bone":"M16 3 V29 M10 7 H22 M6 13 H26 M8 19 H24 M11 25 H21",
 "soul":"M16 8 L26 18 L16 29 L6 18Z M16 8 V2 M12 6 L16 2 L20 6",
 "echo":"M3 10 H8 L12 3 L17 20 L21 10 H28 M3 22 H8 L12 15 L17 29 L21 22 H28",
 "runa":"M24 7 A12 12 0 1 0 28 20 M24 7 H29 V2 M16 25 V9 M10 15 L16 9 L22 15",
 "runo":"M16 3 L28 13 L16 29 L4 13Z M16 3 V29 M10 13 H22 M12 7 L16 3 L20 7",
 "kultur":"M16 11 A6 6 0 1 0 16 23 A6 6 0 1 0 16 11 M16 11 V3 M11 21 L3 28 M21 21 L29 28"
}
def encode(text):
    if not isinstance(text,str) or len(text)>160 or any(ch not in ALPHABET+ALPHABET.lower()+PUNCT for ch in text):
        raise SkellLangError("glyph text supports up to 160 ASCII letters, digits and basic punctuation")
    # Case is explicit in this token transport; SVG intentionally uses uppercase forms.
    return " ".join(("L" if ch.islower() else "U")+str(ALPHABET.index(ch.upper())+1).zfill(2)
                    if ch.upper() in ALPHABET else "P"+str(PUNCT.index(ch)).zfill(2) for ch in text)
def decode(tokens):
    if not isinstance(tokens,str) or len(tokens)>640: raise SkellLangError("glyph token limit")
    result=[]
    for token in tokens.split():
        if len(token)!=3 or not token[1:].isascii() or not token[1:].isdigit(): raise SkellLangError("invalid glyph token")
        n=int(token[1:])
        if token[0] in "UL" and 1<=n<=len(ALPHABET):
            ch=ALPHABET[n-1]
            if token[0]=="L" and not ch.isalpha(): raise SkellLangError("invalid glyph case")
            result.append(ch.lower() if token[0]=="L" else ch)
        elif token[0]=="P" and 0<=n<len(PUNCT): result.append(PUNCT[n])
        else: raise SkellLangError("invalid glyph token")
    return "".join(result)
def letter_path(ch):
    if ch not in ALPHABET: raise SkellLangError("unknown glyph")
    n=ALPHABET.index(ch)
    # Distinct top mark for digit family; five mirrored branch positions for 26 letters.
    bits=n if n<26 else n-26
    parts=["M16 4 V28","M12 4 H20" if n<26 else "M12 4 L16 1 L20 4"]
    for i in range(5):
        y=7+4*i
        parts.append(f"M16 {y} L{26 if bits&(1<<i) else 6} {y+3}")
    return " ".join(parts)
def svg(text):
    encode(text)
    if not text: raise SkellLangError("empty inscription")
    columns=min(len(text),24)
    rows=(len(text)+columns-1)//columns
    width=columns*40+20
    height=rows*48+20
    out=[f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" role="img" aria-label="{html.escape(text,quote=True)}">',
         '<rect width="100%" height="100%" fill="#101610"/>']
    for i,ch in enumerate(text.upper()):
        x,y=10+(i%columns)*40,10+(i//columns)*48
        if ch in ALPHABET:
            out.append(f'<path transform="translate({x} {y})" d="{letter_path(ch)}" fill="none" stroke="#a3e5b1" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>')
        elif ch!=" ":
            out.append(f'<text x="{x+16}" y="{y+22}" text-anchor="middle" fill="#a3e5b1" font-size="20">{html.escape(ch)}</text>')
    return "\n".join(out+["</svg>",""])
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("text")
    p.add_argument("output",type=Path)
    a=p.parse_args()
    try:
        with a.output.open("x",encoding="utf-8",newline="\n") as f:f.write(svg(a.text))
    except (SkellLangError,OSError) as exc:p.exit(1,f"Skell Glyphs: {exc}\n")
if __name__=="__main__":main()

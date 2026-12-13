"""Skellenese R4: separate cultural vocabulary and explicit Codex lingo dialect.

No secret-message security claim. The translation grammar is intentionally small.
The Codex alias layer never changes ordinary .skell programs.
"""
from __future__ import annotations
import argparse
import json
import re
from importlib.resources import files
from pathlib import Path
from . import SkellLangError

PRONOUNS={"skell":"I","skel":"I","ske":"I","nem":"we","yu":"you","skella":"they"}
VERBS={"ru":("move forward","moved forward"),"luma":("shine","shone"),
       "reva":("return","returned"),"runer":("renew oneself","renewed oneself"),"runa":("renew oneself","renewed oneself"),"rena":("renew oneself","renewed oneself"),
       "awaken":("awaken","awakened"),"mend":("mend","mended"),"carve":("create","created"),
       "renem":("reunite","reunited"),"viva":("live","lived"),"sava":("preserve","preserved"),"vera":("seek truth","sought truth")}
ASPECT={"va":"future","thru":"complete","awhyl":"past"}
ALIASES={"skell recipe ":"skell function ","skell timeloop ":"skell repeat "}
MAX_BYTES=32768

def vocabulary():
    return json.loads(files("skelllang").joinpath("data/skellenese.json").read_text(encoding="utf-8"))

def lookup(word):
    key=word.strip().casefold()
    return next((entry for entry in vocabulary()["entries"] if key==entry["word"] or key in entry.get("aliases",[])),None)

def translate(sentence):
    """Controlled R4 grammar: SUBJECT [wit skell] [ASPECT] [na] VERB [OBJECT].
    Returns an English gloss, not arbitrary natural-language translation.
    """
    if not isinstance(sentence,str) or len(sentence)>256:
        raise SkellLangError("Skellenese sentence exceeds limit")
    m=re.fullmatch(r"\s*([a-z]+(?: +[a-z]+){1,7})\s*([.!?]{0,2})\s*",sentence.casefold(),re.ASCII)
    if not m or m[2] not in ("",".","!","!!","?"):
        raise SkellLangError("use subject, optional aspect, optional na, verb and punctuation")
    words=m[1].split()
    first=words.pop(0)
    subject=PRONOUNS.get(first)
    if subject is None:
        raise SkellLangError("unknown Skellenese pronoun")
    if words[:2]==["wit","skell"]:
        if first not in ("skell","skel","ske"):
            raise SkellLangError("kinship subject currently requires first-person singular")
        words=words[2:]
        subject="I and my companion"
        if not words:
            if m[2]=="?": return "Am I with my companion?"
            return "I am with my companion"+(m[2] or ".")
    aspect=ASPECT[words.pop(0)] if words and words[0] in ASPECT else "present"
    negative=bool(words and words[0]=="na")
    if negative: words.pop(0)
    if len(words)==3 and words[0]=="seek" and words[1] in ("mi","nem") and words[2] in ("runo","runos"):
        obj={"mi":"my","nem":"our"}[words[1]]+" "+("Runo" if words[2]=="runo" else "Runos")
        present,past="seek "+obj,"sought "+obj
    elif len(words)==1 and words[0] in VERBS:
        present,past=VERBS[words[0]]
        if words[0] in ("runer","runa","rena"):
            reflexive={"I":"myself","we":"ourselves","you":"yourself","they":"themselves","I and my companion":"ourselves"}[subject]
            present,past="renew "+reflexive,"renewed "+reflexive
    else:
        raise SkellLangError("unknown verb or invalid grammar")
    if aspect=="future": predicate=("will not " if negative else "will ")+present
    elif aspect=="complete": predicate=("have not " if negative else "have ")+past
    elif aspect=="past": predicate=("did not "+present) if negative else past
    else: predicate=("do not " if negative else "")+present
    if m[2]=="?":
        if aspect=="future": return "Will "+subject+(" not " if negative else " ")+present+"?"
        if aspect=="complete": return "Have "+subject+(" not " if negative else " ")+past+"?"
        return ("Did " if aspect=="past" else "Do ")+subject+(" not " if negative else " ")+present+"?"
    return subject[:1].upper()+subject[1:]+" "+predicate+(m[2] or ".")

def canon():
    """Return the public cultural registry, not a security or religious authority."""
    return json.loads(files("skelllang").joinpath("data/skellenese_canon.json").read_text(encoding="utf-8"))

def lower_lingo(source):
    """Explicit line-leading aliases only. Quoted text and comments untouched."""
    if len(source.encode("utf-8"))>MAX_BYTES:
        raise SkellLangError("lingo source exceeds limit")
    rows=source.splitlines()
    header=next((i for i,l in enumerate(rows) if l.strip() and not l.lstrip().startswith("#")),None)
    if header is None or rows[header].strip()!="skelly lingo 1":
        raise SkellLangError("begin with skelly lingo 1")
    rows[header]="skelly codex 2"
    for i in range(header+1,len(rows)):
        line=rows[i]
        text=line.lstrip()
        indent=line[:len(line)-len(text)]
        for alias,canonical in ALIASES.items():
            if text.startswith(alias):
                rows[i]=indent+canonical+text[len(alias):]
                break
    return "\n".join(rows)+"\n"

def compile_lingo(source,target="cpp"):
    from .codex import compile_codex
    return compile_codex(lower_lingo(source),target)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    subs=p.add_subparsers(dest="command",required=True)
    word=subs.add_parser("word")
    word.add_argument("word")
    phrase=subs.add_parser("translate")
    phrase.add_argument("sentence")
    subs.add_parser("dictionary")
    subs.add_parser("canon")
    code=subs.add_parser("compile")
    code.add_argument("source",type=Path)
    code.add_argument("output",type=Path)
    code.add_argument("--target",choices=("cpp","web"),default="cpp")
    args=p.parse_args()
    try:
        if args.command=="word":
            entry=lookup(args.word)
            if entry is None: raise SkellLangError("unknown dictionary word")
            print(json.dumps(entry,indent=2,ensure_ascii=True))
        elif args.command=="dictionary":
            print(json.dumps(vocabulary(),indent=2,ensure_ascii=True))
        elif args.command=="translate":
            print(translate(args.sentence))
        elif args.command=="canon":
            print(json.dumps(canon(),indent=2,ensure_ascii=True))
        else:
            from .native_controls import read_source
            result=compile_lingo(read_source(args.source),args.target)
            with args.output.open("x",encoding="utf-8",newline="\n") as out: out.write(result)
    except (SkellLangError,OSError,UnicodeError) as exc:
        p.exit(1,f"Skellenese: {exc}\n")

if __name__=="__main__": main()

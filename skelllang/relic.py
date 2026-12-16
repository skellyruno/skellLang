"""Bounded content-addressed Crypt linker. No network or implicit imports."""
from __future__ import annotations
import hashlib
import re
from pathlib import Path
from . import SkellLangError

KEY = r"[a-z][a-zA-Z0-9_]{0,31}"
IMPORT = re.compile(r"relic ("+KEY+r") seal ([0-9a-f]{64})")
MAX_BYTES = 32768
MAX_TOTAL = 65536

def directory_resolver(root):
    root=Path(root)
    if root.is_symlink() or not root.is_dir():
        raise SkellLangError("relic root must be a trusted existing directory")
    root=root.resolve()
    def resolve(name):
        if not re.fullmatch(KEY,name) or "__" in name:
            raise SkellLangError("invalid Crypt name")
        path=root/(name+".skell")
        if path.is_symlink() or not path.is_file() or path.resolve().parent!=root:
            raise SkellLangError("Crypt must be a regular file inside relic root")
        with path.open("rb") as stream:
            return stream.read(MAX_BYTES+1)
    return resolve

def link(rows,resolver):
    """Resolve explicit hashes in dependency order, preserving source provenance.

    The resolver is a caller-supplied capability, not a source-language operation.
    A returned byte sequence is verified before decoding or compiling. Nothing
    is downloaded, installed or executed. Names share the existing declaration
    namespace and collisions fail in the normal semantic checker.
    """
    done,active,output,provenance={},set(),[],[]
    total=0
    def imports(body):
        i=0
        while i<len(body) and body[i][1].startswith("relic "):
            line,s=body[i]
            m=IMPORT.fullmatch(s)
            if not m or "__" in m.group(1):
                raise SkellLangError(f"line {line}: relic NAME seal SHA256")
            visit(*m.groups())
            i+=1
        return body[i:]
    def visit(name,digest):
        nonlocal total
        if name in active:
            raise SkellLangError("cyclic Crypt dependency")
        if name in done:
            if done[name]!=digest: raise SkellLangError("conflicting Crypt identities")
            return
        if len(active)>=8 or len(active)+len(done)>=16:
            raise SkellLangError("Crypt dependency limit exceeded")
        if not callable(resolver):
            raise SkellLangError("relic imports need an explicit authorized resolver")
        try:
            raw=resolver(name)
        except (OSError,KeyError,SkellLangError):
            raise SkellLangError("Crypt unavailable in authorized source") from None
        if not isinstance(raw,bytes) or len(raw)>MAX_BYTES:
            raise SkellLangError("Crypt source exceeds limit or is not bytes")
        if hashlib.sha256(raw).hexdigest()!=digest:
            raise SkellLangError("Crypt content does not match sealed hash")
        total+=len(raw)
        if total>MAX_TOTAL: raise SkellLangError("combined Crypt source exceeds limit")
        try:
            source=raw.decode("utf-8")
        except UnicodeError:
            raise SkellLangError("Crypt must be UTF-8") from None
        body=[(f"{name}:{i}",s.strip()) for i,s in enumerate(source.splitlines(),1)
              if s.strip() and not s.lstrip().startswith("#")]
        if len(body)<3 or body[0][1]!="skelly crypt 1 "+name or body[-1][1]!="seal crypt":
            raise SkellLangError("Crypt identity or closing seal is invalid")
        active.add(name)
        declarations=imports(body[1:-1])
        for line,s in declarations:
            if s.startswith(("soul ","awaken","relic ","skelly ","seal crypt")):
                raise SkellLangError(f"line {line}: Crypt contains an entry point or invalid import")
        output.extend(declarations)
        if len(output)>255: raise SkellLangError("combined declaration limit exceeded")
        active.remove(name)
        done[name]=digest
        provenance.append((name,digest))
    root=imports(rows[1:])
    if len(root)+len(output)>255: raise SkellLangError("combined sentence limit exceeded")
    return [rows[0],*output,*root],tuple(provenance)

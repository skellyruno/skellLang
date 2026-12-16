"""Codex 2 — typed Skeleton contracts, pulses and affine Soul vessels.

Uses the Codex expression checker and target renderer. New semantics are
checked before generating native C++17 or JavaScript. No runtime source eval.
"""
from __future__ import annotations

import ast
from dataclasses import dataclass, field
import re
from .codex import Compiler, TYPES, symbol, render
from .ownership import Ledger, Lifetime, OwnedType, lower as lower_lifetime, verify as verify_lifetime

@dataclass(frozen=True)
class Signature:
    args: tuple[tuple[str, str], ...]
    @property
    def types(self):
        return tuple(t for _, t in self.args)

@dataclass
class Pulse:
    name: str
    signature: Signature
    body: list[str] = field(default_factory=list)

@dataclass
class Skeleton:
    name: str
    contracts: tuple[str, ...]
    bones: dict[str, tuple[str, str]] = field(default_factory=dict)
    pulses: dict[str, Pulse] = field(default_factory=dict)

@dataclass(frozen=True)
class VaultSpec:
    kind: str
    count: int

@dataclass
class SoulIR:
    sigils: dict[str, dict[str, Signature]] = field(default_factory=dict)
    echoes: dict[str, Signature] = field(default_factory=dict)
    skeletons: dict[str, Skeleton] = field(default_factory=dict)
    name: str = ""
    permission: str = ""
    parallel: bool = False

class SoulCompiler(Compiler):
    def __init__(self,target,*,trace=False):
        super().__init__(target,trace=trace)
        self.ir=SoulIR()
        self.signature_block=None
        self.record=None
        self.pulse=None
        self.pulse_flow=[]
        self.vessels={}
        self.retired=set()
        self.constants=set()
        self.attempts=[]
        self.soul_open=False
        self.phantoms={}
        self.phantom_count=0
        self.vaults={}
        self.vault_budget=0
        self.vault_manifest={}
        self.ownership=Ledger()

    def own(self,op,key,source=None,owned_type=None):
        event=Lifetime(op,key,self.line,source,owned_type)
        self.ownership.apply(event)
        self.main.extend(lower_lifetime(event,self.web))

    def fresh(self,key,scope):
        if key in self.phantoms or key in self.retired or key in self.ir.sigils or key in self.ir.echoes or key==self.ir.name or key=="self":
            self.fail("name is reserved, retired or already declared")
        return super().fresh(key,scope)

    def member(self,name,bone):
        if name=="self" and self.pulse is not None:
            return ("this." if self.web else "this->")+symbol(bone)
        if name in self.vessels and not self.web:
            return symbol(name)+"->"+symbol(bone)
        return super().member(name,bone)

    def index_type(self,name,scope):
        if scope.get(name)!="vault" or name not in self.vaults:
            self.fail("indexing requires a live Vault")
        return self.vaults[name].kind

    def indexed(self,name,index,scope):
        self.index_type(name,scope)
        spec=self.vaults[name]
        ptr=symbol(name) if self.web else "(*"+symbol(name)+")"
        return ptr+"[checked_vault_index("+index+", "+str(spec.count)+")]",spec.kind

    def signature(self,text):
        if not text or text=="nothing":
            return Signature(())
        args=[]
        for item in text.split(","):
            p=item.strip().split(" as ")
            if len(p)>2 or (len(p)==2 and p[1] not in TYPES):
                self.fail("pulse inputs use NAME as number, truth or text")
            name=p[0]
            symbol(name)
            if name=="self" or name in TYPES or name in ("true","false") or any(a==name for a,_ in args):
                self.fail("duplicate or reserved pulse input")
            args.append((name,p[1] if len(p)==2 else "number"))
        if len(args)>8: self.fail("at most eight pulse inputs")
        return Signature(tuple(args))

    def pulse_header(self,line):
        m=re.fullmatch(r"pulse (\w+) receives (.+)",line)
        if not m: self.fail("pulse NAME receives INPUTS or nothing")
        name,args=m.groups()
        symbol(name)
        return name,self.signature(args)

    def arguments(self,source,scope,sig):
        if not source or source=="nothing":
            items=[]
        else:
            # Parse only a tuple of expressions. Do not execute it.
            try:
                if len(source)>1024: self.fail("pulse argument list too long")
                tree=ast.parse("("+source+",)",mode="eval").body
                if not isinstance(tree,ast.Tuple): self.fail("invalid pulse arguments")
                items=[ast.get_source_segment("("+source+",)",x) for x in tree.elts]
            except (SyntaxError,ValueError,RecursionError):
                self.fail("invalid pulse arguments")
        if len(items)!=len(sig.args): self.fail("pulse argument count does not match")
        result=[]
        for item,(_,expected) in zip(items,sig.args):
            if item is None: self.fail("invalid argument")
            value,kind=self.expression(item,scope)
            if kind!=expected: self.fail("pulse argument type does not match")
            result.append(value)
        return ", ".join(result)

    def finish_record(self):
        r=self.record
        if not r.bones: self.fail("skeleton needs at least one bone")
        for name in r.contracts:
            for pulse,sig in self.ir.sigils[name].items():
                if pulse not in r.pulses or r.pulses[pulse].signature.types!=sig.types:
                    self.fail(f"skeleton does not fulfill sigil {name}: pulse {pulse}")
        bones=[]
        for name,(value,kind) in r.bones.items():
            bones.append(("this." if self.web else TYPES[kind]+" ")+symbol(name)+" = "+value+";")
        if self.web:
            lines=["class "+symbol(r.name)+" {","  constructor() {",*["    "+x for x in bones],"  }"]
        else:
            lines=["struct "+symbol(r.name)+" {",*["  "+x for x in bones]]
        for p in r.pulses.values():
            args=", ".join(symbol(a) if self.web else TYPES[t]+" "+symbol(a) for a,t in p.signature.args)
            lines += ["  "+("" if self.web else "void ")+symbol(p.name)+"("+args+") {",
                      *["    "+x for x in p.body],"  }"]
        lines.append("}" if self.web else "};")
        self.declarations.append("\n".join(lines))
        self.records[r.name]={k:t for k,(_,t) in r.bones.items()}
        self.ir.skeletons[r.name]=r
        self.record=None

    def feed_pulse(self,line):
        p=self.pulse
        scope=dict(p.signature.args)
        scope["self"]=self.record.name
        body=p.body
        if line=="seal":
            if self.pulse_flow:
                self.pulse_flow.pop()
                body.append("}")
            else:
                self.record.pulses[p.name]=p
                self.pulse=None
            return
        if line=="otherwise":
            if not self.pulse_flow or self.pulse_flow[-1]: self.fail("otherwise needs a when")
            self.pulse_flow[-1]=True
            body.append("} else {")
            return
        if line.startswith("when "):
            if len(self.pulse_flow)>=8: self.fail("pulse nesting limit")
            v,t=self.expression(line[5:],scope,False)
            if t!="truth": self.fail("when needs truth")
            self.pulse_flow.append(False)
            body.append("if ("+v+") {")
            return
        m=re.fullmatch(r"carve (\w+) (by|=) (.+)",line)
        if m:
            key,op,expr=m.groups()
            if key not in self.record.bones: self.fail("unknown bone")
            t=self.record.bones[key][1]
            if op=="by":
                if t!="number": self.fail("carve by requires a number bone")
                expr="self."+key+" + ("+expr+")"
            v,kind=self.expression(expr,scope,False)
            if t!=kind: self.fail("bone type cannot change")
            body.append(self.member("self",key)+" = "+v+";")
            return
        m=re.fullmatch(r"(silence|revive) (\w+)",line)
        if m:
            op,key=m.groups()
            if key not in self.record.bones or self.record.bones[key][1]!="truth":
                self.fail("silence and revive require a truth bone")
            body.append(self.member("self",key)+" = "+("false" if op=="silence" else "true")+";")
            return
        self.fail("pulse supports carve, silence, revive, when, otherwise and seal")

    def feed(self,line):
        if self.ended: self.fail("nothing follows awaken")
        if self.pulse:
            self.feed_pulse(line)
            return
        if self.record:
            if line=="seal":
                self.finish_record()
                return
            if line.startswith("pulse "):
                name,sig=self.pulse_header(line)
                if name==self.record.name or name in self.record.pulses or name in self.record.bones:
                    self.fail("duplicate pulse or bone")
                self.records[self.record.name]={k:t for k,(_,t) in self.record.bones.items()}
                self.pulse=Pulse(name,sig)
                return
            if self.record.pulses: self.fail("declare all bones before pulses")
            m=re.fullmatch(r"bone (\w+) : (number|truth|text)(?: = (.+))?",line)
            if not m: self.fail("bone NAME : TYPE = VALUE")
            key,t,expr=m.groups()
            symbol(key)
            if key==self.record.name or key in self.record.bones or len(self.record.bones)>=32: self.fail("duplicate or too many bones")
            v,actual=self.expression(expr if expr is not None else {"number":"0","truth":"false","text":'""'}[t],{},False)
            if t!=actual: self.fail("bone initial value type mismatch")
            self.record.bones[key]=(v,t)
            return
        if self.signature_block is not None:
            if line=="seal":
                if not self.ir.sigils[self.signature_block]: self.fail("sigil must declare a pulse")
                self.signature_block=None
            else:
                name,sig=self.pulse_header(line)
                pulses=self.ir.sigils[self.signature_block]
                if name in pulses: self.fail("duplicate sigil pulse")
                pulses[name]=sig
            return
        if self.block:
            # Existing Codex 1 function compiler, with its established restrictions.
            super().feed(line)
            return
        if not self.soul_open:
            m=re.fullmatch(r"sigil (\w+)",line)
            if m:
                name=m.group(1)
                self.fresh(name,self.names)
                self.ir.sigils[name]={}
                self.signature_block=name
                return
            m=re.fullmatch(r"echo (\w+) carries (.+)",line)
            if m:
                name,args=m.groups()
                self.fresh(name,self.names)
                self.ir.echoes[name]=self.signature(args)
                return
            m=re.fullmatch(r"skeleton (\w+)(?: bears (.+))?",line)
            if m:
                name,contracts=m.groups()
                self.fresh(name,self.names)
                contracts=tuple(x.strip() for x in contracts.split(",")) if contracts else ()
                if len(set(contracts))!=len(contracts) or any(x not in self.ir.sigils for x in contracts):
                    self.fail("unknown or duplicate sigil")
                self.record=Skeleton(name,contracts)
                return
            if line.startswith("skell function "):
                super().feed(line)
                return
            m=re.fullmatch(r"soul (\w+) permits (console|sealed)( and parallel)?",line)
            if m:
                name,permission,parallel=m.groups()
                if parallel and self.web: self.fail("parallel Soul capability currently requires native target")
                self.fresh(name,self.names)
                self.ir.name,self.ir.permission=name,permission
                self.ir.parallel=bool(parallel)
                self.soul_open=True
                return
            self.fail("declare sigils, echoes, skeletons and functions, then open a soul")
        if line.startswith(("skeleton ","sigil ","echo ","soul ","skell function ")):
            self.fail("declare types and functions before the soul")
        if line in ("awaken","awaken native","awaken web"):
            if line=="awaken native" and self.web or line=="awaken web" and not self.web:
                self.fail("awaken target does not match compiler target")
            if self.attempts: self.fail("close attempt/mend before awaken")
            if self.phantoms: self.fail("rejoin every phantom before awaken")
            super().feed("awaken")
            return
        if line.startswith("skell print ") and self.ir.permission!="console":
            self.fail("sealed soul has no console capability")
        if line=="skell attempt":
            if self.flow or self.attempts: self.fail("attempt must be a top-level soul statement")
            self.attempts.append([self.names,False])
            self.names=self.names.copy()
            self.main.append("try {")
            return
        if line=="mend fracture":
            if not self.attempts or self.attempts[-1][1] or self.flow:
                self.fail("mend requires an open attempt without nested blocks")
            self.attempts[-1][1]=True
            self.names=self.attempts[-1][0].copy()
            self.main.append("} catch (error) { if (!(error instanceof CodexFracture)) throw error;" if self.web else "} catch (const CodexFracture&) {")
            return
        if line=="seal" and self.attempts and not self.flow:
            if not self.attempts[-1][1]: self.fail("attempt needs mend fracture")
            self.names=self.attempts.pop()[0]
            self.main.append("}")
            return
        if line.startswith("fracture "):
            v,t=self.expression(line[len("fracture "):],self.names)
            if t!="text": self.fail("fracture needs a text message")
            self.main.append(("throw new CodexFracture(" if self.web else "throw CodexFracture(")+v+");")
            return
        if line.startswith("seal "):
            if self.flow or self.attempts: self.fail("sealed values are declared at soul scope")
            m=re.fullmatch(r"seal (\w+) = (.+)",line)
            if not m: self.fail("seal NAME = EXPRESSION")
            key,expr=m.groups()
            name=self.fresh(key,self.names)
            v,t=self.expression(expr,self.names)
            self.names[key]=t
            self.constants.add(key)
            self.main.append(("const " if self.web else "const "+TYPES[t]+" ")+name+" = "+v+";")
            return
        if line.startswith(("phantom ","rejoin ")):
            if self.flow or self.attempts: self.fail("Phantom lifecycle must be at soul scope")
            if not self.ir.parallel: self.fail("Phantoms require explicit parallel Soul permission")
            m=re.fullmatch(r"phantom (\w+) invokes (\w+)(?: with (.+))?",line)
            if m:
                key,fn,args=m.groups()
                name=self.fresh(key,self.names)
                if fn not in self.functions: self.fail("phantom requires a declared pure skell function")
                if len(self.phantoms)>=8 or self.phantom_count>=16:
                    self.fail("phantom budget exceeded: 8 live and 16 total")
                inputs,result=self.functions[fn]
                sig=Signature(tuple(("input"+str(i),kind) for i,kind in enumerate(inputs)))
                values=self.arguments(args,self.names,sig)
                self.phantoms[key]=result
                self.phantom_count+=1
                # std::async decays/copies primitive arguments before launching.
                # No references to a Vessel or ambient mutable state cross threads.
                self.main.append("auto "+name+" = std::async(std::launch::async, "+symbol(fn)+
                                 (", "+values if values else "")+");")
                return
            m=re.fullmatch(r"rejoin (\w+) as (\w+)",line)
            if m:
                key,result=m.groups()
                name=self.fresh(result,self.names)
                if key not in self.phantoms: self.fail("rejoin requires a live phantom")
                self.names[result]=self.phantoms.pop(key)
                self.retired.add(key)
                self.main.append("auto "+name+" = "+symbol(key)+".get();")
                return
            self.fail("phantom NAME invokes FUNCTION with INPUTS; rejoin NAME as RESULT")
        if line.startswith("skell set "):
            key=line[len("skell set "):].split("=",1)[0].strip()
            if key in self.constants: self.fail("cannot change a sealed value")
        if line.startswith("vault "):
            if self.flow or self.attempts: self.fail("Vault lifetime begins at soul scope")
            m=re.fullmatch(r"vault (\w+) holds (number|truth|text) count ([1-9][0-9]{0,2})",line)
            if not m: self.fail("vault NAME holds TYPE count N")
            key,kind,n=m.groups();n=int(n)
            name=self.fresh(key,self.names)
            if n>256 or self.vault_budget+n>4096: self.fail("Vault storage budget exceeded")
            spec=VaultSpec(kind,n)
            self.vaults[key]=self.vault_manifest[key]=spec
            self.vault_budget+=n
            self.names[key]="vault"
            self.own("create",key,owned_type=OwnedType("vault",kind,n))
            return
        m=re.fullmatch(r"skell store (\w+) at (.+?) = (.+)",line)
        if m:
            key,idx,expr=m.groups()
            i,t=self.expression(idx,self.names)
            if t!="number": self.fail("Vault index must be a number")
            dst,kind=self.indexed(key,i,self.names)
            value,actual=self.expression(expr,self.names)
            if actual!=kind: self.fail("Vault element type cannot change")
            # Evaluate the checked index before the RHS on both targets.
            ptr=symbol(key) if self.web else "(*"+symbol(key)+")"
            idxexpr="checked_vault_index("+i+", "+str(self.vaults[key].count)+")"
            self.main.append("{ "+("const " if self.web else "const auto ")+"vault_index = "+idxexpr+"; "+ptr+"[vault_index] = "+value+"; }")
            return
        if line.startswith(("vessel ","inherit ","bury ")):
            if self.flow or self.attempts: self.fail("vessel lifetime transitions must be at soul scope")
            m=re.fullmatch(r"vessel (\w+) from (\w+)",line)
            if m:
                key,record=m.groups()
                name=self.fresh(key,self.names)
                if record not in self.ir.skeletons: self.fail("unknown vessel skeleton")
                self.names[key]=self.vessels[key]=record
                self.own("create",key,owned_type=OwnedType("vessel",record))
                return
            m=re.fullmatch(r"inherit (\w+) from (\w+)",line)
            if m:
                key,old=m.groups()
                name=self.fresh(key,self.names)
                if old in self.vaults:
                    self.vaults[key]=self.vaults.pop(old)
                    self.names[key]="vault"
                    del self.names[old]
                    self.retired.add(old)
                    self.own("transfer",key,source=old)
                    return
                if old not in self.vessels: self.fail("inherit requires a live vessel or Vault")
                self.names[key]=self.vessels[key]=self.vessels.pop(old)
                del self.names[old]
                self.retired.add(old)
                self.own("transfer",key,source=old)
                return
            m=re.fullmatch(r"bury (\w+)",line)
            if m:
                key=m.group(1)
                if key in self.vaults:
                    del self.vaults[key],self.names[key]
                    self.retired.add(key)
                    self.own("release",key)
                    return
                if key not in self.vessels: self.fail("bury requires a live vessel or Vault")
                del self.vessels[key],self.names[key]
                self.retired.add(key)
                self.own("release",key)
                return
            self.fail("invalid vessel lifetime sentence")
        m=re.fullmatch(r"invoke (\w+)\.(\w+)(?: with (.+))?",line)
        event=re.fullmatch(r"send echo (\w+) to (\w+)(?: with (.+))?",line)
        if m or event:
            if event:
                pulse,key,args=event.groups()
                if pulse not in self.ir.echoes: self.fail("unknown echo")
            else:
                key,pulse,args=m.groups()
            record=self.ir.skeletons.get(self.names.get(key,""))
            if record is None or pulse not in record.pulses: self.fail("unknown pulse target")
            sig=record.pulses[pulse].signature
            if event and self.ir.echoes[pulse].types!=sig.types: self.fail("echo does not match receiving pulse")
            self.main.append(self.member(key,pulse)+"("+self.arguments(args,self.names,sig)+");")
            return
        m=re.fullmatch(r"skell carve (\w+)\.(\w+) = (.+)",line)
        if m:
            key,bone,expr=m.groups()
            record=self.records.get(self.names.get(key,""),{})
            if bone not in record: self.fail("unknown or retired skeleton bone")
            value,t=self.expression(expr,self.names)
            if t!=record[bone]: self.fail("bone type cannot change")
            self.main.append(self.member(key,bone)+" = "+value+";")
            return
        if line.startswith("skell raise "):
            self.fail("Codex 2 uses vessel NAME from SKELETON; ownership is explicit")
        if line=="seal":
            line="skell end"
        super().feed(line)

def analyze_soul(rows,target,relics=None,*,trace=False):
    from .relic import link
    rows, linked = link(rows,relics)
    if len(rows)>256:
        from . import SkellLangError
        raise SkellLangError("Codex supports at most 256 sentences")
    c=SoulCompiler(target,trace=trace)
    previous_unit=None
    for line_number,line in rows[1:]:
        unit=line_number.split(":",1)[0] if isinstance(line_number,str) else None
        if previous_unit is not None and unit!=previous_unit and (c.record or c.pulse or c.block or c.signature_block):
            c.fail("Crypt declaration crosses a file boundary; close it inside its own Crypt")
        previous_unit=unit
        c.line=line_number
        c.feed(line)
    if not c.ended or c.flow or c.attempts or c.record or c.pulse or c.block or c.signature_block or c.phantoms:
        c.fail("close all declarations and awaken the soul")
    replay=verify_lifetime(c.ownership.events)
    expected={k:OwnedType("vessel",v) for k,v in c.vessels.items()}
    expected.update({k:OwnedType("vault",v.kind,v.count) for k,v in c.vaults.items()})
    if replay.live!=expected or not replay.retired.issubset(c.retired) or replay.slots!=c.vault_budget:
        c.fail("internal ownership IR mismatch")
    return c,linked

def compile_soul(rows,target,relics=None):
    c,linked=analyze_soul(rows,target,relics)
    c.declarations.insert(0,"class CodexFracture extends Error {}" if c.web else "struct CodexFracture : std::runtime_error { using std::runtime_error::runtime_error; };")
    if c.vault_budget:
        if c.web:
            helper="function checked_vault_index(i,n) { if (!Number.isInteger(i) || i<0 || i>=n) throw new CodexFracture('Vault index'); return i; }"
        else:
            helper="inline std::size_t checked_vault_index(double i,std::size_t n) { if (!std::isfinite(i)||i<0||i>=static_cast<double>(n)||std::floor(i)!=i) throw CodexFracture(\"Vault index\"); return static_cast<std::size_t>(i); }"
        c.declarations.insert(1,helper)
    return render(c,2,quiet=c.ir.permission=="sealed",relics=linked,parallel=c.ir.parallel)

def manifest_soul(rows,target,relics=None):
    c,linked=analyze_soul(rows,target,relics)
    ir=c.ir
    def signatures(items):
        return {name:[{"name":a,"type":kind} for a,kind in sig.args] for name,sig in items.items()}
    return {"schema":"skelly-codex-soul-2","target":target,
            "soul":{"name":ir.name,"permission":ir.permission,"parallel":ir.parallel},
            "sigils":{name:signatures(sigs) for name,sigs in ir.sigils.items()},
            "echoes":signatures(ir.echoes),
            "skeletons":{name:{"bears":list(r.contracts),"bones":{k:t for k,(_,t) in r.bones.items()},
                            "pulses":signatures({k:p.signature for k,p in r.pulses.items()})}
                         for name,r in ir.skeletons.items()},
            "functions":{name:{"inputs":list(inputs),"result":result} for name,(inputs,result) in c.functions.items()},
            "relics":[{"name":name,"sha256":digest} for name,digest in linked],
            "phantoms":c.phantom_count,
            "vaults":{k:{"kind":v.kind,"count":v.count} for k,v in c.vault_manifest.items()},
            "vault_slot_budget":c.vault_budget}


"""Target-independent affine lifetime IR for Codex Soul objects.

Only top-level owned vessels and fixed Vaults are represented here. This is
not a general-purpose borrow checker or a branch-sensitive statement IR.
"""
from __future__ import annotations
from dataclasses import dataclass,asdict
from . import SkellLangError
from .codex import TYPES,symbol

@dataclass(frozen=True)
class OwnedType:
    kind:str
    element:str
    count:int=0

@dataclass(frozen=True)
class Lifetime:
    op:str
    name:str
    line:int|str
    source:str|None=None
    owned_type:OwnedType|None=None

class Ledger:
    def __init__(self):
        self.live={}
        self.retired=set()
        self.events=[]
        self.slots=0

    def apply(self,e):
        if not isinstance(e,Lifetime):raise SkellLangError("invalid lifetime operation")
        symbol(e.name)
        if e.op=="create":
            t=e.owned_type
            if e.source is not None or not isinstance(t,OwnedType) or e.name in self.live or e.name in self.retired:
                raise SkellLangError("invalid owned allocation")
            if t.kind=="vault":
                if t.element not in TYPES or type(t.count) is not int or not 1<=t.count<=256 or self.slots+t.count>4096:
                    raise SkellLangError("Vault slot budget or type invalid")
                self.slots+=t.count
            elif t.kind=="vessel":
                symbol(t.element)
                if type(t.count) is not int or t.count!=0:raise SkellLangError("invalid vessel type")
            else:raise SkellLangError("unknown owned type")
            self.live[e.name]=t
        elif e.op=="transfer":
            if e.owned_type is not None or e.source not in self.live or e.name in self.live or e.name in self.retired:
                raise SkellLangError("invalid ownership transfer")
            self.live[e.name]=self.live.pop(e.source)
            self.retired.add(e.source)
        elif e.op=="release":
            if e.source is not None or e.owned_type is not None or e.name not in self.live:
                raise SkellLangError("invalid ownership release")
            del self.live[e.name]
            self.retired.add(e.name)
        else:raise SkellLangError("unknown lifetime operation")
        self.events.append(e)

    def manifest(self):
        return {"schema":"skelly-ownership-ir-1","operations":[asdict(e) for e in self.events],
                "live_at_exit":{k:asdict(v) for k,v in self.live.items()},
                "retired":sorted(self.retired),"allocated_vault_slots":self.slots}

def verify(events):
    ledger=Ledger()
    for e in events:ledger.apply(e)
    return ledger

def lower(e,web):
    """Lower an already verified lifetime node into the selected backend."""
    name=symbol(e.name)
    if e.op=="create":
        t=e.owned_type
        if t.kind=="vault":
            if web:return ["let "+name+" = Array("+str(t.count)+").fill("+{"number":"0","truth":"false","text":'""'}[t.element]+");"]
            return ["auto "+name+" = std::make_unique<std::array<"+TYPES[t.element]+", "+str(t.count)+">>();"]
        if web:return ["let "+name+" = new "+symbol(t.element)+"();"]
        return ["auto "+name+" = std::make_unique<"+symbol(t.element)+">();"]
    if e.op=="transfer":
        old=symbol(e.source)
        return ["let "+name+" = "+old+";",old+" = null;"] if web else ["auto "+name+" = std::move("+old+");"]
    if e.op=="release":return [name+(" = null;" if web else ".reset();")]
    raise SkellLangError("unknown lifetime operation")

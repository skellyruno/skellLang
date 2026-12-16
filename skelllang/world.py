"""Portable reference rules for the proposed SkellWorld fictional power system.

Not a game engine, actual spiritual practice, or a production balance model.
"""
from __future__ import annotations
from dataclasses import dataclass, replace
from .skellenese import canon
from . import SkellLangError

def world():
    return canon()["world_bible"]

@dataclass(frozen=True)
class Cultivator:
    realm: int = 0
    step: int = 1
    marrow: int = 100
    resonance: int = 100
    anchor: int = 100

    def __post_init__(self):
        fields=(self.realm,self.step,self.marrow,self.resonance,self.anchor)
        if any(type(v) is not int for v in fields):
            raise SkellLangError("fictional character values must be integers")
        if not 0<=self.realm<7 or not 1<=self.step<=9 or any(not 0<=v<=100 for v in fields[2:]):
            raise SkellLangError("fictional character values out of bounds")

    @property
    def pulse(self):
        """R8 display name; retain legacy R7 field for compatibility."""
        return self.marrow

    @property
    def level(self):
        return self.realm*9+self.step

def ascend(state,mastery,trial_complete):
    """One step at a time; realm boundaries require an explicit completed trial."""
    if type(mastery) is not int or not 0<=mastery<=100 or type(trial_complete) is not bool:
        raise SkellLangError("invalid mastery or trial state")
    if mastery!=100 or state.level==63:
        raise SkellLangError("mastery not complete or maximum realm reached")
    if state.step<9:
        return replace(state,step=state.step+1)
    if not trial_complete:
        raise SkellLangError("realm trial required")
    return replace(state,realm=state.realm+1,step=1)

def spend_for_technique(state,technique_id,story_gate=False):
    """Check a draft art and reserve its cost; no actual gameplay effect."""
    if type(story_gate) is not bool:
        raise SkellLangError("invalid story gate")
    entry=next((x for x in world()["power"]["techniques"] if x["id"]==technique_id),None)
    if entry is None or state.realm<entry["min_realm"]:
        raise SkellLangError("technique unknown or not learned at this realm")
    if entry["id"] in ("veil-step","new-era") and not story_gate:
        raise SkellLangError("story prerequisite required")
    before=(state.marrow,state.resonance,state.anchor)
    cost=entry["cost"]
    if any(a<b for a,b in zip(before,cost)):
        raise SkellLangError("insufficient fictional resources")
    after=tuple(a-b for a,b in zip(before,cost))
    return replace(state,marrow=after[0],resonance=after[1],anchor=after[2])

def rest(state):
    """Draft safe recovery between encounters; never changes progression."""
    return replace(state,marrow=100,resonance=100,anchor=100)

@dataclass(frozen=True)
class Rescue:
    """A small reference state machine; no actual game or NPC persistence."""
    discovered: bool = False
    passage_open: bool = False
    consent: bool = False
    at_refuge: bool = False

    def __post_init__(self):
        if any(type(v) is not bool for v in (self.discovered,self.passage_open,self.consent,self.at_refuge)):
            raise SkellLangError("rescue state must use boolean flags")
        if (self.passage_open or self.consent) and not self.discovered:
            raise SkellLangError("discover the person first")
        if self.at_refuge and not (self.discovered and self.passage_open and self.consent):
            raise SkellLangError("refuge requires a safe route and consent")

def reach_refuge(state):
    """No involuntary transport or implicit faction membership."""
    if not (state.discovered and state.passage_open and state.consent):
        raise SkellLangError("discovery, a safe route and consent are required")
    return replace(state,at_refuge=True)

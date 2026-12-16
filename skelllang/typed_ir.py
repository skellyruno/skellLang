"""Immutable shared expression node used by Codex and Rune frontends."""
from __future__ import annotations
from dataclasses import dataclass

@dataclass(frozen=True)
class Expr:
    op: str
    kind: str
    args: tuple[Expr,...]=()
    value: float|bool|str|None=None


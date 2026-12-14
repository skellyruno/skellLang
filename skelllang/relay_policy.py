"""Host-owned, fail-closed admission rules for authenticated Relay requests.

An admission is not execution authority beyond the exact operation, shape and
budget configured by the owner. This module never executes tools or code.
Single-owner use, same lifecycle as the authenticated session.
"""
from dataclasses import dataclass
from .relay import RelayError, encode_message, _identifier

TYPES = {"integer": int, "text": str, "boolean": bool}


@dataclass(frozen=True)
class Field:
    name: str
    kind: str
    minimum: int = 0
    maximum: int = 0

    def __post_init__(self):
        _identifier(self.name)
        if type(self.kind) is not str or self.kind not in TYPES:
            raise RelayError("Invalid admission schema")
        if (type(self.minimum) is not int or type(self.maximum) is not int
                or self.minimum > self.maximum):
            raise RelayError("Invalid admission bounds")
        if self.kind == "text" and not 0 <= self.minimum <= self.maximum <= 8192:
            raise RelayError("Invalid text bounds")

    def accepts(self, value):
        if type(value) is not TYPES[self.kind]:
            return False
        if self.kind == "boolean":
            return True
        measured = len(value.encode("utf-8")) if self.kind == "text" else value
        return self.minimum <= measured <= self.maximum


@dataclass(frozen=True)
class Rule:
    operation: str
    fields: tuple[Field, ...]
    limit: int

    def __post_init__(self):
        _identifier(self.operation)
        if (type(self.fields) is not tuple or len(self.fields) > 32
                or any(type(f) is not Field for f in self.fields)
                or len({f.name for f in self.fields}) != len(self.fields)
                or type(self.limit) is not int or not 1 <= self.limit <= 10000):
            raise RelayError("Invalid admission rule")


class Admission:
    def __init__(self, rules: tuple[Rule, ...], *, total_limit: int):
        if (type(rules) is not tuple or len(rules) > 64
                or any(type(r) is not Rule for r in rules)
                or len({r.operation for r in rules}) != len(rules)
                or type(total_limit) is not int or not 1 <= total_limit <= 10000):
            raise RelayError("Invalid admission policy")
        self._rules = {r.operation: r for r in rules}
        self._remaining = {r.operation: r.limit for r in rules}
        self._total = total_limit
        self._seen = set()

    def admit(self, message: dict) -> dict:
        encode_message(message)
        if message["kind"] != "request" or self._total == 0:
            raise RelayError("Relay request denied")
        op, mid = message["operation"], message["id"]
        rule = self._rules.get(op)
        payload = message["payload"]
        if (rule is None or self._remaining[op] == 0 or mid in self._seen
                or set(payload) != {f.name for f in rule.fields}
                or any(not f.accepts(payload[f.name]) for f in rule.fields)):
            raise RelayError("Relay request denied")
        # Only primitive values are admitted; copy before returning to host.
        accepted = dict(payload)
        self._seen.add(mid)
        self._remaining[op] -= 1
        self._total -= 1
        return accepted

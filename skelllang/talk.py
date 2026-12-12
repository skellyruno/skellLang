"""Skelly Talk: a small readable front end for the native control compilers."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
from decimal import Decimal
from pathlib import Path
import re
import shlex

from . import SkellLangError
from . import native_controls as native, legacy_controls as legacy

HEADER = ["skelly", "talk", "1"]
CHOICE = re.compile(r"[A-Za-z0-9 #%/().+_-]{1,80}")


@dataclass(frozen=True)
class Program:
    target: str
    lowered: str
    choices: dict[str, tuple[str, ...]]
    physical_steps: dict[str, str]


def read_talk(source: str) -> Program:
    """Lower a strict, line-based sentence grammar; never execute source text."""
    if len(source.encode("utf-8")) > 32768:
        raise SkellLangError("Skelly Talk source exceeds 32 KiB")
    lines = []
    for n, line in enumerate(source.splitlines(), 1):
        try:
            tokens = shlex.split(line, comments=True)
        except ValueError as exc:
            raise SkellLangError(f"line {n}: unclosed or malformed quote") from exc
        if tokens:
            lines.append((n, tokens))
    if not lines or lines[0][1][:3] != HEADER or len(lines[0][1]) != 4:
        raise SkellLangError("start with 'skelly talk 1 native' or 'skelly talk 1 legacy'")
    target = lines[0][1][3]
    if target not in ("native", "legacy"):
        raise SkellLangError("talk target must be native or legacy")
    if not 2 <= len(lines) <= 129:
        raise SkellLangError("expected 1 to 128 controls")
    rows = ["skell-native 2" if target == "native" else "skell-legacy-controls 1"]
    choices: dict[str, tuple[str, ...]] = {}
    physical_steps: dict[str, str] = {}
    used = set()
    for n, tokens in lines[1:]:
        def fail(msg: str):
            raise SkellLangError(f"line {n}: {msg}")
        # Every sentence starts with a kind, permanent key and display name.
        if len(tokens) < 8 or tokens[2] != "as":
            fail('start with dial, sweep, switch, meter or choose KEY as "Label"')
        kind, key, _, title, *rest = tokens
        if kind not in ("dial", "sweep", "switch", "meter", "choose"):
            fail("unknown control kind")
        if key in used:
            fail("duplicate permanent key")
        used.add(key)
        def take(word: str) -> str:
            if len(rest) < 2 or rest[0] != word:
                fail(f"expected '{word}' followed by a value")
            rest.pop(0)
            return rest.pop(0)
        unit, flags, skew, steps, interval, centre = "", "automate", "1", "0", "0", "0"
        mapping = "linear"
        if kind == "switch":
            low, high, steps, interval, mapping = "0", "1", "1", "1", "toggle"
            start = take("wake")
            if start not in ("on", "off"):
                fail("switch wakes on or off")
            initial = "1" if start == "on" else "0"
        elif kind == "choose":
            if target != "native":
                fail("choose currently requires the native target")
            selected = take("wake")
            low, high, initial = "0", "", ""
        else:
            low, high, initial = take("from"), take("to"), take("wake")
        ident = take("seal")
        clauses: dict[str, str] = {}
        while rest:
            option = rest.pop(0)
            if option in clauses:
                fail(f"repeated '{option}' clause")
            if option == "options":
                if kind != "choose":
                    fail("options belongs only to choose")
                labels = tuple(rest)
                rest.clear()
                if not 2 <= len(labels) <= 128 or len(set(labels)) != len(labels):
                    fail("choose needs 2 to 128 distinct options")
                if not all(CHOICE.fullmatch(label) for label in labels):
                    fail("unsupported option label")
                if selected not in labels:
                    fail("wake must name one of the options")
                choices[key] = labels
                high, steps, initial = str(len(labels)-1), str(len(labels)-1), str(labels.index(selected))
                clauses[option] = ""
                continue
            if option not in ("unit", "bend", "steps", "snap", "center", "host") or not rest:
                fail(f"unknown or incomplete clause '{option}'")
            clauses[option] = rest.pop(0)
        if kind == "choose" and "options" not in clauses:
            fail("choose requires options, placed last")
        allowed = {"unit"} if kind == "choose" else {"unit", "host"} if kind == "switch" else {"unit"}
        if kind in ("dial", "meter") and target == "native":
            allowed |= {"bend", "steps"}
        if kind == "dial" and target == "native":
            allowed |= {"snap"}
        if kind == "dial" and target == "legacy":
            allowed |= {"snap", "center"}
        if set(clauses) - allowed - {"options"}:
            fail("clause not supported for this control and target")
        unit = clauses.get("unit", "")
        if "host" in clauses:
            if clauses["host"] != "bypass":
                fail("host clause must be 'host bypass'")
            flags = "bypass"
        if kind == "meter":
            if target != "native":
                fail("meter currently requires the native target")
            flags = "readonly"
        if kind == "sweep":
            if target != "legacy":
                fail("exponential sweep requires the legacy target")
            mapping = "frequency"
        if target == "native":
            skew = clauses.get("bend", "1")
            steps = clauses.get("steps", steps)
            if kind == "meter" and steps != "0":
                fail("meter must be continuous")
            if "snap" in clauses:
                interval = clauses["snap"]
                if steps != "0" or not all(native.NUMBER.fullmatch(x) for x in (low, high, initial, interval)):
                    fail("snap is a physical interval and cannot be combined with host steps")
                lo, hi, start, delta = map(Decimal, (low, high, initial, interval))
                if delta <= 0 or hi <= lo or (hi-lo) % delta or (start-lo) % delta:
                    fail("snap requires positive interval and an on-grid range and default")
                physical_steps[key] = format(delta, "f")
            row = ["parameter", key, ident, title, low, high, initial, skew, steps, unit, flags]
        else:
            if kind == "dial":
                if "snap" not in clauses:
                    fail("legacy dial requires 'snap' physical interval")
                interval = clauses["snap"]
                if "center" in clauses:
                    mapping, centre = "skewed", clauses["center"]
            row = ["parameter", key, ident, title, unit, low, high, interval, initial, centre, mapping, steps, flags]
        # The existing backend validates numeric bounds and safe label characters.
        # Validate each row at its real source line to give useful diagnostics.
        encoded = shlex.join(row)
        try:
            (native.parse_controls if target == "native" else legacy.parse_legacy)(rows[0] + "\n" + encoded)
        except SkellLangError as exc:
            fail(str(exc).split(": ", 1)[-1])
        rows.append(encoded)
    lowered = "\n".join(rows) + "\n"
    (native.parse_controls if target == "native" else legacy.parse_legacy)(lowered)
    return Program(target, lowered, choices, physical_steps)


def compile_talk(source: str) -> str:
    p = read_talk(source)
    if p.target == "legacy":
        return legacy.compile_legacy(p.lowered)
    result = native.compile_controls(p.lowered)
    for key, labels in p.choices.items():
        items = ", ".join('u"' + label + '"' for label in labels)
        result += f"inline constexpr const char16_t* choices_{key}[]{{{items}}};\n"
    for key, interval in p.physical_steps.items():
        literal = interval if "." in interval else interval + ".0"
        result += f"inline constexpr float snap_{key} = {literal}f;\n"
    return result


def compatibility_errors(previous: str, current: str) -> list[str]:
    p = read_talk(current)
    if previous.lstrip().startswith("skelly talk"):
        old = read_talk(previous)
        if old.target != p.target:
            return ["changed compiler target"]
        old_source, old_choices, old_steps = old.lowered, old.choices, old.physical_steps
    else:
        old_source, old_choices, old_steps = previous, {}, {}
    check = native.compatibility_errors if p.target == "native" else legacy.compatibility_errors
    errors = check(old_source, p.lowered)
    if p.target == "native":
        _, before = native.parse_controls(old_source)
        _, after = native.parse_controls(p.lowered)
        for a, b in zip(before, after):
            if a.key == b.key and a.units != b.units:
                errors.append(f"{a.key}: changed units")
    for key, labels in old_choices.items():
        if p.choices.get(key) != labels:
            errors.append(f"{key}: changed choice labels or order")
    for key, interval in old_steps.items():
        if key not in p.physical_steps or Decimal(p.physical_steps[key]) != Decimal(interval):
            errors.append(f"{key}: changed physical snap interval")
    if previous.lstrip().startswith("skelly talk") and p.target == "native":
        existing = {c.key for c in native.parse_controls(old_source)[1]}
        for key in p.physical_steps.keys() - old_steps.keys():
            if key in existing:
                errors.append(f"{key}: added physical snap interval")
        for key in p.choices.keys() - old_choices.keys():
            if key in existing:
                errors.append(f"{key}: added choice labels to existing control")
    return errors


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("output", type=Path, nargs="?")
    p.add_argument("--check", action="store_true")
    p.add_argument("--against", type=Path)
    p.add_argument("--lower", action="store_true", help="Emit the existing canonical declaration syntax")
    args = p.parse_args()
    try:
        source = native.read_source(args.source)
        program = read_talk(source)
        if args.against:
            errors = compatibility_errors(native.read_source(args.against), source)
            if errors:
                raise SkellLangError("; ".join(errors))
        if args.lower and (program.choices or program.physical_steps):
            raise SkellLangError("lowering would discard choices or physical snap intervals; use full C++ export")
        result = program.lowered if args.lower else compile_talk(source)
        if not args.check:
            if args.output is None:
                raise SkellLangError("output required unless --check")
            with args.output.open("x", encoding="utf-8", newline="\n") as stream:
                stream.write(result)
    except (OSError, UnicodeError, SkellLangError) as exc:
        p.exit(1, f"Skelly Talk: {exc}\n")


if __name__ == "__main__":
    main()

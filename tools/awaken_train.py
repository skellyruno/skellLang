"""Offline, opt-in Awaken research loop for synthetic exact polynomial workloads.

Only generated programs and public random inputs are executed. No collection
of user source, no network, no changes to compiler code, no trust in timings
for correctness. Resume from a bounded JSON corpus on subsequent invocations.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import random
import subprocess
import tempfile

CAP = 512
MASK = (1 << 64) - 1
NAMES = "abcd"


def key(terms):
    return hashlib.sha256(json.dumps(terms, separators=(",", ":")).encode()).hexdigest()


def valid(terms):
    return (isinstance(terms, list) and 2 <= len(terms) <= 8 and
            all(isinstance(t, list) and 2 <= len(t) <= 4 and
                type(t[0]) is int and t[0] in (-1, 1) and
                all(type(v) is int and 0 <= v < 4 for v in t[1:]) for t in terms))


def expression(terms):
    if not valid(terms):
        raise ValueError("invalid synthetic polynomial")
    return "".join(("-" if t[0] == -1 else "+" if i else "") +
                   "(" + "*".join(NAMES[v] for v in t[1:]) + ")"
                   for i, t in enumerate(terms))


def oracle(terms, values):
    return sum(t[0] * math.prod(values[v] for v in t[1:]) for t in terms) & MASK


def nodes(terms):
    return sum(2 * (len(t)-1)-1 for t in terms) + len(terms)-1 + (terms[0][0] == -1)


def difficulty(record):
    # Prioritize missed optimization, then larger expressions. Runtime
    # measurements are noisy: only use them as a tertiary research signal.
    return (record["removed"] / nodes(record["terms"]), -nodes(record["terms"]),
            record["raw_ms"] / max(record["optimized_ms"], 1e-12), key(record["terms"]))


def fresh(rng):
    return [[rng.choice((-1, 1)), *[rng.randrange(4) for _ in range(rng.randint(1, 3))]]
            for _ in range(rng.randint(3, 7))]


def mutate(terms, rng):
    out = [t[:] for t in terms]
    at = rng.randrange(len(out))
    action = rng.randrange(4)
    if action == 0:
        out[at][0] *= -1
    elif action == 1:
        out[at][rng.randrange(1, len(out[at]))] = rng.randrange(4)
    elif action == 2 and len(out) < 8:
        out.append(out[at][:])
        out[-1][0] *= -1
    else:
        out[at] = [rng.choice((-1, 1)), *[rng.randrange(4) for _ in range(rng.randint(1, 3))]]
    return out


def discover(records, budget, seed, generation):
    rng = random.Random(seed + generation * 1000003)
    seen = {key(r["terms"]) for r in records}
    parents = sorted(records, key=difficulty)[:min(32, len(records))]
    result = []
    for _ in range(budget * 40):
        if len(result) == budget:
            break
        parent = None
        if parents and len(result) % 3 != 0:
            parent = rng.choice(parents)
            terms = mutate(parent["terms"], rng)
        else:
            terms = fresh(rng)
        digest = key(terms)
        if digest in seen:
            continue
        seen.add(digest)
        result.append({"terms": terms, "parent": key(parent["terms"]) if parent else None})
    if len(result) != budget:
        raise RuntimeError("synthetic search exhausted")
    return result


def load(path):
    if not path.exists():
        return {"version": 1, "generation": 0, "records": []}
    if path.stat().st_size > 2_000_000:
        raise ValueError("corpus file exceeds budget")
    value = json.loads(path.read_text(encoding="utf-8"))
    if (not isinstance(value, dict) or value.get("version") != 1 or
        type(value.get("generation")) is not int or not 0 <= value["generation"] <= 1000000 or
        not isinstance(value.get("records"), list) or len(value["records"]) > CAP):
        raise ValueError("invalid corpus")
    for r in value["records"]:
        if (not isinstance(r, dict) or not valid(r.get("terms")) or
            type(r.get("removed")) is not int or not 0 <= r["removed"] <= nodes(r["terms"]) or
            any(type(r.get(k)) not in (float, int) or not math.isfinite(r[k]) or r[k] <= 0
                for k in ("raw_ms", "optimized_ms"))):
            raise ValueError("invalid corpus record")
    return value


def save(path, state):
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent,
                                         prefix=".awaken-", delete=False) as f:
            temp = Path(f.name)
            json.dump(state, f, indent=2, allow_nan=False)
            f.write("\n")
        os.replace(temp, path)
    finally:
        if temp is not None and temp.exists():
            temp.unlink()


def execute(compiler, runner, batch, seed):
    rng = random.Random(seed)
    with tempfile.TemporaryDirectory(prefix="awaken-train-") as directory:
        p = Path(directory)
        source = p / "generated.skell"
        raw, opt = p / "raw.wasm", p / "opt.wasm"
        payload = []
        lines = ["skelly rune 2"]
        for i, candidate in enumerate(batch):
            name = "candidate" + str(i)
            terms = candidate["terms"]
            lines.extend([f"skell recipe {name} with a as u64, b as u64, c as u64, d as u64 yields u64",
                          "skell return " + expression(terms), "skell end"])
            vectors = [[0, 0, 0, 0], [MASK] * 4, [1, 2, 3, 4]]
            vectors.extend([[rng.getrandbits(64) for _ in range(4)] for _ in range(125)])
            payload.append({"name": name, "vectors": [[str(x) for x in v] for v in vectors],
                            "expected": [str(oracle(terms, v)) for v in vectors]})
        lines += ["reveal candidate" + str(i) for i in range(len(batch))] + ["awaken"]
        source.write_text("\n".join(lines) + "\n", encoding="ascii")
        for dest, flags in ((raw, ["--no-opt"]), (opt, [])):
            subprocess.run([str(compiler), "compile", str(source), str(dest), *flags],
                           check=True, timeout=30, capture_output=True)
        inspected = json.loads(subprocess.check_output([str(compiler), "inspect", str(source)],
                                                       timeout=30))
        data = p / "vectors.json"
        data.write_text(json.dumps(payload), encoding="ascii")
        measured = json.loads(subprocess.check_output(
            ["node", str(runner), str(raw), str(opt), str(data)], timeout=60))
        if len(measured) != len(batch):
            raise RuntimeError("incomplete benchmark")
        proof = {r["signature"].split()[0]: r["proof"] for r in inspected["recipes"]}
        records = []
        for i, candidate in enumerate(batch):
            name = "candidate" + str(i)
            if measured[i]["name"] != name:
                raise RuntimeError("incorrect benchmark identity")
            result = {**candidate, **measured[i], "removed": proof[name]["symbolic_nodes_removed"],
                      "verified_candidates": proof[name]["symbolic_verified_candidates"]}
            if (not 0 <= result["removed"] <= nodes(candidate["terms"]) or
                any(not math.isfinite(result[k]) or result[k] <= 0 for k in ("raw_ms", "optimized_ms"))):
                raise RuntimeError("invalid measurement")
            records.append(result)
        return records


def self_test():
    initial = discover([], 16, 7, 0)
    assert initial == discover([], 16, 7, 0)
    assert len({key(x["terms"]) for x in initial}) == 16
    # Synthetic scores test the selection policy, not compiler performance.
    records = [{**x, "removed": i % 2, "raw_ms": 1.0, "optimized_ms": 1.0}
               for i, x in enumerate(initial)]
    follow = discover(records, 16, 7, 1)
    assert sum(x["parent"] is not None for x in follow) == 10
    assert not ({key(x["terms"]) for x in initial} & {key(x["terms"]) for x in follow})
    assert all(valid(x["terms"]) for x in follow)
    assert oracle([[1, 0, 1], [-1, 1, 0]], [MASK, 5, 2, 3]) == 0
    with tempfile.TemporaryDirectory() as d:
        path = Path(d) / "state.json"
        value = {"version": 1, "generation": 1, "records": records}
        save(path, value)
        assert load(path) == value
        path.write_text('{"version":1,"generation":1,"records":[{"terms":[[1,99]]}]}')
        try:
            load(path)
        except ValueError:
            pass
        else:
            raise AssertionError("invalid corpus accepted")
    print("PASS: deterministic discovery, mutation, deduplication, oracle, persistent corpus and validation")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=Path)
    parser.add_argument("--state", type=Path)
    parser.add_argument("--budget", type=int, default=32)
    parser.add_argument("--seed", type=int, default=43)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    if not args.compiler or not args.state or not 1 <= args.budget <= 128:
        parser.error("provide --compiler, --state and budget 1..128")
    compiler = args.compiler.resolve(strict=True)
    runner = Path(__file__).resolve().with_name("awaken_train.mjs")
    state = load(args.state)
    generation = state["generation"]
    if generation >= 1000000:
        raise ValueError("generation budget")
    candidates = discover(state["records"], args.budget, args.seed, generation)
    fingerprint = hashlib.sha256(compiler.read_bytes()).hexdigest()
    engine = subprocess.check_output(["node", "--version"], text=True, timeout=10).strip()
    new = []
    for start in range(0, len(candidates), 8):
        batch = candidates[start:start + 8]
        records = execute(compiler, runner, batch, args.seed + generation * 1000003 + start)
        for r in records:
            r.update(generation=generation, compiler_sha256=fingerprint,
                     machine=platform.machine(), engine=engine, oracle_cases=128)
        new.extend(records)
    # Retain hard cases and the most recent generation, not an unbounded log.
    old = sorted(state["records"], key=difficulty)
    state = {"version": 1, "generation": generation + 1,
             "records": old[:CAP-len(new)] + new}
    save(args.state, state)
    print(f"Awaken generation {generation+1}: {len(new)} verified synthetic programs, "
          f"{len(new)*128} independent oracle cases per mode, "
          f"{sum(r['parent'] is not None for r in new)} feedback-derived candidates, "
          f"{len(state['records'])} retained records")


if __name__ == "__main__":
    main()

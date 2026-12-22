"""Differential check of every Codex rune.* numeric function on C++ and JS."""
import itertools
import math
import os
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from skelllang import SkellLangError
from skelllang.codex import compile_codex
from skelllang.codex_expr import LIBRARY


def finite(x):
    if not math.isfinite(x):
        raise ValueError
    return x


def clamp(x, lo, hi):
    if lo > hi:
        raise ValueError
    return lo if x < lo else hi if x > hi else x


def rounded(x, fn):
    return math.copysign(float(fn(x)), x)


ORACLE = {
    "abs": (1, abs),
    "root": (1, math.sqrt),
    "ceil": (1, lambda x: rounded(x, math.ceil)),
    "floor": (1, lambda x: rounded(x, math.floor)),
    "min": (2, lambda x, y: min(y, x)),
    "max": (2, lambda x, y: max(y, x)),
    "clamp": (3, clamp),
    "lerp": (3, lambda a, b, t: finite(a + finite(finite(b-a) * t))),
}


def vectors():
    rng = random.Random(381)
    edge = [-sys.float_info.max, -1., -.25, -5e-324, -0., 0., 5e-324, .5, 1., sys.float_info.max]
    for name, (arity, fn) in ORACLE.items():
        randoms = (tuple(rng.uniform(-500, 500) for _ in range(arity)) for _ in range(128))
        for args in itertools.chain(itertools.product(edge, repeat=arity), randoms):
            try:
                expected = struct.pack('>d', fn(*args)).hex()
            except ValueError:
                expected = "trap"
            yield name + " " + " ".join(map(repr, args)), expected


def source(expr):
    return "skelly codex 2\nsoul library permits console\n    skell print " + expr + "\nawaken\n"


def frontend(target):
    for name, count in LIBRARY.items():
        args = ["1"] * count
        def compile_args(values):
            return compile_codex(source(f"rune.{name}({','.join(values)})"), target)
        if "lib_" + name + "(" not in compile_args(args).split("awaken(" if target == "web" else "int run()")[-1]:
            raise AssertionError((target, name))
        for bad in [args[:-1], args+["1"]] + [args[:i]+[kind]+args[i+1:]
                                               for kind in ("true", '"text"') for i in range(count)]:
            try:
                compile_args(bad)
            except SkellLangError:
                continue
            raise AssertionError((target, name, bad))


def check():
    if LIBRARY != {key: value[0] for key, value in ORACLE.items()}:
        raise AssertionError("Library contract changed. Supply independent reference cases.")
    cases = list(vectors())
    inputs = "\n".join(row for row, _ in cases) + "\n"
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        for target in ("cpp", "web"):
            frontend(target)
            program = compile_codex(source("rune.abs(-1)"), target)
            if target == "web":
                path = tmp / "check.mjs"
                path.write_text(program + r"""
import {readFileSync} from 'node:fs';
const buf = Buffer.alloc(8);
for (const row of readFileSync(0,'utf8').trim().split(/\r?\n/)) {
    const [name,...args] = row.split(' ');
    try {
        buf.writeDoubleBE(rt['lib_'+name](...args.map(Number)));
        console.log(buf.toString('hex'));
    } catch (e) { console.log('trap'); }
}
""", encoding="utf8")
                command = ["node", path]
            else:
                path = tmp / "check.cpp"
                dispatch = []
                for name, arity in LIBRARY.items():
                    args = ",".join(f"v[{i}]" for i in range(arity))
                    dispatch.append(f'if(name=="{name}") result=rt::lib_{name}({args});')
                path.write_text(program.split("int main()")[0] + r"""
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <iomanip>
int main(){
    std::string line;
    while(std::getline(std::cin,line)){
        std::istringstream row(line);
        std::string name, token;
        row >> name;
        double v[3]={}, result=0;
        for(int i=0;i<3 && row>>token;++i)v[i]=std::strtod(token.c_str(),nullptr);
        try {
""" + "\n".join(dispatch) + r"""
            std::uint64_t bits;
            std::memcpy(&bits,&result,8);
            std::cout << std::hex << std::setw(16) << std::setfill('0') << bits << '\n';
        } catch(const std::runtime_error&){ std::cout << "trap\n"; }
    }
}
""", encoding="utf8")
                flags = (["cl", "/nologo", "/std:c++17", "/O2", "/fp:strict", "/EHsc", path]
                         if os.name == "nt" else ["c++", "-std=c++17", "-O2", "-ffp-contract=off", path, "-o", "check"])
                subprocess.run(flags, cwd=tmp, check=True, timeout=120)
                command = [tmp / ("check.exe" if os.name == "nt" else "check")]
            got = subprocess.check_output(command, input=inputs, text=True, timeout=60).splitlines()
            if len(got) != len(cases):
                raise AssertionError((target, len(got), len(cases)))
            for actual, (row, expected) in zip(got, cases):
                if actual != expected:
                    raise AssertionError((target, row, actual, expected))
            print(target, len(cases), "numeric results and traps passed")


if __name__ == "__main__":
    check()

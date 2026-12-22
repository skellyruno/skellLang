"""Use the Codex numeric contract for standalone Rune 2, raw and optimized."""
import ctypes
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

from check_numeric_library import LIBRARY, ORACLE, ROOT, vectors
from orbit_cases import native


def wrappers():
    rows = ["skelly rune 2"]
    for name, count in LIBRARY.items():
        args = list("xyz"[:count])
        decl = ", ".join(x+" as number" for x in args)
        fn = name if name in ("abs", "root", "ceil", "floor") else "rune_"+name
        rows.extend([f"skell recipe test_{name} with {decl} yields number",
                     f"skell return {fn}({', '.join(args)})", "skell end"])
    rows.extend("reveal test_"+key for key in LIBRARY)
    return "\n".join(rows+["awaken", ""])


JS = r"""
const fs=require("node:fs");
const f=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(process.argv[1]))).exports;
const buf=Buffer.alloc(8);
for(const row of fs.readFileSync(0,"utf8").trim().split(/\r?\n/)){
  const [name,...args]=row.split(" ");
  try{
    buf.writeDoubleBE(f["test_"+name](...args.map(Number)));
    console.log(buf.toString("hex"));
  }catch(e){
    if(!(e instanceof WebAssembly.RuntimeError))throw e;
    console.log("trap");
  }
}
"""


def check_windows_traps(ll, cases):
    obj = ll.with_suffix(".obj")
    native(ll, obj)
    exe = ll.with_suffix(".exe")
    subprocess.run(["cl", "/nologo", "/std:c++17", "/O2", "/EHsc", "/fp:strict",
                    ROOT/"tests/native/numeric_traps.cpp", obj, "/Fe:"+str(exe)],
                   cwd=ll.parent, check=True, timeout=120)
    faults = [row for row, result in cases if result=="trap"]
    subprocess.run([exe], input="\n".join(faults)+"\n", text=True, check=True, timeout=60)
    print(ll.stem, len(faults), "native traps passed")


def check(compiler, include_native):
    cases = list(vectors())
    for name in ("floor", "ceil"):
        for x in ("-4503599627370496", "4503599627370496", "-1.5", "0.9999999999999999"):
            cases.append((name+" "+x, struct.pack(">d", ORACLE[name][1](float(x))).hex()))
    with TemporaryDirectory() as folder:
        tmp = Path(folder)
        source = tmp/"library.skell"
        source.write_text(wrappers(), encoding="ascii")
        for mode in ("raw", "optimized"):
            flags = (["--no-opt"] if mode=="raw" else []) + ["--module", ROOT/"stdlib/numeric.skell"]
            wasm = tmp/(mode+".wasm")
            subprocess.run([compiler, "compile", source, wasm, *flags], check=True, timeout=30)
            output = subprocess.check_output(["node", "-e", JS, wasm],
                       input="\n".join(row for row, _ in cases), text=True, timeout=60).splitlines()
            if len(output)!=len(cases):
                raise AssertionError("Incomplete Wasm output")
            for (row, expected), actual in zip(cases, output):
                if expected!=actual:
                    raise AssertionError((row, expected, actual))
            print(mode, len(cases), "Wasm results and traps passed")
            if not include_native:
                continue
            ll = tmp/(mode+".ll")
            subprocess.run([compiler, "compile", source, ll, *flags], check=True, timeout=30)
            engine = native(ll)
            functions = {}
            for name, arity in LIBRARY.items():
                addr = engine.get_function_address("sk_test_"+name)
                if not addr:
                    raise AssertionError(name)
                double = ctypes.c_double
                functions[name] = ctypes.CFUNCTYPE(double, *([double]*arity))(addr)
            count = 0
            for row, expected in cases:
                if expected=="trap":
                    continue  # Native traps terminate the process.
                name, *args = row.split()
                result = functions[name](*map(float, args))
                actual = struct.pack(">d", result).hex()
                if actual!=expected:
                    raise AssertionError((row, expected, actual))
                count += 1
            print(mode, count, "native finite results passed")
            if "--windows-traps" in sys.argv:
                check_windows_traps(ll, cases)


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve(), "--native" in sys.argv or "--windows-traps" in sys.argv)

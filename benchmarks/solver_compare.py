"""Compare two standalone compilers using one local LLVM JIT (optional llvmlite)."""
import ctypes
from pathlib import Path
import random
import statistics
import struct
import subprocess
import sys
import tempfile
import time

import llvmlite.binding as llvm

# Keep the timer outside the native loop. Vary both RHS and probe.
HARNESS = """
define double @bench(i32 %n) {
entry:
 br label %loop
loop:
 %i = phi i32 [0,%entry], [%next,%loop]
 %sum = phi double [0.0,%entry], [%acc,%loop]
 %a = urem i32 %i, 13
 %b = urem i32 %i, 31
 %x = add i32 %a, 1
 %y = add i32 %b, 1
 %l = uitofp i32 %x to double
 %p = uitofp i32 %y to double
 %v = call double @sk_screened(double 4.8e+01,double %l,double %p)
 %acc = fadd double %sum,%v
 %next = add i32 %i,1
 %done = icmp eq i32 %next,%n
 br i1 %done,label %exit,label %loop
exit:
 ret double %acc
}
"""


def build(compiler, dest):
    source = Path(__file__).resolve().parents[1] / "examples/collections/solvers.skell"
    subprocess.run([compiler, "compile", source, dest], check=True, timeout=60)
    target = llvm.Target.from_default_triple().create_target_machine(opt=3)
    module = llvm.parse_assembly(dest.read_text() + HARNESS)
    module.triple = llvm.get_default_triple()
    module.data_layout = str(target.target_data)
    module.verify()
    builder = llvm.create_pass_builder(target, llvm.PipelineTuningOptions(speed_level=3))
    builder.getModulePassManager().run(module, builder)
    module.verify()
    print(compiler, "vector fadd instructions", str(module).count("fadd <"))
    engine = llvm.create_mcjit_compiler(module, target)
    engine.finalize_object()
    number = ctypes.c_double
    run = ctypes.CFUNCTYPE(number, ctypes.c_int)(engine.get_function_address("bench"))
    solve = ctypes.CFUNCTYPE(number, number, number, number)(engine.get_function_address("sk_screened"))
    return engine, run, solve


def main(previous, current):
    llvm.initialize_native_target()
    llvm.initialize_native_asmprinter()
    with tempfile.TemporaryDirectory() as tmp:
        builds = [build(exe, Path(tmp) / f"{i}.ll") for i, exe in enumerate((previous, current))]
        rng = random.Random(2026)
        for _ in range(2048):
            load = rng.uniform(-1, 1) * 2.0 ** rng.randrange(-1022, 1010)
            args = rng.randrange(49), load, rng.randrange(33)
            a, b = (struct.pack("d", solve(*args)) for _, _, solve in builds)
            if a != b:
                raise ValueError(f"solver disagreement at {args}")
        samples = [[], []]
        for trial in range(12):
            sums = []
            for index in (trial % 2, 1 - trial % 2):
                run = builds[index][1]
                start = time.perf_counter_ns()
                sums.append(run(2000))
                samples[index].append((time.perf_counter_ns() - start) / 2_000_000)
            if sums[0] != sums[1]:
                raise ValueError("benchmark checksum mismatch")
        old, new = (statistics.median(values[3:]) for values in samples)
        print(f"2048 matches, previous {old:.4f} current {new:.4f} us/call, {old/new:.2f}x")


if __name__ == "__main__":
    main(*sys.argv[1:])

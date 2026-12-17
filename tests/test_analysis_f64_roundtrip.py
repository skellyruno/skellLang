"""Owned scalar numerical fixture: machine code -> Rune -> native parity.

Full native qualification runs when the compiler, Clang and binutils are available.
"""
import ctypes
import platform
import random
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path
from skelllang.analysis_f64_lift import lift
from skelllang.rune import compile_rune


@unittest.skipUnless(platform.system()=='Linux' and platform.machine()=='x86_64' and shutil.which('clang') and shutil.which('objcopy'),'requires Linux x86-64 Clang/binutils')
class RecompileTests(unittest.TestCase):
    def test_owned_roundtrip(self):
        rng=random.Random(13)
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)
            src=p/'owned.c'
            src.write_text('double owned(double a,double b,double c){return a+(b-a)*c;}\n')
            obj,raw,original,ir,recompiled=[p/s for s in ('owned.o','owned.bin','original.so','recovered.ll','recovered.so')]
            def run(*args):
                subprocess.run(args,check=True,capture_output=True,timeout=30)
            run('clang','-O2','-ffp-contract=off','-c',str(src),'-o',str(obj))
            run('objcopy','-O','binary','--only-section=.text',str(obj),str(raw))
            run('clang','-O2','-ffp-contract=off','-shared','-fPIC',str(src),'-o',str(original))
            kernel=lift(raw.read_bytes(),3)
            ir.write_bytes(compile_rune(kernel.rune_source(),'kernel-llvm-f64'))
            run('clang','-O2','-shared','-fPIC',str(ir),'-o',str(recompiled))
            libraries=[ctypes.CDLL(str(v)) for v in (original,recompiled)]
            funcs=[libraries[0].owned,libraries[1].sk_recovered]
            for fn in funcs:
                fn.argtypes=[ctypes.c_double]*3
                fn.restype=ctypes.c_double
            for values in [tuple(rng.uniform(-2,2) for _ in range(3)) for _ in range(1024)]+[(-0.,0.,-0.),(0.,-0.,1.)]:
                expected=struct.pack('d',funcs[0](*values))
                self.assertEqual(struct.pack('d',kernel.evaluate(*values)),expected)
                self.assertEqual(struct.pack('d',funcs[1](*values)),expected)

if __name__=='__main__': unittest.main()

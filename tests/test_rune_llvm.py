import ctypes
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.rune import compile_rune

SOURCE = """skelly rune 1
skell function difference with a as number, b as number yields number
skell return a - b
skell end
skell function advance with state as number, target as number, coefficient as number yields number
skell let delta = difference(target, state)
skell return state + delta * coefficient
skell end
reveal advance
awaken
"""


class LLVMTests(unittest.TestCase):
    def test_ordered_ir(self):
        ir = compile_rune(SOURCE, "kernel-llvm-f64")
        self.assertEqual(ir, compile_rune(SOURCE, "kernel-llvm-f64"))
        for token in (b"define internal double @sk_difference", b"fsub double",
                      b"fmul double", b"fadd double", b"define double @sk_advance"):
            self.assertIn(token, ir)
        self.assertNotIn(b" fast ", ir)
        self.assertNotIn(b" contract ", ir)

    def test_reject_unsupported_truth(self):
        src = "skelly rune 1\nskell function okay yields truth\nskell return true\nskell end\nreveal okay\nawaken\n"
        with self.assertRaises(SkellLangError):
            compile_rune(src, "kernel-llvm-f64")

    @unittest.skipUnless(sys.platform.startswith("linux") and shutil.which("clang"),
                         "native execution requires Linux Clang")
    def test_native_execution(self):
        with tempfile.TemporaryDirectory() as folder:
            ir, binary = Path(folder)/"rune.ll", Path(folder)/"rune.so"
            ir.write_bytes(compile_rune(SOURCE, "kernel-llvm-f64"))
            subprocess.run(["clang", "-O3", "-shared", "-fPIC", str(ir), "-o", str(binary)],
                           check=True, capture_output=True, timeout=60)
            dll = ctypes.CDLL(str(binary))
            f = dll.sk_advance
            f.argtypes = [ctypes.c_double] * 3
            f.restype = ctypes.c_double
            for i in range(4096):
                a, b, c = (i-2048)/2048, (i%71-35)/32, (i%101)/100
                self.assertEqual(struct.pack("d", f(a,b,c)), struct.pack("d", a+(b-a)*c))
            for a,b,c in ((-0.,-0.,1.),(-0.,0.,-0.),(0.,-0.,1.)):
                self.assertEqual(struct.pack("d", f(a,b,c)), struct.pack("d", a+(b-a)*c))

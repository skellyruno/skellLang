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

    @unittest.skipUnless(sys.platform.startswith("linux") and shutil.which("clang"),
                         "native execution requires Linux Clang")
    def test_native_bulk(self):
        with tempfile.TemporaryDirectory() as folder:
            ir,binary=Path(folder)/"bulk.ll",Path(folder)/"bulk.so"
            ir.write_bytes(compile_rune(SOURCE,"kernel-llvm-f64"))
            subprocess.run(["clang","-O3","-shared","-fPIC",str(ir),"-o",str(binary)],
                           check=True,capture_output=True,timeout=60)
            dll=ctypes.CDLL(str(binary))
            f=dll.skell_batch_advance
            f.argtypes=[ctypes.c_int64]+[ctypes.POINTER(ctypes.c_double)]*4
            f.restype=None
            for n in (0,1,2,3,15,16,17,8191,8192):
                arr=ctypes.c_double*max(n,1)
                a=arr(*[(i-7)/32 for i in range(n)])
                b=arr(*[(i%77-38)/32 for i in range(n)])
                c=arr(*[1/60 for i in range(n)])
                out=arr()
                if n:a[0]=b[0]=-0.;c[0]=1.
                f(n,out,a,b,c)
                for i in range(n):
                    self.assertEqual(struct.pack("d",out[i]),struct.pack("d",a[i]+(b[i]-a[i])*c[i]))
                # Exact in-place alias is defined by the sequential loop.
                expected=[a[i]+(b[i]-a[i])*c[i] for i in range(n)]
                f(n,a,a,b,c)
                for i in range(n):
                    self.assertEqual(struct.pack("d",a[i]),struct.pack("d",expected[i]))
            f(0,None,None,None,None)
            f(-1,None,None,None,None)

    @unittest.skipUnless(sys.platform.startswith("linux") and shutil.which("clang"),
                         "native execution requires Linux Clang")
    def test_native_uniform(self):
        with tempfile.TemporaryDirectory() as folder:
            ir,binary=Path(folder)/"uniform.ll",Path(folder)/"uniform.so"
            ir.write_bytes(compile_rune(SOURCE,"kernel-llvm-f64"))
            subprocess.run(["clang","-O3","-shared","-fPIC",str(ir),"-o",str(binary)],
                           check=True,capture_output=True,timeout=60)
            dll=ctypes.CDLL(str(binary))
            f=dll.skell_uniform_advance
            f.argtypes=[ctypes.c_int64]+[ctypes.POINTER(ctypes.c_double)]*3+[ctypes.c_double]
            f.restype=None
            for n in (1,2,3,7,8,9,63,64,65,8191,8192):
                arr=ctypes.c_double*n
                a=arr(*[(i-7)/32 for i in range(n)])
                b=arr(*[(i%77-38)/32 for i in range(n)])
                a[0]=b[0]=-0.
                out=arr()
                for c in (-0.,0.,1/60,1.):
                    expected=[a[i]+(b[i]-a[i])*c for i in range(n)]
                    f(n,out,a,b,c)
                    for i in range(n):
                        self.assertEqual(struct.pack("d",out[i]),struct.pack("d",expected[i]))
                f(n,a,a,b,1/60)
                self.assertEqual(struct.pack("d",a[0]),struct.pack("d",-0.+(-0.- -0.)*(1/60)))
            f(0,None,None,None,0.)

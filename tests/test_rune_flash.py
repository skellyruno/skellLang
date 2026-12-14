import unittest
from pathlib import Path
from skelllang.rune_ir import parse,verify
from skelllang.rune_flash import fuse,finite_bound
from skelllang.rune import compile_rune
ROOT=Path(__file__).resolve().parents[1]
SOURCE=(ROOT/"examples/RuneFlash.skell").read_text(encoding="utf-8")
class FlashTests(unittest.TestCase):
    def test_fusion_and_bound(self):
        m=verify(parse(SOURCE));fs={f.name:f for f in m.functions}
        a=fuse(fs["integrate"],fs)
        self.assertIsNotNone(a)
        self.assertEqual(len(a.locals),5)
        self.assertEqual(len(fuse(fs['integrate'],fs,eliminate_duplicates=False).locals),8)
        self.assertEqual(finite_bound(a),2.**128)
        self.assertIsNone(finite_bound(fuse(fs["quotient"],fs)))
        self.assertEqual(compile_rune(SOURCE,"wasm-flash"),compile_rune(SOURCE,"wasm-simd"))
        self.assertNotEqual(compile_rune(SOURCE,"wasm-simd-baseline"),compile_rune(SOURCE,"wasm-simd"))
    def test_unsupported_or_overflow_bound(self):
        source="skelly rune 1\nskell function huge with x as number yields number\nskell return x*x*x*x*x*x*x*x\nskell end\nreveal huge\nawaken\n"
        m=verify(parse(source));f=m.functions[0]
        self.assertIsNone(finite_bound(fuse(f,{f.name:f})))
    def test_signed_zero_keys(self):
        source="skelly rune 1\nskell function zero with x as number yields number\nskell let a = x * 0\nskell let b = x * -0\nskell return a + b\nskell end\nreveal zero\nawaken\n"
        from skelllang.rune_ir import optimize
        m=verify(optimize(verify(parse(source))));fn=m.functions[0]
        a=fuse(fn,{fn.name:fn})
        self.assertEqual(len(a.locals),3)

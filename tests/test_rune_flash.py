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
        self.assertEqual(len(a.locals),8)
        self.assertEqual(finite_bound(a),2.**128)
        self.assertIsNone(finite_bound(fuse(fs["quotient"],fs)))
        self.assertEqual(compile_rune(SOURCE,"wasm-flash"),compile_rune(SOURCE,"wasm-flash"))
    def test_unsupported_or_overflow_bound(self):
        source="skelly rune 1\nskell function huge with x as number yields number\nskell return x*x*x*x*x*x*x*x\nskell end\nreveal huge\nawaken\n"
        m=verify(parse(source));f=m.functions[0]
        self.assertIsNone(finite_bound(fuse(f,{f.name:f})))

import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.rune import compile_rune
from skelllang.rune_ir import parse,optimize

SOURCE=Path(__file__).resolve().parents[1].joinpath("examples/SkellRune.skell").read_text(encoding="utf-8")

class RuneTests(unittest.TestCase):
    def test_shared_ir_and_optimization(self):
        before=parse(SOURCE)
        after=optimize(before)
        self.assertEqual(after.functions[1].locals[0][1].value,20.0)
        self.assertEqual(after.functions[-2].returns.value,42.0)
        self.assertEqual(after.functions[-1].locals[0][1].op,"div")
        self.assertEqual(after,optimize(after))
        for target in ("cpp","web","wasm","ir"):
            self.assertEqual(compile_rune(SOURCE,target),compile_rune(SOURCE,target))
        a,b=compile_rune(SOURCE),compile_rune(SOURCE,optimize=False)
        self.assertTrue(a.startswith(b"\x00asm\x01\x00\x00\x00"))
        self.assertLess(len(a),len(b))
    def test_reject(self):
        for bad in (SOURCE.replace("value * gain","lift(value, gain)"),
                    SOURCE.replace("value * gain","value + true"),
                    SOURCE.replace("root(value)","__import__('os')"),
                    SOURCE.replace("reveal sauce","reveal missing"),
                    SOURCE.replace("1 / value > 0","1 / value"),
                    SOURCE.replace("skell return 42","skell return false")):
            with self.assertRaises(SkellLangError): parse(bad)

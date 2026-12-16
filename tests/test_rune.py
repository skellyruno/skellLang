import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.rune import compile_rune
from skelllang.rune_ir import parse,optimize

SOURCE=Path(__file__).resolve().parents[1].joinpath("examples/SkellRune.skell").read_text(encoding="utf-8")

class RuneTests(unittest.TestCase):
    def test_typed_locals(self):
        source=Path(__file__).resolve().parents[1].joinpath("examples/RuneLexer.skell").read_text(encoding="utf-8")
        self.assertEqual(parse(source),parse(source.replace(" as truth =", " =")))
        for annotation in ("number","unknown"):
            with self.assertRaises(SkellLangError):
                parse(source.replace("upper as truth","upper as "+annotation))
        with self.assertRaises(SkellLangError):
            parse(source.replace("rune 2","rune 1"))

    def test_shared_ir_and_optimization(self):
        before=parse(SOURCE)
        after=optimize(before)
        self.assertEqual(after.functions[1].locals[0][1].args[1].value,20.0)
        self.assertEqual(len(after.functions[1].locals),1)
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

    def test_rune2_parser_and_rt(self):
        source=Path(__file__).resolve().parents[1].joinpath("examples/RuneAudio.skell").read_text(encoding="utf-8")
        for target in ("cpp","web","wasm","ir","realtime"):
            self.assertEqual(compile_rune(source,target),compile_rune(source,target))
        rt=compile_rune(source,"realtime").decode()
        self.assertIn("noexcept",rt)
        self.assertIn("if (!status) return false;",rt)
        self.assertNotIn("throw ",rt)
        for bad in (source.replace("when enabled then warmth(sample, 2) otherwise sample","when sample then 1 otherwise 2"),
                    source.replace("when enabled then warmth(sample, 2) otherwise sample","when enabled then true otherwise sample"),
                    source.replace("sample * gain","sample.__class__"),
                    source.replace("sample * gain","0x10"),
                    source.replace("sample * gain","sample < gain < 1"),
                    source.replace("sample * gain","sample if true else gain"),
                    source.replace("sample * gain","("*25+"sample"+")"*25),
                    source.replace("sample * gain","sample + "+"1+"*65+"1")):
            with self.assertRaises(SkellLangError): parse(bad)

    def test_short_circuit_optimization_preserves_traps(self):
        source="""skelly rune 2
skell recipe safe with n as number yields truth
    skell return false and 1 / n > 0
skell end
skell recipe unsafe with n as number yields truth
    skell return 1 / n > 0 and false
skell end
reveal safe
reveal unsafe
awaken
"""
        opt=optimize(parse(source))
        self.assertEqual(opt.functions[0].returns.op,"const")
        self.assertFalse(opt.functions[0].returns.value)
        self.assertEqual(opt.functions[1].returns.op,"and")
        self.assertEqual(opt,optimize(opt))

    def test_realtime_zero_division_uses_checked_helper(self):
        source=Path(__file__).resolve().parents[1].joinpath("examples/RuneAudio.skell").read_text(encoding="utf-8")
        for optimize in (False,True):
            rt=compile_rune(source,"realtime",optimize).decode()
            self.assertIn("checked_div(1.0, 0.0, status)",rt)
            self.assertNotIn("1.0 / 0.0",rt)

    def test_constant_propagation_preserves_traps(self):
        s="""skelly rune 2
skell recipe demo with x as number yields number
    skell let scale = 2 + 3
    skell let unused = 10
    skell let invalid = 1 / x
    skell return scale * 4
skell end
reveal demo
awaken
"""
        m=optimize(parse(s))
        self.assertEqual(m.functions[0].returns.value,20.0)
        self.assertEqual([k for k,_ in m.functions[0].locals],["invalid"])
        self.assertEqual(optimize(m),m)

    def test_shared_exact_common_subexpression(self):
        source="""skelly rune 2
skell recipe repeated with x as number, y as number yields number
    skell let a = x * y
    skell let b = x * y
    skell let c = x * 0
    skell let d = x * -0
    skell return a + b + c + d
skell end
reveal repeated
awaken
"""
        from skelllang.rune_ir import verify
        raw=verify(parse(source))
        opt=verify(optimize(raw))
        self.assertEqual([k for k,_ in opt.functions[0].locals],["a","c","d"])
        self.assertEqual(opt,optimize(opt))
        self.assertLess(len(compile_rune(source)),len(compile_rune(source,optimize=False)))

    def test_first_trap_preserved(self):
        source="""skelly rune 2
skell recipe repeated with x as number yields number
    skell let a = 1 / x
    skell let b = 1 / x
    skell return 7
skell end
reveal repeated
awaken
"""
        opt=optimize(parse(source))
        self.assertEqual([(k,e.op) for k,e in opt.functions[0].locals],[("a","div")])

import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.codex import compile_codex

SAMPLE=Path(__file__).resolve().parents[1].joinpath("examples/Codex.skell").read_text(encoding="utf-8")

class CodexTests(unittest.TestCase):
    def test_compiler(self):
        result=compile_codex(SAMPLE)
        self.assertIn("struct sk_voice",result)
        self.assertIn("double sk_octave(double sk_hz)",result)
        self.assertIn("std::string sk_greeting(std::string sk_name)",result)
        self.assertEqual(result,compile_codex(SAMPLE))

    def test_reject(self):
        for s in (SAMPLE.replace("octave(lead.pitch)","octave(lead.name)"),
                  SAMPLE.replace("octave(lead.pitch)","__import__('os')"),
                  SAMPLE.replace("skell return hz * 2","skell return octave(hz)"),
                  SAMPLE.replace("bone pitch wakes 440","bone pitch wakes lead.pitch"),
                  SAMPLE.replace("skell carve lead.pitch = octave(lead.pitch)","skell carve lead.pitch = true"),
                  SAMPLE.replace("awaken",""), SAMPLE+"skell print 5\n",
                  SAMPLE.replace("440","99999999999999999999")):
            with self.subTest(s=s[:50]),self.assertRaises(SkellLangError): compile_codex(s)

    def test_runtime_error_emission(self):
        self.assertIn("rt::divide(1.0, 0.0)",compile_codex("skelly codex 1\nskell print 1 / 0\nawaken\n"))


    def test_flow_and_web(self):
        source=Path(__file__).resolve().parents[1].joinpath("examples/CodexGame.skell").read_text(encoding="utf-8")
        cpp=compile_codex(source)
        web=compile_codex(source,"web")
        self.assertIn("for (int skelly_loop_1",cpp)
        self.assertIn("for (let skelly_loop_1",web)
        self.assertIn("export function awaken",web)
        for bad in (source.replace("repeat 3","repeat 99999"),
                    source.replace("hero.health > 0 and hero.active","hero.health"),
                    source.replace("skell repeat 3","skell repeat 3\nskell repeat 2"),
                    source.replace("skell otherwise","skell otherwise\nskell otherwise"),
                    source.replace("skell print hero.health","skell print hidden")):
            with self.subTest(bad=bad[:40]),self.assertRaises(SkellLangError):
                compile_codex(bad)

    def test_stable_unicode(self):
        source='skelly codex 1\nskell print "🩻"\nawaken\n'
        self.assertIn(r"\xf0\x9f\xa9\xbb",compile_codex(source))
        self.assertIn(r"\ud83e\ude7b",compile_codex(source,"web"))
        for escaped in (r"\u202e",r"\u200b",r"\u0000",r"\ud800",r"\uffff",r"\u2028"):
            with self.subTest(escaped=escaped),self.assertRaises(SkellLangError):
                compile_codex(source.replace("🩻",escaped))

    def test_shared_typed_expression_ir_and_library(self):
        from skelllang.codex import inspect_expressions
        from skelllang.rune_ir import Expr
        from skelllang.typed_ir import Expr as SharedExpr
        self.assertIs(Expr,SharedExpr)
        program='skelly codex 1\nskell let n = rune.clamp(rune.abs(-4), 0, 3)\nskell print n\nawaken\n'
        native=inspect_expressions(program)
        self.assertEqual(native,inspect_expressions(program,"web"))
        self.assertEqual(native["expressions"][0]["node"]["op"],"library")
        self.assertEqual(native["expressions"][0]["node"]["kind"],"number")
        self.assertIn("rt::lib_clamp",compile_codex(program))
        self.assertIn("rt.lib_clamp",compile_codex(program,"web"))
        with self.assertRaises(SkellLangError):compile_codex(program.replace("rune.abs(-4)","rune.abs(true)"))
        with self.assertRaises(SkellLangError):compile_codex(program.replace("rune.abs(-4)","rune.eval(-4)"))

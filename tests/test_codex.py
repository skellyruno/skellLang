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


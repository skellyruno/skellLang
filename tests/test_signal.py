import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.signal import compile_signal

ROOT=Path(__file__).resolve().parents[1]/"examples"
CHAIN=(ROOT/"Nocturne.signal.skell").read_text(encoding="utf-8")
CONTROLS=(ROOT/"Nocturne.controls.skell").read_text(encoding="utf-8")
class SignalTests(unittest.TestCase):
    def test_deterministic(self):
        result=compile_signal(CHAIN,CONTROLS)
        self.assertEqual(result,compile_signal(CHAIN,CONTROLS))
        self.assertIn("double x = input;",result)
        self.assertIn("noexcept",result)
    def test_fail_closed(self):
        for s,c in [(CHAIN.replace("with lift","with missing"),CONTROLS),
                    (CHAIN.replace("send stereo","send mono"),CONTROLS),
                    (CHAIN.replace("through gain","through shell"),CONTROLS),
                    (CHAIN,CONTROLS.replace("to 4 wake","to 8 wake")),
                    (CHAIN,CONTROLS.replace("seal 101","seal 101 snap 0.1"))]:
            with self.subTest(s=s[:30]),self.assertRaises(SkellLangError): compile_signal(s,c)

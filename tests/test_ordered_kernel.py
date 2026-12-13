import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.rune import compile_rune
S=(Path(__file__).resolve().parents[1]/"examples/OrderedKernel.skell").read_text()
class OrderedKernelTests(unittest.TestCase):
    def test_precision_and_order(self):
        for target,typ in (("kernel-f32",b"float"),("kernel-f64",b"double")):
            code=compile_rune(S,target)
            self.assertIn(b"inline "+typ+b" sk_advance",code)
            self.assertIn(b"(sk_state + (sk_coefficient * (sk_target - sk_state)))",code)
            self.assertEqual(code,compile_rune(S,target,False))
            self.assertNotIn(b"isfinite(",code)
            with self.assertRaises(SkellLangError):compile_rune(S.replace("state + coefficient * (target - state)","root(state)"),target)

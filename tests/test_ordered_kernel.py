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

    def test_four_lane_order(self):
        code=compile_rune(S,"kernel-f32x4")
        self.assertIn(b"return add(sk_state, mul(sk_coefficient, sub(sk_target, sk_state)));",code)
        self.assertIn(b"_mm_mul_ps",code)
        self.assertIn(b"SKELLY_KERNEL_SCALAR",code)
        self.assertEqual(code,compile_rune(S,"kernel-f32x4",False))
        with self.assertRaises(SkellLangError):compile_rune(S.replace("state + coefficient * (target - state)","root(state)"),"kernel-f32x4")

    def test_array_backend(self):
        code=compile_rune(S,"kernel-f32-array")
        self.assertIn(b"namespace skelly_kernel_f32_array",code)
        self.assertIn(b"sk_advance_array(",code)
        self.assertIn(b"sk_state[rune_i] = sk_advance(sk_state[rune_i], sk_target[rune_i], sk_coefficient[rune_i])",code)
        self.assertIn(b"SKELLY_ARRAY_RESTRICT",code)
        self.assertEqual(code,compile_rune(S,"kernel-f32-array",False))

    def test_uniform_last_backend(self):
        code=compile_rune(S,"kernel-f32-array")
        self.assertIn(b"sk_advance_array_uniform_last(",code)
        self.assertIn(b"float sk_coefficient, std::size_t rune_count",code)
        self.assertIn(b"sk_state[rune_i] = sk_advance(sk_state[rune_i], sk_target[rune_i], sk_coefficient);",code)
        self.assertEqual(code,compile_rune(S,"kernel-f32-array",False))

    def test_explicit_wide_backend(self):
        code=compile_rune(S,"kernel-f32-array")
        for token in (b"__AVX512F__",b"__AVX2__",b"_mm512_mul_ps",b"_mm256_mul_ps",b"sk_advance_array_wide(",b"sk_advance_array_wide_uniform_last(",b"rune_count-rune_i>=v::lanes"):
            self.assertIn(token,code)

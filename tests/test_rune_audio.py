import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.rune import compile_rune
ROOT=Path(__file__).resolve().parents[1]
S=(ROOT/"examples/RuneGainBlock.skell").read_text()
class AudioTargetTests(unittest.TestCase):
    def test_proof_restricted(self):
        a=compile_rune(S,"audio-f32")
        self.assertIn(b"_mm_mul_ps",a)
        self.assertIn(b"noexcept",a)
        self.assertEqual(a,compile_rune(S,"audio-f32"))
        for bad in ("sample * sample","sample + factor","sample / factor",
                    "sample * factor + 1","when true then sample otherwise factor"):
            with self.assertRaises(SkellLangError):
                compile_rune(S.replace("sample * factor",bad),"audio-f32",False)
    def test_authenticated(self):
        from skelllang.cipher import encrypt_source,compile_encrypted_rune
        key=b"\x01"*32 # synthetic test key only
        self.assertEqual(compile_encrypted_rune(encrypt_source(S.encode(),"test",key),lambda _:key,"audio-f32"),
                         compile_rune(S,"audio-f32"))

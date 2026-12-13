import unittest
from dataclasses import replace
from pathlib import Path
from tempfile import TemporaryDirectory
from skelllang import SkellLangError
from skelllang.rune import compile_rune
from skelllang.rune_ir import parse, verify, Expr
SOURCE=Path(__file__).resolve().parents[1].joinpath("examples/RuneVector.skell").read_text(encoding="utf-8")

class VectorTests(unittest.TestCase):
    def test_verify_and_emit(self):
        m=parse(SOURCE)
        self.assertEqual(verify(m),m)
        for e in (Expr("local","number",value="missing"),Expr("const","number",value=float("nan")),
                  Expr("mul","truth",m.functions[0].returns.args),Expr("call","number",(),"gain")):
            bad=replace(m,functions=(replace(m.functions[0],returns=e),*m.functions[1:]))
            with self.assertRaises(SkellLangError): verify(bad)
        for optimize in (True,False):
            output=compile_rune(SOURCE,"vector",optimize)
            self.assertIn(b"_mm_mul_pd",output)
            self.assertIn(b"noexcept",output)
            self.assertEqual(output,compile_rune(SOURCE,"vector",optimize))
        for bad in (SOURCE.replace("sample * level","sample / level"),SOURCE.replace("sample * level","when true then sample otherwise level")):
            with self.assertRaises(SkellLangError): compile_rune(bad,"vector",False)

    def test_authenticated_rune(self):
        from skelllang.cipher import encrypt_source, compile_encrypted_rune, CipherError, encrypt_file, compile_encrypted_rune_file
        key=b"\x01"*32 # synthetic test key only
        blob=encrypt_source(SOURCE.encode(),"test",key)
        for target in ("wasm","cpp","web","ir","realtime","vector"):
            self.assertEqual(compile_encrypted_rune(blob,lambda _:key,target),compile_rune(SOURCE,target))
        for invalid,resolver in ((blob[:-1]+bytes([blob[-1]^1]),lambda _:key),(blob,lambda _:b"\x02"*32)):
            with self.assertRaises(CipherError): compile_encrypted_rune(invalid,resolver,"vector")
        with self.assertRaisesRegex(CipherError,"diagnostics withheld"):
            compile_encrypted_rune(encrypt_source(b"private invalid source", "test",key),lambda _:key)
        with TemporaryDirectory() as d:
            source=Path(d)/"test.skell"
            sealed=Path(d)/"test.skellenc"
            source.write_text(SOURCE,encoding="utf-8")
            encrypt_file(source,sealed,"test",key)
            self.assertEqual(compile_encrypted_rune_file(sealed,lambda _:key,"vector"),compile_rune(SOURCE,"vector"))
            from skelllang.native_controls import read_source
            with self.assertRaises((SkellLangError,OSError)): read_source(sealed)

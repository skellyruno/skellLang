import tempfile
import unittest
from pathlib import Path
try:
    from skelllang.cipher import (CipherError, encrypt_file, encrypt_source,
        compile_encrypted_codex, compile_encrypted_talk, compile_encrypted_native)
except ImportError:
    CipherError=None
from skelllang.codex import compile_codex
from skelllang.talk import compile_talk

ROOT=Path(__file__).resolve().parents[1]/"examples"
@unittest.skipIf(CipherError is None,"optional crypto dependency unavailable")
class NewCipherProfiles(unittest.TestCase):
    def test_authorized_profiles(self):
        key=bytes(range(32)) # public synthetic test key only
        for path,compiler,plain in [("Codex.skell",compile_encrypted_codex,compile_codex),
                                    ("CodexSoul.skell",compile_encrypted_codex,compile_codex),
                                    ("Nocturne.controls.skell",compile_encrypted_talk,compile_talk)]:
            source=(ROOT/path).read_text(encoding="utf-8")
            with tempfile.TemporaryDirectory() as d:
                dest=Path(d)/"sample.skellenc"
                encrypt_file(ROOT/path,dest,"test-key",key)
                blob=dest.read_bytes()
                self.assertEqual(compiler(blob,lambda kid:key),plain(source))
                for broken,resolver in [(blob[:-1]+bytes([blob[-1]^1]),lambda kid:key),
                                        (blob,lambda kid:bytes(32))]:
                    with self.assertRaises(CipherError): compiler(broken,resolver)
                with self.assertRaises(CipherError): compile_encrypted_native(blob,lambda kid:key)
    def test_private_diagnostics_redacted(self):
        key=bytes(range(32))
        blob=encrypt_source(b"skelly codex 1\nskell print confidential_token\nawaken\n","test-key",key)
        with self.assertRaises(CipherError) as caught:
            compile_encrypted_codex(blob,lambda kid:key)
        self.assertNotIn("confidential_token",str(caught.exception))

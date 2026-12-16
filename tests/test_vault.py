import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.codex import compile_codex
from skelllang.soul import manifest_soul
from skelllang.cipher import encrypt_source,compile_encrypted_signal2,CipherError
from skelllang.signal2 import compile_signal

ROOT=Path(__file__).resolve().parents[1]/"examples"
SOURCE=(ROOT/"CodexVault.skell").read_text(encoding="utf-8")
class VaultTests(unittest.TestCase):
    def test_ownership_and_contract(self):
        cpp=compile_codex(SOURCE)
        js=compile_codex(SOURCE,"web")
        self.assertIn("std::make_unique<std::array<double, 4>>",cpp)
        self.assertIn("std::move(sk_relics)",cpp)
        self.assertIn("sk_relics = null",js)
        self.assertIn("checked_vault_index",cpp)
        rows=[(i,l.strip()) for i,l in enumerate(SOURCE.splitlines(),1) if l.strip()]
        m=manifest_soul(rows,"cpp")
        self.assertEqual(m["vault_slot_budget"],8)
        self.assertEqual(m["vaults"]["relics"],{"kind":"number","count":4})
        for s in (SOURCE.replace("recovered[2]","relics[2]"),
                  SOURCE.replace("recovered[2]","recovered[true]"),
                  SOURCE.replace("skell store relics at 2 = 7","skell store relics at 2 = true"),
                  SOURCE.replace("count 4","count 257"),
                  SOURCE.replace("bury recovered","bury recovered\nskell print recovered[0]"),
                  SOURCE.replace("vault relics holds number count 4","skell when true\nvault relics holds number count 4\nseal"),
                  SOURCE.replace("skell let value = recovered[2]","skell let value = recovered"),
                  SOURCE.replace("skell store relics at 2 = 7","skell store relics at 2 = names[1]")):
            for target in ("cpp","web"):
                with self.assertRaises(SkellLangError):compile_codex(s,target)

    def test_authenticated_stateful_graph(self):
        key=b"\x01"*32 # synthetic only
        g=(ROOT/"Echo2.signal.skell").read_bytes()
        c=(ROOT/"Echo2.controls.skell").read_bytes()
        a,b=encrypt_source(g,"test",key),encrypt_source(c,"test",key)
        self.assertEqual(compile_encrypted_signal2(a,b,lambda _:key),compile_signal(g.decode(),c.decode()))
        with self.assertRaises(CipherError):compile_encrypted_signal2(a,b[:-1]+bytes([b[-1]^1]),lambda _:key)
        with self.assertRaisesRegex(CipherError,"diagnostics withheld"):
            compile_encrypted_signal2(encrypt_source(b"private invalid", "test",key),b,lambda _:key)

import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.ownership import Ledger,Lifetime,OwnedType,verify
from skelllang.codex import inspect_ownership,compile_codex
from skelllang.soul import analyze_soul
ROOT=Path(__file__).resolve().parents[1]/"examples"
class OwnershipIRTests(unittest.TestCase):
    def test_native_web_same_lifetime_ir(self):
        source=(ROOT/"CodexVault.skell").read_text()
        rows=[(i,l.strip()) for i,l in enumerate(source.splitlines(),1) if l.strip()]
        cpp,_=analyze_soul(rows,"cpp")
        js,_=analyze_soul(rows,"web")
        m=inspect_ownership(source)
        self.assertEqual(m,cpp.ownership.manifest())
        self.assertEqual(m,js.ownership.manifest())
        self.assertEqual(m["allocated_vault_slots"],8)
        self.assertEqual(m["live_at_exit"],{})
        self.assertEqual([x["op"] for x in m["operations"]],["create","create","create","transfer","release","release","release"])
        self.assertIn("std::move(sk_relics)",compile_codex(source))
        self.assertIn("sk_relics = null",compile_codex(source,"web"))
    def test_reject_forged_lifetimes_transactionally(self):
        ledger=Ledger()
        event=Lifetime("create","x",1,owned_type=OwnedType("vault","number",4))
        ledger.apply(event)
        for bad in (Lifetime("transfer","y",2,source="missing"),
                    Lifetime("create","x",2,owned_type=OwnedType("vessel","entity")),
                    Lifetime("create","y",2,owned_type=OwnedType("vault","number",257)),
                    Lifetime("release","missing",2),
                    Lifetime("transfer","x",2,source="x")):
            before=ledger.manifest()
            with self.assertRaises(SkellLangError):ledger.apply(bad)
            self.assertEqual(ledger.manifest(),before)
        ledger.apply(Lifetime("transfer","y",3,source="x"))
        ledger.apply(Lifetime("release","y",4))
        self.assertEqual(ledger.manifest(),verify(ledger.events).manifest())
        with self.assertRaises(SkellLangError):ledger.apply(event)
        with self.assertRaises(SkellLangError):ledger.apply(Lifetime("release","y",5))
    def test_vessel_uses_same_ir(self):
        source=(ROOT/"CodexSoul.skell").read_text()
        m=inspect_ownership(source)
        self.assertTrue(any(x["owned_type"] and x["owned_type"]["kind"]=="vessel" for x in m["operations"]))
        self.assertEqual(m["allocated_vault_slots"],0)

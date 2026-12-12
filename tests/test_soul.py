import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.codex import compile_codex

SOURCE=Path(__file__).resolve().parents[1].joinpath("examples/CodexSoul.skell").read_text(encoding="utf-8")

class SoulTests(unittest.TestCase):
    def test_native_and_web(self):
        cpp=compile_codex(SOURCE)
        web=compile_codex(SOURCE,"web")
        self.assertIn("std::make_unique<sk_entity>",cpp)
        self.assertIn("std::move(sk_hero)",cpp)
        self.assertIn("sk_revenant.reset()",cpp)
        self.assertIn("sk_hero = null",web)
        self.assertIn("sk_revenant = null",web)
        self.assertIn("catch (const CodexFracture&)",cpp)
        self.assertEqual(cpp,compile_codex(SOURCE))

    def test_reject_contract_ownership_and_capability_errors(self):
        variations=[
            SOURCE.replace("skeleton entity bears mortal","skeleton entity bears missing"),
            SOURCE.replace("pulse damage receives amount as number\n        carve","pulse strike receives amount as number\n        carve"),
            SOURCE.replace("echo damage carries amount as number","echo damage carries amount as text"),
            SOURCE.replace("with strength","with true"),
            SOURCE.replace("skell print revenant.energy","skell print hero.energy"),
            SOURCE.replace("bury revenant","bury revenant\n    invoke revenant.damage with 1"),
            SOURCE.replace("inherit revenant from hero","inherit revenant from hero\n    vessel hero from entity"),
            SOURCE.replace("seal strength = 30","seal strength = 30\n    skell set strength = 2"),
            SOURCE.replace("permits console","permits sealed"),
            SOURCE.replace("bury revenant","skell when true\n    bury revenant\n    seal"),
            SOURCE.replace("fracture \"SIGNAL LOST\"","fracture 10"),
            SOURCE.replace("mend fracture","seal"),
            SOURCE.replace("carve energy by -amount","carve energy = true"),
            SOURCE.replace("silence alive","silence energy"),
        ]
        for target in ("cpp","web"):
            for v in variations:
                with self.subTest(target=target,variant=v[:70]),self.assertRaises(SkellLangError):
                    compile_codex(v,target)

    def test_sealed_and_target(self):
        source="skelly codex 2\nsoul quiet permits sealed\nseal n = 1\nawaken\n"
        compile_codex(source)
        compile_codex(source,"web")
        with self.assertRaises(SkellLangError):
            compile_codex(source.replace("awaken","awaken web"))

    def test_scope(self):
        for replacement in ("skell when true\n    skell let temp = 1\n    seal\n    skell print temp",
                            "skell attempt\n    skell let temp = 1\n    mend fracture\n    skell print temp\n    seal"):
            with self.assertRaises(SkellLangError):
                compile_codex(SOURCE.replace("bury revenant",replacement))

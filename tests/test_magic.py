import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.kult import lower
from skelllang.rune import compile_rune
from skelllang.codex import compile_codex,inspect_expressions
ROOT=Path(__file__).resolve().parents[1]
SOURCE=(ROOT/"examples/SkellMagic.skell").read_text(encoding="utf-8")
TRUTH=(ROOT/"examples/KultTruth.skell").read_text(encoding="utf-8")
class MagicTests(unittest.TestCase):
    def test_optional_vocabulary(self):
        for t in ("cpp","web","wasm","ir","realtime"):
            self.assertEqual(compile_rune(TRUTH,t),compile_rune(lower(TRUTH),t))
        normal=TRUTH.replace("skelly rune 2 kult","skelly rune 2")
        self.assertEqual(lower(normal),normal)
        with self.assertRaises(SkellLangError):compile_rune(normal)
        s='skelly codex 2 kult\nsoul test permits console\nskell print "cap and no cap"\nskell print no cap\nawaken\n'
        self.assertIn('"cap and no cap"',compile_codex(s,"web"))
        self.assertEqual(inspect_expressions(s),inspect_expressions(lower(s)))
        self.assertIn("skell print true",lower(s))
        self.assertIn("# no cap",lower(TRUTH+"# no cap\n"))
        self.assertIn("necro zombie",lower('skelly codex 2 kult\nskell print "necro zombie"\n'))
    def test_owned_zombie_alias(self):
        s=(ROOT/"examples/CodexSoul.skell").read_text(encoding="utf-8")
        import re
        m=re.search(r"(?m)^(\s*)vessel (\w+) from (\w+)",s)
        self.assertIsNotNone(m)
        cultural=s.replace("skelly codex 2","skelly codex 2 kult",1)
        cultural=re.sub(r"(?m)^([ \t]*)vessel ",r"\1necro zombie ",cultural)
        for t in ("cpp","web"):
            self.assertEqual(compile_codex(cultural,t),compile_codex(s,t))
            self.assertEqual(compile_codex(cultural.replace("necro zombie","necromancy zombie"),t),compile_codex(s,t))
    def test_fused_target(self):
        a=compile_rune(SOURCE,"magic-f32")
        self.assertEqual(a,compile_rune(lower(SOURCE),"magic-f32"))
        self.assertEqual(a,compile_rune(SOURCE,"magic-f32",False))
        self.assertIn(b"_mm_mul_ps",a)
        self.assertIn(b"magic_v_",a)
        for bad in ("sample / drive + bias","root(sample)","when no cap then sample otherwise drive"):
            with self.assertRaises(SkellLangError):compile_rune(SOURCE.replace("sample * drive + bias",bad),"magic-f32")
        with self.assertRaises(SkellLangError):compile_rune(TRUTH,"magic-f32")
    def test_cipher(self):
        from skelllang.cipher import encrypt_source,compile_encrypted_rune,CipherError
        key=b"\x01"*32 # synthetic fixture
        blob=encrypt_source(SOURCE.encode(),"test",key)
        self.assertEqual(compile_encrypted_rune(blob,lambda _:key,"magic-f32"),compile_rune(SOURCE,"magic-f32"))
        with self.assertRaises(CipherError):compile_encrypted_rune(blob,lambda _:b"\x02"*32,"magic-f32")

    def test_magic_abi_manifest(self):
        import json
        data=json.loads(compile_rune(SOURCE,"magic-ir"))
        self.assertEqual(data["schema"],"skelly-magic-ir-1")
        self.assertEqual(data["lane_widths"],[1,4,8])
        self.assertEqual(data["exports"][0]["buffer"],"sample")
        self.assertEqual(data["exports"][0]["scalar_parameters"],["drive","bias","mix"])
        self.assertEqual(data["exports"][0]["nonfinite_output"],"zero")
        self.assertIn(b"_mm256_mul_ps",compile_rune(SOURCE,"magic-f32"))
        self.assertEqual(compile_rune(SOURCE,"magic-ir"),compile_rune(lower(SOURCE),"magic-ir"))
        with self.assertRaises(SkellLangError):compile_rune(TRUTH,"magic-ir")

    def test_normal_cap_identifier_is_preserved(self):
        source="""skelly rune 2
skell function check with cap as number yields number
    skell return cap
skell end
reveal check
awaken
"""
        self.assertIn(b"sk_cap",compile_rune(source,"cpp"))
        with self.assertRaises(SkellLangError):compile_rune(source.replace("rune 2","rune 2 kult"),"cpp")

    def test_ordered_hoisting_and_signed_zero(self):
        from skelllang.rune_magic import schedule,plan_stats
        from skelllang.rune_ir import parse
        s="""skelly rune 2
skell recipe helper with a as number, b as number yields number
    skell return a * b + a * b
skell end
skell recipe demo with sample as number, drive as number yields number
    skell let gain = helper(drive, 2)
    skell let unused = sample * 3
    skell return sample * gain + sample * gain
skell end
reveal demo
awaken
"""
        stats=plan_stats(schedule(parse(s),"demo"))
        self.assertEqual(stats["invariant_operations"],2)
        self.assertEqual(stats["per_sample_operations"],2)
        code=compile_rune(s,"magic-f32").decode()
        body=code[code.index("inline bool sk_demo"):code.index("class Prepared_sk_demo")]
        self.assertEqual(body.count("S::mul("),2)
        self.assertLess(body.index("magic_inv_"),body.index("for(;frames"))
        self.assertEqual(body.count("O::mul("),1)
        # Negative zero is preserved as an arithmetic node, never algebraically
        # folded or merged with positive zero.
        z=s.replace("sample * gain + sample * gain","sample * 0.0 - sample * -0.0")
        self.assertIn("O::neg(",compile_rune(z,"magic-f32").decode())

    def test_default_schedule_policy(self):
        from skelllang.rune_magic import emit
        from skelllang.rune_ir import parse
        m=parse(SOURCE)
        self.assertIn("#if !defined(_MSC_VER) || SKELLY_MAGIC_LANES == 1",emit(m))
        self.assertNotIn("#if !defined(_MSC_VER) || SKELLY_MAGIC_LANES == 1",emit(m,scheduled=True))
        self.assertNotIn("magic_v_",emit(m,scheduled=False))

    def test_prepared_api_hoists_work_out_of_process(self):
        from skelllang.rune_magic import emit
        from skelllang.rune_ir import parse
        from pathlib import Path
        source=(ROOT/"examples/MagicSchedule.skell").read_text()
        code=emit(parse(source))
        prepared=code[code.index("class Prepared_sk_color"):code.index("class Prepared_sk_zero")]
        setup,process=prepared.split("bool process(",1)
        self.assertIn("const float inv_",setup)
        self.assertIn("O::splat(",setup)
        self.assertNotIn("O::splat(",process)
        self.assertNotIn("const float inv_",process)
        self.assertIn("if (scalar_[0]==0.f",process)
        self.assertIn("class Prepared_sk_constant",code)
        self.assertNotIn("class Prepared_",emit(parse(source),scheduled=False))

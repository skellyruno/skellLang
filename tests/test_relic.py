import hashlib
import tempfile
import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.codex import compile_codex
from skelllang.relic import directory_resolver

ROOT=Path(__file__).resolve().parents[1]/"examples"
SOURCE=(ROOT/"CodexRelic.skell").read_text(encoding="utf-8")
VITALITY=(ROOT/"crypts/vitality.skell").read_bytes()

def link(source,modules,target="cpp"):
    return compile_codex(source,target,modules.__getitem__)

class RelicTests(unittest.TestCase):
    def test_pinned_link(self):
        for target in ("cpp","web"):
            out=link(SOURCE,{"vitality":VITALITY},target)
            self.assertIn(hashlib.sha256(VITALITY).hexdigest(),out)
            self.assertIn("sk_entity",out)
            self.assertEqual(out,link(SOURCE,{"vitality":VITALITY},target))
        self.assertEqual(compile_codex(SOURCE,relics=directory_resolver(ROOT/"crypts")),
                         link(SOURCE,{"vitality":VITALITY}))

    def test_missing_tampered_and_wrong_header(self):
        with self.assertRaises(SkellLangError): compile_codex(SOURCE)
        for modules in ({}, {"vitality":VITALITY+b" "}, {"vitality":b"\xff"}):
            with self.assertRaises(SkellLangError): link(SOURCE,modules)
        for modified in (VITALITY.replace(b"crypt 1 vitality",b"crypt 1 other"),
                         VITALITY.replace(b"seal crypt",b"soul injected permits console\nawaken\nseal crypt")):
            updated=SOURCE.replace(hashlib.sha256(VITALITY).hexdigest(),hashlib.sha256(modified).hexdigest())
            with self.assertRaises(SkellLangError): link(updated,{"vitality":modified})

    def test_diamond_and_conflict(self):
        digest=hashlib.sha256(VITALITY).hexdigest()
        lib=("skelly crypt 1 tools\nrelic vitality seal "+digest+
             "\nskell function double with n\nskell return n * 2\nskell end\nseal crypt\n").encode()
        root=SOURCE.replace("soul nocturne","relic tools seal "+hashlib.sha256(lib).hexdigest()+"\nsoul nocturne")
        result=link(root,{"vitality":VITALITY,"tools":lib})
        self.assertEqual(result.count("struct sk_entity"),1)
        self.assertIn("sk_double",result)
        with self.assertRaises(SkellLangError): link(root.replace("soul nocturne","relic vitality seal "+"0"*64+"\nsoul nocturne"),{"vitality":VITALITY,"tools":lib})

    def test_path_policy(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            resolver=directory_resolver(root)
            with self.assertRaises(SkellLangError): resolver("../secret")
            with self.assertRaises(SkellLangError): resolver("absent")
            (root/"vitality.skell").write_bytes(VITALITY)
            self.assertEqual(resolver("vitality"),VITALITY)

    def test_cannot_cross_module_boundary(self):
        raw=b"skelly crypt 1 broken\nskeleton thing\nbone value : number\nseal crypt\n"
        src="skelly codex 2\nrelic broken seal "+hashlib.sha256(raw).hexdigest()+"\nseal\nsoul demo permits sealed\nawaken\n"
        with self.assertRaisesRegex(SkellLangError,"crosses a file boundary"):
            link(src,{"broken":raw})

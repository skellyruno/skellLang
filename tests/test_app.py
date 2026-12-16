import unittest,json,hashlib
from pathlib import Path
from tempfile import TemporaryDirectory
from skelllang.app import web_files,build_web,build_native
from skelllang import SkellLangError
from skelllang.codex import compile_codex
ROOT=Path(__file__).resolve().parents[1]
SOURCE=(ROOT/"examples/CodexApp.skell").read_text(encoding="utf-8")
class AppTests(unittest.TestCase):
    def test_static_web_bundle(self):
        f=web_files(SOURCE)
        self.assertEqual(set(f),{"index.html","runner.mjs","app.mjs","manifest.json"})
        self.assertEqual(f["app.mjs"],compile_codex(SOURCE,"web"))
        self.assertIn("textContent",f["runner.mjs"])
        self.assertNotIn("innerHTML",f["runner.mjs"])
        self.assertEqual(json.loads(f["manifest.json"])["module_sha256"],hashlib.sha256(f["app.mjs"].encode()).hexdigest())
        with TemporaryDirectory() as d:
            p=Path(d)/"web"
            build_web(SOURCE,p)
            with self.assertRaises(FileExistsError):build_web(SOURCE,p)
            self.assertEqual((p/"app.mjs").read_text(encoding="utf-8"),f["app.mjs"])
            with self.assertRaises(SkellLangError):build_native(SOURCE,p)
    def test_library_type_checks(self):
        for bad in ("rune.floor(true)","rune.ceil(1,2)","rune.lerp(1,2,true)"):
            with self.assertRaises(SkellLangError):compile_codex(SOURCE.replace("rune.floor(2.9)",bad))

    def test_direct_compiler(self):
        import os, shutil, subprocess
        if os.name=="nt" or not shutil.which("c++"):
            self.skipTest("POSIX GCC/Clang driver required")
        with TemporaryDirectory() as d:
            dest=Path(d)/"program"
            build_native(SOURCE,dest,compiler="c++")
            result=subprocess.run([str(dest)],check=True,capture_output=True,timeout=15)
            self.assertTrue(result.stdout)
            with self.assertRaises(SkellLangError):
                build_native(SOURCE,Path(d)/"other",cmake="cmake",compiler="c++")

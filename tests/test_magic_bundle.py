import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess,sys
from skelllang.magic_bundle import compile_bundle,PARTS
from skelllang import SkellLangError
ROOT=Path(__file__).resolve().parents[1]
SOURCE=(ROOT/"examples/SkellMagic.skell").read_text()
class BundleTests(unittest.TestCase):
    def test_separate_objects(self):
        b=compile_bundle(SOURCE)
        self.assertEqual(set(b),set(PARTS))
        self.assertEqual(b,compile_bundle(SOURCE))
        self.assertIn("SKELLY_MAGIC_NAMESPACE",b["kernel.hpp"])
        self.assertIn("SKELLY_MAGIC_BASELINE",b["baseline.cpp"])
        self.assertIn("_xgetbv",b["dispatch.cpp"])
        self.assertIn("avx2Available()",b["dispatch.cpp"])
        self.assertIn("sk_color",b["dispatch.hpp"])
        self.assertNotIn("_mm256",b["dispatch.cpp"])
        with self.assertRaises(SkellLangError):
            compile_bundle(SOURCE.replace("sample * drive + bias","sample / drive + bias"))
    def test_exclusive_bundle(self):
        with TemporaryDirectory() as d:
            out=Path(d)/"bundle"
            cmd=[sys.executable,"-m","skelllang.magic_bundle",str(ROOT/"examples/SkellMagic.skell"),str(out)]
            subprocess.run(cmd,check=True,capture_output=True,cwd=ROOT)
            before={k:(out/k).read_bytes() for k in PARTS}
            self.assertNotEqual(subprocess.run(cmd,capture_output=True,cwd=ROOT).returncode,0)
            self.assertEqual(before,{k:(out/k).read_bytes() for k in PARTS})

    def test_prepared_factory(self):
        b=compile_bundle(SOURCE)
        self.assertIn("Prepared_sk_color prepare_sk_color(",b["dispatch.hpp"])
        self.assertIn("processAutomated",b["dispatch.hpp"])
        self.assertIn("PreparedHandle(const PreparedHandle&)=delete",b["dispatch.hpp"])
        for arch in ("scalar","baseline","avx2"):
            self.assertIn("new(std::nothrow) State",b[arch+".cpp"])
            self.assertIn("delete static_cast<State*>(p)",b[arch+".cpp"])
        self.assertNotIn("new(std::nothrow)",b["dispatch.cpp"])
        self.assertIn("avx2_prepare_sk_color()",b["dispatch.cpp"])

    def test_adaptive_factory(self):
        h=compile_bundle(SOURCE)["dispatch.hpp"]
        self.assertIn("prepare_adaptive_sk_color",h)
        self.assertIn("key!=last_",h)
        self.assertIn("std::memcpy(&b,&x,4)",h)
        self.assertIn("if(!raw_(samples,frames,args...))return false;",h)
        self.assertIn("last_=key;seen_=true;ready_=false",h)

import unittest
import subprocess
import sys
import tempfile
from pathlib import Path
from skelllang.relics import registry

class RelicRegistryTests(unittest.TestCase):
    def test_unique_stable_identities(self):
        r=registry()["relics"]
        self.assertEqual(len(r),22)
        by_id={x["id"]:x for x in r}
        for key,index in {"skellay":56,"skell-spacer":47,"skellytune":45,"skell-smile":42,"skell-snap":52,"skell-flang":55}.items():
            self.assertEqual(by_id[key]["rune_atlas_index"],index)
        self.assertEqual(len({x["rune_atlas_index"] for x in r}),22)
        self.assertFalse(any(x["artwork_approved"] for x in r))
    def test_export_never_overwrites(self):
        with tempfile.TemporaryDirectory() as t:
            f=Path(t)/"registry.json"
            cmd=[sys.executable,"-m","skelllang.relics",str(f)]
            subprocess.run(cmd,check=True,capture_output=True)
            before=f.read_bytes()
            self.assertNotEqual(subprocess.run(cmd,capture_output=True).returncode,0)
            self.assertEqual(f.read_bytes(),before)

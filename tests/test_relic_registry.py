import unittest
import subprocess
import sys
import tempfile
from pathlib import Path
from copy import deepcopy
from skelllang import SkellLangError
from skelllang.relics import registry, validate_registry

class RelicRegistryTests(unittest.TestCase):
    def test_unique_stable_identities(self):
        r=registry()["relics"]
        self.assertEqual(len(r),22)
        by_id={x["id"]:x for x in r}
        for key,index in {"skellay":56,
            "skell-spacer":47,
            "skellytune":45,
            "skell-smile":42,
            "skell-snap":52,
            "skell-flang":55,
            "skelliere":60,
            "skell-preset":53,
            "skell-afar":57,
            "skell-master":49,
            "skell-separator":63,
            "skellychoir":54,
            "adliblab":43,
            "skell-glitch":44,
            "skell-necromancer":62,
            "skell-deesser":48,
            "skell-fan":51,
            "skell-silence":50,
            "skelltune-mini":40,
            "skell-sound-match":41,
            "skell-trim":46,
            "skellytune-og":58}.items():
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

    def test_public_export_schema_rejects_extra_fields_and_bad_types(self):
        mutations = [
            lambda r: r.update(private_notes="synthetic"),
            lambda r: r["atlas"].update(extra="synthetic"),
            lambda r: r["relics"][0].update(extra="synthetic"),
            lambda r: r["channels"][0].update(extra="synthetic"),
            lambda r: r["relics"][0].update(id=[]),
            lambda r: r["relics"][0].update(seal=[]),
            lambda r: r["relics"][0].update(artwork_approved=True),
            lambda r: r["relics"][0].update(rune_atlas_index=True),
            lambda r: r["relics"][0].update(rune_atlas_index=r["relics"][1]["rune_atlas_index"]),
            lambda r: r["channels"].append(deepcopy(r["channels"][0])),
            lambda r: r["channels"].pop(),
            lambda r: r["channels"][0].update(role="wrong"),
            lambda r: r["atlas"].update(revision="unpinned"),
            lambda r: r["integration_rules"].clear(),
            lambda r: r["relics"].clear(),
            lambda r: r.pop("atlas"),
        ]
        original=registry()
        for i, mutate in enumerate(mutations):
            with self.subTest(case=i):
                candidate=deepcopy(original)
                mutate(candidate)
                with self.assertRaises(SkellLangError):
                    validate_registry(candidate)
        self.assertEqual(validate_registry(original),original)

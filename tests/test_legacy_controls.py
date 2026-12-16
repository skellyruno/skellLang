import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from skelllang import SkellLangError
from skelllang.legacy_controls import parse_legacy, compile_legacy, compatibility_errors


SOURCE = """skell-legacy-controls 1
parameter amount 10 "Amount" "%" 0 100 0.1 50 0 linear 0 automate
parameter attack 11 "Attack" "ms" 1 200 0.1 10 20 skewed 0 automate
parameter frequency 12 "Frequency" "Hz" 20 20000 0 20 0 frequency 0 automate
parameter byps 1652125811 "Bypass" "" 0 1 1 0 0 toggle 1 bypass
"""


class LegacyControlsTests(unittest.TestCase):
    def test_exact_declaration(self):
        entries = parse_legacy(SOURCE)
        self.assertEqual(len(entries), 4)
        self.assertEqual(entries[1].host_steps, 0)
        self.assertEqual(str(entries[1].interval), "0.1")
        output = compile_legacy(SOURCE)
        self.assertEqual(output, compile_legacy(SOURCE))
        self.assertIn('LegacyMapping::skewed, 0, LegacyFlags::automate', output)
        self.assertIn('1652125811u', output)
        self.assertIn('LegacyMapping::toggle, 1, LegacyFlags::bypass', output)

    def test_reject_invalid(self):
        for before, after in [
            ("amount 10", "amount 11"), ("attack 11", "amount 11"),
            ("20 20000 0", "0 20000 0"), ("10 20 skewed", "10 200 skewed"),
            ("10 20 skewed", "10 20 frequency"), ("0.1 50", "0.1 50.03"),
            ("linear 0", "linear 1"), ("toggle 1", "toggle 0"),
            ("frequency 0 automate", "frequency 0 bypass"),
            ("0.1 50", "0 50"),
        ]:
            with self.subTest(after=after), self.assertRaises(SkellLangError):
                compile_legacy(SOURCE.replace(before, after))

    def test_compatibility(self):
        self.assertEqual(compatibility_errors(SOURCE, SOURCE.replace('"Attack"', '"Attack Time"')), [])
        for before, after in [("attack 11", "attack 13"), ("10 20 skewed", "10 30 skewed"),
                              ("0.1 50", "0.2 50"), ('"ms"', '"s"')]:
            with self.subTest(after=after):
                self.assertTrue(compatibility_errors(SOURCE, SOURCE.replace(before, after)))
        self.assertTrue(compatibility_errors(SOURCE, SOURCE.split("parameter byps")[0]))

    def test_no_overwrite(self):
        with tempfile.TemporaryDirectory() as root:
            source = Path(root) / "controls.skell"
            source.write_text(SOURCE, encoding="utf-8")
            output = Path(root) / "output.inc"
            cli = [sys.executable, "-m", "skelllang.legacy_controls", str(source)]
            subprocess.run(cli + [str(output)], check=True, capture_output=True)
            original = output.read_bytes()
            self.assertNotEqual(subprocess.run(cli + [str(output)], capture_output=True).returncode, 0)
            self.assertEqual(output.read_bytes(), original)
            self.assertNotEqual(subprocess.run(cli + [str(source)], capture_output=True).returncode, 0)
            self.assertEqual(source.read_text(encoding="utf-8"), SOURCE)


if __name__ == "__main__":
    unittest.main()

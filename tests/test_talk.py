import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from skelllang import SkellLangError
from skelllang.native_controls import compile_controls
from skelllang.legacy_controls import compile_legacy
from skelllang.talk import read_talk, compile_talk, compatibility_errors

MINI = """skelly talk 1 native
dial speed as "Retune Speed (ms)" from 0 to 200 wake 25 seal 2100 bend 0.4
dial amount as "Correction Amount (%)" from 0 to 100 wake 100 seal 2101
dial mix as "Wet Mix (%)" from 0 to 100 wake 100 seal 2102
dial a4 as "A4 Reference (Hz)" from 400 to 480 wake 440 seal 2103
switch bypass as "Bypass" wake off seal 2104 host bypass
"""
CANONICAL = """skell-native 2
parameter speed 2100 "Retune Speed (ms)" 0 200 25 0.4 0 "" automate
parameter amount 2101 "Correction Amount (%)" 0 100 100 1 0 "" automate
parameter mix 2102 "Wet Mix (%)" 0 100 100 1 0 "" automate
parameter a4 2103 "A4 Reference (Hz)" 400 480 440 1 0 "" automate
parameter bypass 2104 "Bypass" 0 1 0 1 1 "" bypass
"""
LEGACY = """skelly talk 1 legacy
dial attack as "Attack" from 1 to 200 wake 10 seal 11 unit ms snap 0.1 center 20
sweep lowcut as "Low Cut" from 20 to 20000 wake 20 seal 12 unit Hz
switch power as "Power" wake on seal 13
"""
LEGACY_CANONICAL = """skell-legacy-controls 1
parameter attack 11 "Attack" ms 1 200 0.1 10 20 skewed 0 automate
parameter lowcut 12 "Low Cut" Hz 20 20000 0 20 0 frequency 0 automate
parameter power 13 "Power" "" 0 1 1 1 0 toggle 1 automate
"""
CHOICES = 'skelly talk 1 native\nchoose mode as "Mode" wake "Classic" seal 10 options "Classic" "Crystal"\n'


class TalkTests(unittest.TestCase):
    def test_mini_exact_output(self):
        self.assertEqual(compile_talk(MINI), compile_controls(CANONICAL))
        self.assertEqual(compatibility_errors(CANONICAL, MINI), [])
        self.assertEqual(compile_talk(MINI), compile_talk(MINI))

    def test_spacer_mappings_exact(self):
        self.assertEqual(compile_talk(LEGACY), compile_legacy(LEGACY_CANONICAL))
        self.assertEqual(compatibility_errors(LEGACY_CANONICAL, LEGACY), [])

    def test_choice_labels_and_default(self):
        p = read_talk(CHOICES)
        self.assertEqual(p.choices["mode"], ("Classic", "Crystal"))
        self.assertIn('choices_mode[]{u"Classic", u"Crystal"}', compile_talk(CHOICES))
        self.assertIn('0.0f, 1.0f, 0.0f, 1.0f, 1', compile_talk(CHOICES))
        self.assertTrue(compatibility_errors(CHOICES, CHOICES.replace('"Crystal"', '"Other"')))
        self.assertTrue(compatibility_errors(CHOICES, CHOICES.replace('options "Classic" "Crystal"', 'options "Crystal" "Classic"')))

    def test_reject_bad_sentences(self):
        for bad in (MINI.replace("seal 2101", "seal 2100"), MINI.replace("wake 25", "wake 900"),
                    MINI.replace("bend 0.4", "bend 0.4 bend 0.5"), MINI.replace("wake off", "wake maybe"),
                    MINI.replace("seal 2100", "seal 2100 execute shell"), MINI.replace("dial speed", "spell speed"),
                    MINI.replace('"Retune Speed (ms)"', '"unterminated'),
                    LEGACY.replace("snap 0.1", "snap 0"),
                    CHOICES.replace('"Crystal"', '"Classic"'), CHOICES.replace('wake "Classic"', 'wake "Other"'),
                    'skelly talk 1 native\nmeter peak as "Peak" from 0 to 1 wake 0 seal 11 steps 2\n',
                    'skelly talk 1 native\nswitch bypass as "Bypass" wake off seal 1 bend 2\n'):
            with self.subTest(bad=bad[:50]), self.assertRaises(SkellLangError):
                read_talk(bad)

    def test_contract_checks(self):
        for changed in (MINI.replace("seal 2100", "seal 2200"), MINI.replace("wake 25", "wake 20"),
                        MINI.replace("bend 0.4", "bend 0.5"), MINI.replace("seal 2100 bend", "seal 2100 unit ms bend")):
            self.assertTrue(compatibility_errors(MINI, changed))

    def test_physical_snap_with_bend(self):
        source = 'skelly talk 1 native\ndial retune as "Retune" from 0 to 500 wake 25 seal 22 bend 0.4 snap 0.1 unit ms\nswitch note as "Note C#" wake on seal 23\n'
        self.assertIn("snap_retune = 0.1f", compile_talk(source))
        self.assertIn('u"Note C#"', compile_talk(source))
        self.assertEqual(read_talk(source).physical_steps["retune"], "0.1")
        self.assertTrue(compatibility_errors(source, source.replace("snap 0.1", "snap 0.2")))
        self.assertTrue(compatibility_errors(source, source.replace(" snap 0.1", "")))
        self.assertTrue(compatibility_errors(source.replace(" snap 0.1", ""), source))
        for bad in (source.replace("snap 0.1", "snap 0"), source.replace("snap 0.1", "snap 0.3"),
                    source.replace("snap 0.1", "snap 0.1 steps 100")):
            with self.assertRaises(SkellLangError):
                read_talk(bad)

    def test_cli_never_overwrites(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "mini.skell"
            source.write_text(MINI, encoding="utf-8")
            output = Path(temp) / "mini.inc"
            cmd = [sys.executable, "-m", "skelllang.talk", str(source)]
            subprocess.run(cmd + [str(output)], check=True, capture_output=True)
            before = output.read_bytes()
            self.assertNotEqual(subprocess.run(cmd + [str(output)], capture_output=True).returncode, 0)
            self.assertEqual(output.read_bytes(), before)
            self.assertNotEqual(subprocess.run(cmd + [str(source)], capture_output=True).returncode, 0)
            self.assertEqual(source.read_text(encoding="utf-8"), MINI)

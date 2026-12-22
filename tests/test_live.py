import unittest
import shlex
from pathlib import Path
from skelllang import compile_source, SkellLangError, format_source
from skelllang.live import LiveDesign, read_design, SignalDebug
import math
from skelllang.v0_1 import _tokens


class LiveTests(unittest.TestCase):
    def test_signal_breakpoints(self):
        live = LiveDesign()
        source = ("skell 1\nfx saturate warmth 2 on\nfx lowpass tone 1200 on\n"
                  "fx saturate muted 4 off")
        live.update(source)
        debug = SignalDebug(live, [.5, 0., float('nan')])
        name, before, after = debug.resume({"tone"})
        self.assertEqual(name, "tone")
        peak = math.tanh(1) / math.tanh(2)
        self.assertAlmostEqual(before[0], peak)
        pole = math.exp(-math.pi / 20)
        for i, value in enumerate(after):
            self.assertAlmostEqual(value, peak * (1 - pole) * pole**i)
        self.assertEqual(debug.step(), ("muted", after, after))
        self.assertIsNone(debug.step())
        live.update(source.replace("1200", "1500"))
        with self.assertRaises(SkellLangError):
            debug.resume(set())
        for samples in ([], [0.] * 4097):
            with self.assertRaises(SkellLangError):
                SignalDebug(live, samples)

    def test_edit_round_trip(self):
        source = ("skell 1\r\nknob t tone TONE 300 130 100 100\r\n"
                  "fx lowpass tone 5000 on # linked\r\n# gap\r\nfx saturate warmth 2 off")
        live = LiveDesign()
        original = live.update(source)
        self.assertEqual(live.locations["tone"], 3)
        changed = live.move("tone", 1)
        self.assertTrue(changed.endswith("on # linked"))
        self.assertEqual(live.scene, compile_source(changed))
        self.assertEqual(original["components"], live.scene["components"])
        self.assertEqual(compile_source(format_source(live.scene)), live.scene)
        self.assertEqual(live.move("tone", -1), source)
        self.assertEqual(live.scene, original)

    def test_failed_edit(self):
        live = LiveDesign()
        source = "skell 1\nfx lowpass tone 5000 on"
        live.update(source)
        with self.assertRaises(SkellLangError):
            live.update(source + "\nfx '")
        with self.assertRaises(SkellLangError):
            live.move("tone", 1)
        self.assertEqual(live.update(source), compile_source(source))
        with self.assertRaises(SkellLangError):
            read_design(Path("private.SKELLENC"))

    def test_token_parity(self):
        for raw in ["a b", "a\tb", "a\u00a0b", "a\\ b", "a #b", "'a b'", 'a "b"', "  ", "a\x1fb"]:
            self.assertEqual(_tokens(raw), shlex.split(raw, comments=True, posix=True))

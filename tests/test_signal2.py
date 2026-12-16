import unittest,json
from pathlib import Path
from skelllang import SkellLangError
from skelllang.signal2 import parse,manifest,compile_signal
ROOT=Path(__file__).resolve().parents[1]/"examples"
S=(ROOT/"Echo2.signal.skell").read_text()
C=(ROOT/"Echo2.controls.skell").read_text()
class Signal2Tests(unittest.TestCase):
    def test_typed_graph(self):
        g=parse(S,C)
        self.assertEqual(g.delay_cells,76804)
        self.assertEqual(g.controls[1].host_id,202)
        self.assertEqual(json.loads(manifest(g))["schema"],"skelly-signal-ir-2")
        self.assertEqual(compile_signal(S,C),compile_signal(S,C))
        self.assertIn("skelly_signal2_echo",compile_signal(S,C))
    def test_fail_closed(self):
        for s,c in ((S.replace("time and feedback","missing and feedback"),C),
                    (S.replace("time and feedback","time"),C),
                    (S,C.replace("to 0.95","to 1")),
                    (S,C.replace("to 100","to 251")),
                    (S.replace("through delay with time and feedback",("through delay with time and feedback\n"*4).strip()),C),
                    (S.replace("through gain with lift\n",""),C),
                    (S.replace("send stereo","send mono"),C),
                    (S.replace("2 echo","2 __evil"),C)):
            with self.subTest(s=s[:40]),self.assertRaises(SkellLangError):parse(s,c)

    def test_settled_control_fast_path(self):
        code=compile_signal(S,C)
        self.assertIn("if(moving_)",code)
        self.assertIn("moving_=pending",code)
        self.assertIn("pos>=whole?pos-whole:",code)
        self.assertNotIn("%768",code)

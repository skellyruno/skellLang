import unittest
from pathlib import Path
from unittest.mock import patch
from skelllang import SkellLangError, rune_ir
from skelllang.rune import compile_rune
from skelllang.build_session import RuneBuildSession

SOURCE=(Path(__file__).resolve().parents[1]/"examples/SkellRune.skell").read_text(encoding="utf-8")


class SessionTests(unittest.TestCase):
    def test_exact_outputs_and_reuse(self):
        expected={(target,opt):compile_rune(SOURCE,target,opt)
                  for target in ("wasm","wasm-batch","web","cpp","ir","realtime") for opt in (True,False)}
        with patch.object(rune_ir,"parse",wraps=rune_ir.parse) as parse:
            with patch.object(rune_ir,"optimize",wraps=rune_ir.optimize) as optimize:
                with RuneBuildSession(SOURCE) as session:
                    for _ in range(3):
                        for (target,opt),data in expected.items():
                            self.assertEqual(session.compile(target,opt),data)
                    self.assertEqual(parse.call_count,1)
                    self.assertEqual(optimize.call_count,1)
        with self.assertRaises(SkellLangError):session.compile()

    def test_invalid_target_and_source(self):
        with RuneBuildSession(SOURCE) as session:
            with self.assertRaises(SkellLangError):session.compile("bad")
            with self.assertRaises(SkellLangError):session.compile("wasm",1)
        with self.assertRaises(SkellLangError):RuneBuildSession("not a program")

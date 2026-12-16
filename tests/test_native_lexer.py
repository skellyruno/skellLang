import random
import unittest
from skelllang import SkellLangError
from skelllang.rune_parser import tokenize, tokenize_reference, _native_tokenize

def fail(message):
    raise SkellLangError(message)

class LexerTests(unittest.TestCase):
    def test_reference_parity(self):
        rng=random.Random(523)
        samples=["","0","1.",".5","a_2 <= 2.5","a != b","x == 0",
                 "a"*512,"1 "*128,"1 "*129,"1 "*128+"!","1 "*129+"!",
                 "é","a\x00b","x\ud800","x\u00a0y","x\nz"]
        alphabet="abcABC_09. +-*/<>=!(),\t\né"
        samples += ["".join(rng.choice(alphabet) for _ in range(rng.randrange(150)))
                    for _ in range(2000)]
        def outcome(fn,s):
            try:return ("ok",fn(s,fail))
            except SkellLangError as exc:return ("error",str(exc))
        for s in samples:
            self.assertEqual(outcome(tokenize,s),outcome(tokenize_reference,s),repr(s))

    def test_native_adapter(self):
        if _native_tokenize is None:self.skipTest("portable source installation")
        self.assertEqual(_native_tokenize("when x <= 2 then .5 otherwise 1"),
                         ["when","x","<=","2","then",".5","otherwise","1"])

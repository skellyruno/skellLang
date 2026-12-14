import random
import unittest
from skelllang import SkellLangError
from skelllang import rune_parser as p
from skelllang.rune_ir import Function
from skelllang.typed_ir import Expr

def fail(message):raise SkellLangError(message)

class NativeExpressionTests(unittest.TestCase):
    def test_parser_differential(self):
        if p._native_parse is None:self.skipTest("portable installation")
        scope={"x":"number","y":"number","flag":"truth"}
        functions={"blend":Function("blend",(("a","number"),("b","number")),"number",(),Expr("local","number",value="a"))}
        rng=random.Random(402)
        def gen(depth):
            if depth==0:return rng.choice(["x","y","0","-0",".25","2.5"])
            return rng.choice(["("+gen(depth-1)+")","-"+gen(depth-1),
                "abs("+gen(depth-1)+")","blend("+gen(depth-1)+","+gen(depth-1)+")",
                "("+gen(depth-1)+rng.choice(["+","-","*","/"])+gen(depth-1)+")"])
        samples=["x+y*2","-x/y","x - -0","blend(x,root(y))",
                 "flag","when flag then x otherwise y","x < y","x and y",
                 "not flag and x <= y","when x == y then true otherwise false",
                 "+flag","+x","x < y < 2","true == false","true < false","not x","when x then 1 otherwise 2",
                 "when flag then true otherwise 1","flag or false and true","not x == y",
                 "x +","x + z","0.0000000000","blend(x,)","abs()",
                 "0x10","x\u00a0y","x\ud800","(" * 25 + "x" + ")" * 25,
                 "+".join(["x"]*33)]
        samples += [gen(rng.randrange(1,5)) for _ in range(1500)]
        def outcome(fn,s):
            try:return ("ok",fn(s,scope,functions,fail))
            except SkellLangError as exc:return ("error",str(exc))
        for s in samples:self.assertEqual(outcome(p.parse_expression,s),outcome(p.parse_expression_reference,s),repr(s))
        self.assertIsNotNone(p._native_expression("blend(x,y)*2",scope,functions))
        self.assertIsNotNone(p._native_expression("when flag then x otherwise y",scope,functions))
        self.assertIsNone(p._native_expression("x and y",scope,functions))
        self.assertIsNotNone(p._native_expression("not flag or x <= y",scope,functions))

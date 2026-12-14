"""Measure lexer and full frontend separately, with native parity."""
import statistics
import time
from pathlib import Path
from skelllang import SkellLangError
from skelllang import rune_parser
from skelllang.rune import compile_rune

def fail(message):raise SkellLangError(message)

def main():
    native=rune_parser._native_tokenize
    native_parse=rune_parser._native_parse
    if native is None or native_parse is None:raise RuntimeError("native compiler component not built")
    source=(Path(__file__).resolve().parents[1]/"examples/RuneFlash.skell").read_text(encoding="utf-8")
    expressions=["x + v * dt","advance(a, v, dt)","when x <= 2 then .5 otherwise 1",
                 " + ".join(["x * 0.25"]*18)]
    for expr in expressions:
        assert native(expr)==rune_parser.tokenize_reference(expr,fail)
    expected=compile_rune(source,"wasm-simd")
    results=[[],[]];full=[[],[]]
    try:
        for trial in range(9):
            for mode in (0,1) if trial%2==0 else (1,0):
                rune_parser._native_tokenize=native if mode else None
                rune_parser._native_parse=native_parse if mode else None
                start=time.perf_counter()
                for _ in range(3000):
                    for e in expressions:rune_parser.tokenize(e,fail)
                results[mode].append(time.perf_counter()-start)
                start=time.perf_counter()
                for _ in range(80):assert compile_rune(source,"wasm-simd")==expected
                full[mode].append(time.perf_counter()-start)
    finally:
        rune_parser._native_tokenize=native
        rune_parser._native_parse=native_parse
    a,b=map(statistics.median,results);c,d=map(statistics.median,full)
    print("Native lexer reference %.6f s native %.6f s speedup %.3fx"%(a,b,a/b))
    print("Full uncached compiler reference %.6f s native %.6f s speedup %.3fx"%(c,d,c/d))

if __name__=="__main__":main()

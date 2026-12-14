"""Measure actual cold vs reused multi-target builds; no timing pass gate."""
import statistics
import time
from pathlib import Path
from skelllang.rune import compile_rune
from skelllang.build_session import RuneBuildSession

source=(Path(__file__).resolve().parents[1]/"examples/SkellRune.skell").read_text(encoding="utf-8")
targets=("wasm","web","cpp","ir","realtime")
expected=[compile_rune(source,t) for t in targets]
cold=[];warm=[]
with RuneBuildSession(source) as session:
    assert [session.compile(t) for t in targets]==expected
    for trial in range(9):
        for cached in (False,True) if trial%2==0 else (True,False):
            start=time.perf_counter()
            for _ in range(40):
                result=[session.compile(t) if cached else compile_rune(source,t) for t in targets]
                assert result==expected
            elapsed=time.perf_counter()-start
            (warm if cached else cold).append(elapsed)
print("Repeated unchanged 5-target compiler batches: cold %.6f s, session %.6f s, %.2fx" %
      (statistics.median(cold),statistics.median(warm),statistics.median(cold)/statistics.median(warm)))

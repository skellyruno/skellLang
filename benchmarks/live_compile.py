from time import perf_counter_ns
from statistics import median
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from skelllang.live import LiveDesign
from skelllang import compile_source
import importlib.util

def measure(baseline):
    spec = importlib.util.spec_from_file_location("skelllang.baseline", baseline)
    old = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(old)
    source = Path("examples/SkellWarmth.skell").read_text(encoding="utf8")
    samples = [source, source.replace("8500", "8501")]
    funcs = [old.compile_source, compile_source, LiveDesign().update]
    times = {fn: [] for fn in funcs}
    for fn in funcs:
        for x in samples:
            assert fn(x) == old.compile_source(x)
    for trial in range(12):
        for fn in funcs:
            start = perf_counter_ns()
            for _ in range(40):
                for x in samples:
                    fn(x)
            times[fn].append((perf_counter_ns()-start)/80000)
        funcs.append(funcs.pop(0))
    for fn, values in times.items():
        print(fn.__module__, round(median(values), 2), "us per edit")

if __name__ == "__main__":
    measure(sys.argv[1])

"""Offline discovery and held-out validation of owned zero-state FIR fixtures."""
from dataclasses import dataclass
import math
from concurrent.futures import ThreadPoolExecutor

MAX_TAPS = 64
MAX_SAMPLES = 8192


def samples(values, limit=MAX_SAMPLES):
    if not isinstance(values, (tuple, list)) or not 1 <= len(values) <= limit:
        raise ValueError('invalid sample count')
    if any(type(v) not in (int, float) or abs(v) > 16 or not math.isfinite(v) for v in values):
        raise ValueError('expected finite bounded samples')
    return tuple(float(v) for v in values)


@dataclass(frozen=True)
class FIRModel:
    taps: tuple[float, ...]

    def __post_init__(self):
        object.__setattr__(self, 'taps', samples(self.taps, MAX_TAPS))

    def predict(self, signal):
        x = samples(signal)
        return tuple(sum(self.taps[k] * x[i-k] for k in range(min(i+1,len(self.taps)))) for i in range(len(x)))

    def manifest(self):
        return {'schema':'skell.fir-model.v1','taps':list(self.taps),'initial_state':'zero','precision':'binary64'}


def discover(impulse_response):
    """Identify FIR taps from a unit impulse; require a quiet observed tail."""
    y = samples(impulse_response)
    if len(y) <= MAX_TAPS or any(y[MAX_TAPS:]):
        raise ValueError('FIR support not established by observed tail')
    taps = list(y[:MAX_TAPS])
    while len(taps) > 1 and taps[-1] == 0:
        taps.pop()
    return FIRModel(tuple(taps))


def qualify(model, signal, observed, *, atol=1e-12):
    if not isinstance(model,FIRModel) or not math.isfinite(atol) or not 0 <= atol <= 1e-6:
        raise ValueError('invalid model or tolerance')
    y = samples(observed)
    prediction = model.predict(signal)
    if len(y) != len(prediction):
        raise ValueError('length mismatch')
    error = max(abs(a-b) for a,b in zip(prediction,y))
    return {'samples':len(y),'max_abs_error':error,'passed':error <= atol,
            'scope':'finite held-out observations; not universal equivalence'}


def qualify_batch(model, cases, workers=1):
    """Bounded ordered batch; threads are optional, not a speed claim."""
    if type(workers) is not int or not 1 <= workers <= 8 or not isinstance(cases,(list,tuple)) or not 1 <= len(cases) <= 32:
        raise ValueError('invalid batch budget')
    def evaluate(case):
        return qualify(model,*case)
    if workers == 1:
        return [evaluate(case) for case in cases]
    with ThreadPoolExecutor(max_workers=workers) as executor:
        return list(executor.map(evaluate,cases))

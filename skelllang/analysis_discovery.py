"""Bounded offline identification of owned audio DSP from measured samples.
Optional NumPy research dependency; no executable or source-code analysis.
"""
import json
import time
import numpy as np

MAX_SAMPLES = 2048
TOL = 1e-9


def vector(values):
    if not isinstance(values, (list, tuple)) or not 128 <= len(values) <= MAX_SAMPLES:
        raise ValueError('expected 128..2048 samples')
    if any(type(v) not in (float, int) or abs(v) > 16 for v in values):
        raise ValueError('invalid sample')
    a = np.asarray(values, dtype=np.float64)
    if not np.isfinite(a).all():
        raise ValueError('nonfinite sample')
    return a


def lag(x, k):
    return x if k == 0 else np.pad(x[:-k], (k, 0))


def simulate(x, b, a, cubic=0.):
    y = np.zeros(len(x))
    for k, c in enumerate(b):
        y[k:] += c*x[:len(x)-k]
    if cubic:
        y += cubic*x**3
    if len(a):
        for i in range(len(x)):
            for k, c in enumerate(a, 1):
                if i >= k:
                    y[i] += c*y[i-k]
    return y


def discover(x_values, y_values):
    x, y = vector(x_values), vector(y_values)
    if x.shape != y.shape:
        raise ValueError('length mismatch')
    split = len(x)*3//4
    candidates = [(n,0,False) for n in (1,2,4,8,16,32,64)]
    candidates += [(n,p,False) for p in (1,2) for n in (1,2,4)]
    candidates.append((1,0,True))
    tried = 0
    for n,p,cubic in sorted(candidates, key=lambda z: (sum(z), z[1], z[2])):
        if split < 2*(n+p+int(cubic)):
            continue
        cols = [lag(x,k) for k in range(n)] + [lag(y,k) for k in range(1,p+1)]
        if cubic:
            cols.append(x**3)
        design = np.column_stack(cols)
        coeff, _, rank, sv = np.linalg.lstsq(design[:split], y[:split], rcond=1e-10)
        tried += 1
        if rank != design.shape[1] or sv[-1] < sv[0]*1e-9 or not np.isfinite(coeff).all():
            continue
        b, a = coeff[:n], coeff[n:n+p]
        c = float(coeff[-1]) if cubic else 0.
        # Conservative sufficient contraction bound, not a complete stability test.
        if np.sum(np.abs(a)) >= .95 or np.max(np.abs(coeff)) > 16:
            continue
        predicted = simulate(x,b,a,c)
        error = float(np.max(np.abs(predicted-y)))
        if error <= TOL:
            return {'status':'candidate','family':'cubic' if cubic else ('iir' if p else 'fir'),
                    'b':b.tolist(),'feedback':a.tolist(),'cubic':c,
                    'max_observed_error':error,'candidates_tried':tried}
    return {'status':'abstain','candidates_tried':tried}


if __name__ == '__main__':
    import sys
    for line in sys.stdin:
        t = time.process_time_ns()
        try:
            row = json.loads(line)
            result = discover(row['x'],row['y'])
        except (ValueError, KeyError, TypeError, np.linalg.LinAlgError):
            result = {'status':'invalid'}
        result['cpu_ns'] = time.process_time_ns()-t
        print(json.dumps(result,allow_nan=False),flush=True)

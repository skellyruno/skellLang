"""Single-threaded library control for SkellTensorScheduleSmoke."""
import os
for key in ("OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS", "OMP_NUM_THREADS"):
    os.environ[key] = "1"
import time
import numpy as np

def data(m, n, x):
    values = []
    for _ in range(m*n):
        x = (x*1664525+1013904223) % 2**32
        values.append(((x >> 24) % 127-63)/67.)
    return np.array(values).reshape(m,n)

a,b,c = data(28,29,17),data(29,35,31),data(28,35,11)
c[0,0] = .25
p,r,out = [np.empty_like(c) for _ in range(3)]

def check(v):
    if not (-1e100 <= v.min() and v.max() <= 1e100):
        raise ValueError

def run():
    check(a)
    check(b)
    check(c)
    np.matmul(a,b,out=p)
    check(p)
    np.add(p,c,out=r)
    check(r)
    np.maximum(0.,r,out=r)
    check(r)
    np.add(p,r,out=r)
    check(r)
    np.copyto(out,r)

run()
times=[]
error=0.
for i in range(31):
    a[0,0]=i/31.
    ref=np.zeros_like(c)
    for k in range(29):
        ref += a[:,k:k+1]*b[k:k+1,:]
    ref += np.maximum(0.,ref+c)
    start=time.perf_counter_ns()
    for _ in range(16):
        run()
    times.append((time.perf_counter_ns()-start)/16000.)
    error=max(error,np.max(np.abs(ref-out)))
    np.testing.assert_allclose(ref,out,rtol=0,atol=1e-12)
print(np.__version__,np.__config__.CONFIG["Build Dependencies"]["blas"]["name"],np.sort(times)[[15,29]],error)

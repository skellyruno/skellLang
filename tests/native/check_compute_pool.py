"""Two persistent process workers, exact native parity and fault recovery."""
import ctypes
import json
import os
import random
import signal
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from skelllang.compute_pool import ComputePool

SOURCE='''skelly rune 2
skell recipe step with state as number, i as number, offset as number yields number
skell let x = (i+offset)/1024
skell return state+4/(1+x*x)/1024
skell end
skell recipe integrate with count as number, offset as number yields number
skell return fold step over count from 0 with offset
skell end
reveal integrate
awaken
'''

def reference(n,o):
    a=0.
    for i in range(int(n)):
        x=(i+o)/1024;a=a+4/(1+x*x)/1024
    return a


def main(compiler,out=None):
    rng=random.Random(40019)
    with tempfile.TemporaryDirectory(prefix='skell-pool-test-') as tmp:
        p=Path(tmp);src=p/'input.skell';src.write_text(SOURCE);ir=p/'input.ll';lib=p/'kernel.so'
        subprocess.run([compiler,'compile',str(src),str(ir)],check=True,timeout=30)
        subprocess.run(['clang','-O3','-ffp-contract=off','-shared','-fPIC',str(ir),'-o',str(lib)],check=True,timeout=30)
        dll=ctypes.CDLL(str(lib));native=dll.sk_integrate;native.argtypes=[ctypes.c_double]*2;native.restype=ctypes.c_double
        rows=[(float(rng.randrange(1025)),rng.uniform(-2e6,2e6)) for _ in range(1024)]
        ref=[reference(*r) for r in rows];assert [native(*r) for r in rows]==ref
        with ComputePool(lib,'sk_integrate',2,workers=2,timeout=1.) as pool:
            pids=[w.process.pid for w in pool.workers];assert len(set(pids))==2 and os.getpid() not in pids
            assert pool.run(rows)==ref
            # Crash a ready worker and require exact replay on replacement.
            pool.workers[0].process.kill();pool.workers[0].process.join(2)
            assert pool.run(rows)==ref and pool.workers[0].restarts==1 and pool.workers[0].process.pid!=pids[0]
            # Freeze another worker; deadline must replace it without partial output.
            old=pool.workers[1].process.pid;os.kill(old,signal.SIGSTOP)
            assert pool.run(rows)==ref and pool.workers[1].restarts==1 and pool.workers[1].process.pid!=old
            assert pool.run([])==[]
            for bad in [[(1,)],[(1,float('nan'))],[(True,1)]]:
                try:pool.run(bad)
                except ValueError:pass
                else:raise AssertionError('invalid input admitted')
            # A permanently invalid native count traps twice and fails closed.
            try:pool.run([(1025.,0.)])
            except RuntimeError:pass
            else:raise AssertionError('invalid count accepted')
            assert pool.run(rows)==ref
        print('PASS 1024 independent reference cases, two worker processes, crash and deadline replay; invalid chunks fail closed',flush=True)
        workload=[(1024.,rng.uniform(-2.,2.)) for _ in range(32768)]
        expected=[native(*r) for r in workload];timing=[]
        with ComputePool(lib,'sk_integrate',2,workers=1) as one, ComputePool(lib,'sk_integrate',2,workers=2) as two:
            funcs=[lambda:[native(*r) for r in workload],lambda:one.run(workload),lambda:two.run(workload)]
            for trial in range(9):
                order=list(range(3));rng.shuffle(order)
                for i in order:
                    start=time.perf_counter();result=funcs[i]();elapsed=time.perf_counter()-start
                    assert result==expected
                    if trial>=2:timing.append({'round':trial-2,'backend':['sequential','one worker','two workers'][i],'seconds':elapsed})
        med={b:statistics.median(r['seconds'] for r in timing if r['backend']==b) for b in ('sequential','one worker','two workers')}
        print('Same-host 32768-case medians',med,flush=True)
        if out:Path(out).write_text(json.dumps({'medians':med,'runs':timing},indent=2))

if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()),sys.argv[2] if len(sys.argv)>2 else None)

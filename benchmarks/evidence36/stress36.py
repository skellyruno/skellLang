from pathlib import Path
import sys,random,json,tempfile,subprocess
root=Path(__file__).resolve().parent
sys.path[:0]=[str(root/'lang'),str(root/'lang/tests/native')]
from benchmarks.periodic_orbit import PeriodicOrbit
from qualify_linear import powers,reference,NODE
rng=random.Random(361110)
with tempfile.TemporaryDirectory() as d:
 d=Path(d)
 for a in [3,5,6,65537,2147483649,4294967295]+[rng.getrandbits(32) for _ in range(6)]:
  for shift in (29,30,31):
   c=1<<shift
   expr=(f'{a}*x+y',f'y+{c}')
   matrix=powers([[a,1,0],[0,1,c],[0,0,1]])
   o=PeriodicOrbit(expr,geometric=True)
   cases=[]
   for n in list(range(32))+[2**32-1,2**31]+[rng.getrandbits(32) for _ in range(256)]:
    state=[rng.getrandbits(32),rng.getrandbits(32)]
    cases.append([n,state,reference(matrix,state+[1],n)[:2]])
   fixture=d/'cases.json';fixture.write_text(json.dumps(cases))
   for table in (False,True):
    f=d/f'{a}-{shift}-{table}.skell'
    f.write_text(o.emit(table))
    ws=f.with_suffix('.wasm')
    subprocess.run([root/'verified35/skell.exe','compile',f,ws],check=True,timeout=30)
    r=subprocess.check_output(['node','-e',NODE,ws,fixture],text=True,timeout=30)
    print(json.dumps(dict(expr=expr,certificate=o.certificate(),table=table,result=r.strip())),flush=True)

import sys,random,json,csv,ctypes
from pathlib import Path
sys.path.insert(0,'lang/tests/native')
from orbit_cases import native
from qualify_linear import powers,reference
matrix=powers([[5,1],[0,-1]])
p=Path('native36b')
summary={}
for name in ['table','lut4','lut8','flat','flat8']:
 rng=random.Random(36951)
 engine=native(p/(name+'.ll'))
 val=ctypes.c_double
 f=ctypes.CFUNCTYPE(val,val,val,val)(engine.get_function_address('sk_table0'))
 for j in range(8192):
  n=j if j<128 else rng.getrandbits(32)
  x,y=rng.getrandbits(32),rng.getrandbits(32)
  assert f(n,x,y)==reference(matrix,[x,y],n)[0]
 summary[name]=8192
print(summary)
ref={r['steps']:int(r['checksum']) for r in csv.DictReader(open('lang/benchmarks/geometric_run1.csv'))}
for path in p.glob('strong_*.csv'):
 rows=list(csv.DictReader(path.open()))
 assert len(rows)==330 and all(int(r['checksum'])==ref[r['steps']]*8 for r in rows)
 print(path.name,len(rows))

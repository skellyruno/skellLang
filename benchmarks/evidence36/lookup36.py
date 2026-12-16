"""Experimental, exact frozen challenge IR only. Run in VS x64 prompt after build."""
from pathlib import Path
import hashlib,subprocess,sys
root=Path(__file__).resolve().parent
sys.path.insert(0,str(root/'lang/tests/native'))
from orbit_cases import native
base=root/'native36b'
text=(base/'table.ll').read_bytes()
assert hashlib.sha256(text).hexdigest()=='0414430b08d8b2c6c7c5089e9be7a6d6768c05c4713e16957cee2040e7499772'
text=text.decode().replace('\r\n','\n')
head,tail=text.split('define internal i64 @sk_pow0(i64 %a0) {')
tail=tail.split('\n}',1)[1]
for bits in [4,8]:
 declarations=[]
 body=['define internal i64 @sk_pow0(i64 %a0) {','entry:']
 size=1<<bits
 for i in range(32//bits):
  values=', '.join('i64 '+str(pow(5,k<<(bits*i),1<<64)) for k in range(size))
  declarations.append(f'@lut{i} = private unnamed_addr constant [{size} x i64] [{values}], align 64')
  body.extend([f'  %shift{i} = lshr i64 %a0, {bits*i}',f'  %idx{i} = and i64 %shift{i}, {size-1}',
               f'  %ptr{i} = getelementptr inbounds [{size} x i64], ptr @lut{i}, i64 0, i64 %idx{i}',
               f'  %v{i} = load i64, ptr %ptr{i}, align 8'])
 acc='%v0'
 for i in range(1,32//bits):
  body.append(f'  %m{i} = mul i64 {acc}, %v{i}')
  acc=f'%m{i}'
 body.extend(['  ret i64 '+acc,'}'])
 f=base/f'lut{bits}.ll'
 f.write_text(head+'\n'.join(declarations+body)+tail)
 native(f,f.with_suffix('.obj'))
 exe=base/f'lut{bits}.exe'
 subprocess.run(['link','/nologo','bench_geometric.obj','scalar.obj','prior.obj',f'lut{bits}.obj','/OUT:'+exe.name],cwd=base,check=True)
 for run in [1,2]:
  csv=base/f'lut{bits}_run{run}.csv'
  with csv.open('wb') as out:subprocess.run([exe],stdout=out,check=True)
  subprocess.run([sys.executable,root/'lang/benchmarks/check_geometric.py',csv],check=True)

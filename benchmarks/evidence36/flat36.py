from pathlib import Path
import subprocess
root=Path(__file__).resolve().parent
d=root/'native36b'
s=(d/'table.skell').read_text()
a=s.index('skell if rem ==')
b=s.index('skell return lo32(out)',a)
src=s[:a]+"""skell let residue = pack64(0,1)+rem*pack64(0,4)
skell let blocks = shr64(scale-residue,pack64(0,3))*pack64(0,add32(mul32(43690,65536),43691))
skell set out = out+blocks*block0(vx,vy)+rem*weighted0_1(vx,vy)
"""+s[b:]
(d/'flat.skell').write_text(src)
subprocess.run([root/'verified35/skell.exe','compile',d/'flat.skell',d/'flat.ll'],check=True)
plain=(d/'flat.ll').read_text()
lookup=(d/'lut8.ll').read_text()
a=plain.index('define internal i64 @sk_pow0')
b=plain.index('define internal i64 @sk_block0')
lo=lookup.index('@lut0 =')
hi=lookup.index('define internal i64 @sk_block0')
assert plain[:a]==lookup[:lo]
(d/'flat8.ll').write_text(plain[:a]+lookup[lo:hi]+plain[b:])
import sys
sys.path.insert(0,str(root/'lang/tests/native'))
from orbit_cases import native
for name in ['flat','flat8']:
 native(d/(name+'.ll'),d/(name+'.obj'))

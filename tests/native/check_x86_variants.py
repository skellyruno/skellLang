"""Mixed-ISA lowering regression: actual native compiler, baseline target, safe calls."""
import ctypes as C
import platform
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SOURCE = '''skelly rune 2
skell function advance with state as number, target as number, coefficient as number yields number
skell return state + (target-state)*coefficient
skell end
reveal advance
awaken
'''
FEATURES = '+avx,+avx2,+avx512f,+avx512vl'


def main():
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        print('SKIP: Linux x86-64 required'); return
    compiler = Path(sys.argv[1]).resolve(strict=True)
    clang = shutil.which('clang')
    if not clang:
        print('SKIP: Clang required'); return
    flags = set(re.search(r'^flags\s*:\s*(.*)$', Path('/proc/cpuinfo').read_text(), re.M).group(1).split())
    rng = random.Random(171216)
    count = 0
    with tempfile.TemporaryDirectory() as temp:
        d = Path(temp); src = d/'advance.skell'; ir = d/'advance.ll'; src.write_text(SOURCE)
        subprocess.run([str(compiler), 'compile', str(src), str(ir), '--x86-variants'], check=True, capture_output=True, timeout=30)
        text = ir.read_text()
        match = re.search(r'^define void @skell_uniform_advance_avx512\([^\n]*\) "target-features"="([^"]+)"', text, re.M)
        if not match or match.group(1) != FEATURES:
            raise AssertionError('AVX-512 lowering feature contract incomplete')
        for target in ('x86-64', 'x86-64-v3'):
            libpath = d/(target+'.so')
            subprocess.run([clang,'-O3','-march='+target,'-ffp-contract=off','-shared','-fPIC',str(ir),'-o',str(libpath)],check=True,capture_output=True,timeout=60)
            # The v3 module can use any v3 instruction, even in its generic symbol.
            if target == 'x86-64-v3' and not {'avx','avx2','bmi1','bmi2','f16c','fma','abm','movbe','xsave'}.issubset(flags):
                continue
            lib = C.CDLL(str(libpath))
            names = ['skell_uniform_advance']
            if {'avx','avx2'}.issubset(flags): names.append('skell_uniform_advance_avx2')
            if {'avx','avx2','avx512f','avx512vl'}.issubset(flags): names.append('skell_uniform_advance_avx512')
            for name in names:
                fn = getattr(lib,name); ptr = C.POINTER(C.c_double); fn.argtypes=[C.c_int64,ptr,ptr,ptr,C.c_double];fn.restype=None
                for n in (0,1,3,4,7,8,9,31,32,33,63,64,65,8191,8192):
                    a=[rng.uniform(-2,2) for _ in range(n)];b=[rng.uniform(-2,2) for _ in range(n)]
                    if n:a[0]=-0.;b[0]=0.
                    arr=C.c_double*(n+1); aa=arr(*a,123.);bb=arr(*b,456.);out=arr(*([0.]*n),789.)
                    for c in (-0., .375, 1.):
                        fn(n,out,aa,bb,c)
                        expected=arr(*[x+(y-x)*c for x,y in zip(a,b)],789.)
                        assert bytes(out)==bytes(expected),(target,name,n,c)
                        count+=1
                aa=(C.c_double*2)(2.**140,-2.**140);bb=(C.c_double*2)(2.**139,2.**139);out=(C.c_double*2)();fn(2,out,aa,bb,.5)
                assert bytes(out)==bytes((C.c_double*2)(*[x+(y-x)*.5 for x,y in zip(aa,bb)]));count+=1
            print(target, 'compiled and tested', ', '.join(names))
    print('Bitwise cases:', count)


if __name__ == '__main__':main()

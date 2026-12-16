"""Owned DSP throughput benchmark: full Rune LLVM compiler vs SSE2/AVX2/AVX-512 assembly.
Linux x86-64, x86-64-v4 CPU, Clang; disjoint buffers, ordered non-FMA binary64.
Optional --ir performs a separately labeled backend-only smoke, not a compiler run.
"""
import argparse
import ctypes as C
import json
import os
from pathlib import Path
import platform
import random
import statistics
import subprocess
import tempfile
import time

SOURCE = '''skelly rune 1
skell function advance with state as number, target as number, coefficient as number yields number
skell return state + (target-state)*coefficient
skell end
reveal advance
awaken
'''
ASM = r'''
.text
.globl asm_scalar
.type asm_scalar,@function
asm_scalar:
    test %rdi,%rdi
    jle 2f
    xor %rax,%rax
1:
    movsd (%rdx,%rax,8),%xmm1
    movsd (%rcx,%rax,8),%xmm2
    subsd %xmm1,%xmm2
    mulsd %xmm0,%xmm2
    addsd %xmm1,%xmm2
    movsd %xmm2,(%rsi,%rax,8)
    inc %rax
    cmp %rdi,%rax
    jb 1b
2:  ret
.size asm_scalar,.-asm_scalar
.globl asm_avx2
.type asm_avx2,@function
asm_avx2:
    test %rdi,%rdi
    jle 5f
    vbroadcastsd %xmm0,%ymm4
    xor %rax,%rax
    mov %rdi,%r8
    and $-4,%r8
    je 4f
3:
    vmovupd (%rdx,%rax,8),%ymm1
    vmovupd (%rcx,%rax,8),%ymm2
    vsubpd %ymm1,%ymm2,%ymm2
    vmulpd %ymm4,%ymm2,%ymm2
    vaddpd %ymm1,%ymm2,%ymm2
    vmovupd %ymm2,(%rsi,%rax,8)
    add $4,%rax
    cmp %r8,%rax
    jb 3b
4:
    cmp %rdi,%rax
    jae 5f
    vmovsd (%rdx,%rax,8),%xmm1
    vmovsd (%rcx,%rax,8),%xmm2
    vsubsd %xmm1,%xmm2,%xmm2
    vmulsd %xmm0,%xmm2,%xmm2
    vaddsd %xmm1,%xmm2,%xmm2
    vmovsd %xmm2,(%rsi,%rax,8)
    inc %rax
    jmp 4b
5:  vzeroupper
    ret
.size asm_avx2,.-asm_avx2

.globl asm_avx512
.type asm_avx512,@function
asm_avx512:
    test %rdi,%rdi
    jle 9f
    vbroadcastsd %xmm0,%zmm4
    xor %rax,%rax
    mov %rdi,%r8
    and $-8,%r8
    je 8f
7:
    vmovupd (%rdx,%rax,8),%zmm1
    vmovupd (%rcx,%rax,8),%zmm2
    vsubpd %zmm1,%zmm2,%zmm2
    vmulpd %zmm4,%zmm2,%zmm2
    vaddpd %zmm1,%zmm2,%zmm2
    vmovupd %zmm2,(%rsi,%rax,8)
    add $8,%rax
    cmp %r8,%rax
    jb 7b
8:
    cmp %rdi,%rax
    jae 9f
    vmovsd (%rdx,%rax,8),%xmm1
    vmovsd (%rcx,%rax,8),%xmm2
    vsubsd %xmm1,%xmm2,%xmm2
    vmulsd %xmm0,%xmm2,%xmm2
    vaddsd %xmm1,%xmm2,%xmm2
    vmovsd %xmm2,(%rsi,%rax,8)
    inc %rax
    jmp 8b
9:  vzeroupper
    ret
.size asm_avx512,.-asm_avx512
.section .note.GNU-stack,"",@progbits
'''

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--ir',type=Path)
    p.add_argument('--output',type=Path,required=True)
    args=p.parse_args()
    if platform.system()!='Linux' or platform.machine()!='x86_64' or not all(' '+flag+' ' in Path('/proc/cpuinfo').read_text() for flag in ('avx2','avx512f','avx512bw','avx512cd','avx512dq','avx512vl')):
        p.error('Linux x86-64 with AVX-512 required')
    if hasattr(os,'sched_getaffinity'):
        os.sched_setaffinity(0,{min(os.sched_getaffinity(0))})
    mode='full-compiler'
    if args.ir:
        ir=args.ir.read_bytes();mode='backend-only-supplied-ir'
    else:
        from skelllang.rune import compile_rune
        ir=compile_rune(SOURCE,'kernel-llvm-f64')
    rng=random.Random(141216)
    result={'mode':mode,'source':SOURCE,'flags':['-O3','-march=x86-64-v4','-ffp-contract=off'],'scope':'disjoint buffers; ordered binary64; one CPU; wall median of native repeated calls, including indirect-call overhead','cases':[]}
    result['clang']=subprocess.check_output(['clang','--version'],text=True).splitlines()[0]
    result['cpu']=next(x.split(':',1)[1].strip() for x in Path('/proc/cpuinfo').read_text().splitlines() if x.startswith('model name'))
    with tempfile.TemporaryDirectory() as d:
        d=Path(d);(d/'skell.ll').write_bytes(ir);(d/'baseline.s').write_text(ASM)
        (d/'repeat.c').write_text('typedef void (*kernel)(long,double*,const double*,const double*,double);\nvoid repeat(kernel f,long loops,long n,double *out,const double *a,const double *b,double c){for(long i=0;i<loops;++i) f(n,out,a,b,c); }\n')
        subprocess.run(['clang',*result['flags'],'-shared','-fPIC',str(d/'skell.ll'),str(d/'baseline.s'),str(d/'repeat.c'),'-o',str(d/'all.so')],check=True,capture_output=True)
        lib=C.CDLL(str(d/'all.so'));names=['skell_uniform_advance','asm_scalar','asm_avx2','asm_avx512']; funcs=[getattr(lib,n) for n in names]
        repeat_fn=lib.repeat;repeat_fn.argtypes=[C.c_void_p,C.c_long,C.c_long]+[C.POINTER(C.c_double)]*3+[C.c_double];repeat_fn.restype=None
        for fn in funcs:
            fn.argtypes=[C.c_int64]+[C.POINTER(C.c_double)]*3+[C.c_double];fn.restype=None
        for n in (0,1,3,4,5,7,8,9,63,64,65,8191,8192,262144):
            arr=C.c_double*max(1,n);a=arr(*[rng.uniform(-1,1) for _ in range(n)]);b=arr(*[rng.uniform(-1,1) for _ in range(n)]);out=arr();c=.375
            if n:a[0]=-0.;b[0]=0.
            expected=arr(*[a[i]+(b[i]-a[i])*c for i in range(n)])
            for fn in funcs:
                fn(n,out,a,b,c)
                if bytes(out)!=bytes(expected):raise AssertionError(f'parity failure {n} {fn.__name__}')
            if n not in (64,8192,262144):continue
            loops=max(32,8_000_000//n);samples={k:[] for k in names}
            for repeat in range(9):
                order=list(range(len(funcs)));rng.shuffle(order)
                for k in order:
                    fn=funcs[k]
                    start=time.perf_counter_ns()
                    repeat_fn(C.cast(fn,C.c_void_p),loops,n,out,a,b,c)
                    samples[names[k]].append((time.perf_counter_ns()-start)/loops/n)
            result['cases'].append({'n':n,'loops':loops,'ns_per_sample_median':{k:statistics.median(v) for k,v in samples.items()},'all_runs_ns_per_sample':samples})
    result['parity']='all 14 workload lengths bitwise matched Python ordered arithmetic'
    args.output.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
if __name__=='__main__':main()

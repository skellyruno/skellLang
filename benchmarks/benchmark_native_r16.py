"""Benchmark trusted native Rune 2 CLI against assembly, Linux x86-64-v4."""
import argparse, ctypes as C, hashlib, json, os, random, statistics, subprocess, tempfile, time
from pathlib import Path
from benchmark_assembly_r15 import ASM, SOURCE
WRAPPER=r'''
#include <math.h>
typedef void (*kernel)(long,double*,const double*,const double*,double);
extern void asm_avx2(long,double*,const double*,const double*,double);
extern void asm_avx512(long,double*,const double*,const double*,double);
extern double sk_advance(double,double,double);
void repeat(kernel f,long loops,long n,double *out,const double *a,const double *b,double c){for(long i=0;i<loops;++i) f(n,out,a,b,c);}
#define GUARD(name,fn) void name(long n,double *out,const double *a,const double *b,double c){ \
 if(n<=0)return; int ok=fabs(c)<=0x1p128; \
 for(long i=0;i<n;i++) ok &= (fabs(a[i])<=0x1p128) & (fabs(b[i])<=0x1p128); \
 if(ok){fn(n,out,a,b,c);return;} \
 for(long i=0;i<n;i++){double v=a[i]+(b[i]-a[i])*c;if(!isfinite(v))__builtin_trap();out[i]=v;} }
GUARD(checked_avx2,asm_avx2)
GUARD(checked_avx512,asm_avx512)
void state_skell(long n,double *out,const double *a,const double *b,double c){
 if(n<=0)return;double s=a[0];for(long i=0;i<n;i++){s=sk_advance(s,b[i],c);out[i]=s;}}
'''
STATE_ASM=r'''
.text
.globl state_asm
.type state_asm,@function
state_asm:
 test %rdi,%rdi
 jle 2f
 movsd (%rdx),%xmm1
 xor %rax,%rax
1:
 movsd (%rcx,%rax,8),%xmm2
 subsd %xmm1,%xmm2
 mulsd %xmm0,%xmm2
 addsd %xmm2,%xmm1
 movsd %xmm1,(%rsi,%rax,8)
 inc %rax
 cmp %rdi,%rax
 jb 1b
2: ret
.size state_asm,.-state_asm
.section .note.GNU-stack,"",@progbits
'''
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--compiler',type=Path,required=True);p.add_argument('--output',type=Path,required=True);args=p.parse_args();compiler=args.compiler.resolve(strict=True)
 flags=Path('/proc/cpuinfo').read_text()
 if not all(' '+f+' ' in flags for f in ('avx2','avx512f','avx512bw','avx512cd','avx512dq','avx512vl')):p.error('x86-64-v4 required')
 os.sched_setaffinity(0,{min(os.sched_getaffinity(0))});rng=random.Random(161216)
 result={'compiler_sha256':hashlib.sha256(compiler.read_bytes()).hexdigest(),'source':SOURCE.replace('rune 1','rune 2',1),'clang':subprocess.check_output(['clang','--version'],text=True).splitlines()[0],'flags':['-O3','-march=x86-64-v4','-ffp-contract=off'],'scope':'Rune 2 checked native CLI; disjoint buffers; finite valid inputs; assembly raw and guard-matched references; one pinned CPU','cases':[]}
 with tempfile.TemporaryDirectory() as temp:
  d=Path(temp);(d/'advance.skell').write_text(result['source']);(d/'asm.s').write_text(ASM+STATE_ASM);(d/'wrapper.c').write_text(WRAPPER)
  start=time.perf_counter_ns();subprocess.run([str(compiler),'compile',str(d/'advance.skell'),str(d/'advance.ll'),'--x86-variants'],check=True,capture_output=True,timeout=30);result['compile_ms']=(time.perf_counter_ns()-start)/1e6;result['ir_sha256']=hashlib.sha256((d/'advance.ll').read_bytes()).hexdigest()
  subprocess.run(['clang',*result['flags'],'-shared','-fPIC',str(d/'advance.ll'),str(d/'asm.s'),str(d/'wrapper.c'),'-o',str(d/'all.so')],check=True,timeout=60)
  lib=C.CDLL(str(d/'all.so'));names=['skell_uniform_advance','skell_uniform_advance_avx2','skell_uniform_advance_avx512','asm_scalar','asm_avx2','asm_avx512','checked_avx2','checked_avx512','state_skell','state_asm'];funcs={n:getattr(lib,n) for n in names};ptr=C.POINTER(C.c_double);repeat=lib.repeat;repeat.argtypes=[C.c_void_p,C.c_long,C.c_long,ptr,ptr,ptr,C.c_double];repeat.restype=None
  for f in funcs.values():f.argtypes=[C.c_long,ptr,ptr,ptr,C.c_double];f.restype=None
  for n in (0,1,3,4,5,7,8,9,63,64,65,128,2048,4096,8191,8192,131072,262144):
   arr=C.c_double*max(n,1);a=arr(*[rng.uniform(-1,1) for _ in range(n)]);b=arr(*[rng.uniform(-1,1) for _ in range(n)]);out=arr();c=.375
   if n:a[0]=-0.;b[0]=0.
   expected=arr(*[a[i]+(b[i]-a[i])*c for i in range(n)]);s=a[0];seq=[]
   for v in list(b)[:n]:s=s+(v-s)*c;seq.append(s)
   state_expected=arr(*seq)
   for name,fn in funcs.items():
    fn(n,out,a,b,c)
    if bytes(out)!=bytes(state_expected if name.startswith('state_') else expected):raise AssertionError((name,n))
   if n not in (64,128,2048,4096,8192,131072,262144):continue
   loops=max(8,1_000_000//n);samples={k:[] for k in names}
   for _ in range(7):
    order=names.copy();rng.shuffle(order)
    for name in order:
     start=time.perf_counter_ns();repeat(C.cast(funcs[name],C.c_void_p),loops,n,out,a,b,c);samples[name].append((time.perf_counter_ns()-start)/loops/n)
   result['cases'].append({'n':n,'loops':loops,'medians':{k:statistics.median(v) for k,v in samples.items()},'raw':samples})
  a=(C.c_double*2)(2.**140,-2.**140);b=(C.c_double*2)(2.**139,2.**139);out=(C.c_double*2)();c=.5
  for name in names[:3]+names[6:8]:
   funcs[name](2,out,a,b,c);assert list(out)==[a[i]+(b[i]-a[i])*c for i in range(2)]
  result['parity']='18 lengths x 10 functions bitwise; checked fallback outside fast bound matched'
 rows={r['n']:r['medians'] for r in result['cases']};candidates=names[:3];buckets=[(64,[128]),(2048,[4096,8192]),(131072,[262144])]
 result['profile']=[{'calibration_n':n,'winner':min(candidates,key=rows[n].get),'holdout':[{'n':v,'selected_ns':rows[v][min(candidates,key=rows[n].get)],'oracle_ns':min(rows[v][k] for k in candidates)} for v in vs]} for n,vs in buckets]
 args.output.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps({k:v for k,v in result.items() if k!='cases'},indent=2));print([(r['n'],r['medians']) for r in result['cases']])
if __name__=='__main__':main()

import ctypes as C
import importlib.util
import shutil
import subprocess
import sys
import tempfile
import time
import statistics
from array import array
from pathlib import Path

def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    clang=shutil.which("clang")
    rust=shutil.which("rustc")
    if not clang or not rust:raise RuntimeError("Clang and Rust required")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)
        source=root/"examples/RuneTransform.skell"
        def run(*args):
            subprocess.run([str(x) for x in args],cwd=p,check=True,timeout=90)
        run(compiler,"compile",source,p/"transform.ll")
        for name in ("generated.h","generated.py","generated.rs"):
            run(compiler,"bindings",source,p/name)
        run(clang,"-O3","-fPIC","-shared","-ffp-contract=off",p/"transform.ll","-lm","-o",p/"libskell_transform.so")
        (p/"client.c").write_text('''#include "generated.h"
#include <math.h>
#include <stdio.h>
int main(void){
  double in[]={1,2,3},out[]={-1,-1,-1};
  if(skell_try_transform(3,out,in))return 1;
  if(skell_try_transform(3,in,in)!=1)return 2;
  in[1]=NAN;out[0]=out[1]=out[2]=-7;
  if(skell_try_transform(3,out,in)!=2||out[0]!=-7||out[1]!=-7||out[2]!=-7)return 3;
  if(skell_try_transform(0,0,0)||skell_try_transform(-1,out,in)!=1)return 4;
  if(skell_try_transform(1,0,in)!=1||skell_try_transform(1048577,out,in)!=1)return 5;
  if(skell_try_transform(2,in+1,in)!=1)return 6;
  puts("PASS: C ABI status, overlapping buffers, invalid domain and untouched output");
  return 0;
}''',encoding="utf-8")
        run(clang,"-std=c11","-O2","client.c","-L.","-lskell_transform","-Wl,-rpath,$ORIGIN","-o","client")
        run(p/"client")
        (p/"client.rs").write_text('''include!("generated.rs");
fn main(){
    let input=[1.0f64,2.0,3.0,-0.0];
    let mut out=[0.0f64;4];
    let status=unsafe{skell_try_transform(input.len() as i64,out.as_mut_ptr(),input.as_ptr())};
    assert_eq!(status,0);
    for (i,x) in input.iter().enumerate(){
        let a=x*0.125;let b=a*a;let c=b+a.abs();let d=c*0.75-a;
        assert_eq!(out[i].to_bits(),(d+b*0.25).to_bits());
    }
    println!("PASS: Rust native ABI exact results");
}''',encoding="utf-8")
        run(rust,"--edition=2021","-O","client.rs","-L","native=.","-l","dylib=skell_transform","-C","link-arg=-Wl,-rpath,$ORIGIN","-o","rust_client")
        run(p/"rust_client")
        spec=importlib.util.spec_from_file_location("generated",p/"generated.py")
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        transform=module.bind(p/"libskell_transform.so")["transform"]
        def reference(x):
            def finite(v):
                if not __import__("math").isfinite(v):raise ValueError("nonfinite")
                return v
            a=finite(x*.125);b=finite(a*a);c=finite(b+abs(a));d=finite(finite(c*.75)-a)
            return finite(d+finite(b*.25))
        for n in (0,1,3,63,64,65,8192):
            x=array("d",((i%127-63)/16 for i in range(n)))
            assert transform(x).tobytes()==array("d",map(reference,x)).tobytes()
        x=array("d",[1.,float("nan"),2.])
        try:transform(x);raise AssertionError("invalid domain accepted")
        except ValueError:pass
        # Equal input/output representation and independently validated results.
        # The native contract is a conservative domain, so both paths check it.
        import math
        def checked(x):
            if not math.isfinite(x) or abs(x)>2**128:raise ValueError("domain")
            a=x*.125;b=a*a;c=b+abs(a);d=c*.75-a
            return d+b*.25
        data=array("d",((i%131071-65535)/16 for i in range(1048576)))
        expected=array("d",map(checked,data))
        samples=[[],[]]
        for trial in range(7):
            for offset in range(2):
                mode=(trial+offset)%2;start=time.perf_counter()
                result=transform(data) if mode else array("d",map(checked,data))
                samples[mode].append((time.perf_counter()-start)*1000)
                assert result.tobytes()==expected.tobytes()
        a,b=map(statistics.median,samples)
        print(f"Cross-language million-value transform: Python {a:.6f} ms native {b:.6f} ms speedup {a/b:.3f}x")
        print("PASS: generated Python bindings, native batch parity and checked domain")
if __name__=="__main__":main()

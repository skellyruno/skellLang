"""Fresh owned numerical C fixtures -> bounded lifter -> actual Rune 2 CLI.
No input program other than authored scalar DSP arithmetic is accepted.
"""
import argparse, ctypes, hashlib, json, random, struct, subprocess, tempfile
from pathlib import Path
from skelllang.analysis_f64_lift import lift


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--compiler',type=Path,required=True);p.add_argument('--output',type=Path,required=True);args=p.parse_args();compiler=args.compiler.resolve(strict=True)
    rng=random.Random(1601216); cases=[]
    def run(*cmd):subprocess.run(cmd,check=True,capture_output=True,timeout=20)
    with tempfile.TemporaryDirectory() as folder:
        d=Path(folder)
        for n in range(24):
            terms=list('abcd');rng.shuffle(terms);a,b,c,e=terms;op=[rng.choice('+-*') for _ in range(3)]
            expression=f'({a}{op[0]}{b}){op[1]}({c}{op[2]}{e})'
            src=d/f'f{n}.c';obj=d/f'f{n}.o';raw=d/f'f{n}.bin';original=d/f'original{n}.so';skell=d/f'f{n}.skell';ir=d/f'f{n}.ll';recovered=d/f'recovered{n}.so'
            src.write_text(f'double owned(double a,double b,double c,double d){{return {expression};}}\n')
            run('clang','-O2','-mno-avx','-ffp-contract=off','-c',str(src),'-o',str(obj));run('objcopy','-O','binary','--only-section=.text',str(obj),str(raw))
            row={'case':n,'fixture_expression':expression,'bytes_sha256':hashlib.sha256(raw.read_bytes()).hexdigest(),'comparisons':0}
            try:kernel=lift(raw.read_bytes(),4)
            except ValueError as exc:row.update(status='abstain',reason=str(exc));cases.append(row);continue
            skell.write_text(kernel.rune_source().replace('rune 1','rune 2',1))
            run(str(compiler),'compile',str(skell),str(ir));run('clang','-O2','-ffp-contract=off','-shared','-fPIC',str(ir),'-o',str(recovered));run('clang','-O2','-mno-avx','-ffp-contract=off','-shared','-fPIC',str(src),'-o',str(original))
            libs=[ctypes.CDLL(str(original)),ctypes.CDLL(str(recovered))];funcs=[libs[0].owned,libs[1].sk_recovered]
            for f in funcs:f.argtypes=[ctypes.c_double]*4;f.restype=ctypes.c_double
            samples=[tuple(rng.uniform(-2,2) for _ in range(4)) for _ in range(256)]+[(-0.,0.,-0.,1.),(0.,-0.,1.,-0.)]
            for values in samples:
                expected=struct.pack('d',funcs[0](*values));assert struct.pack('d',kernel.evaluate(*values))==expected and struct.pack('d',funcs[1](*values))==expected,(n,values)
                row['comparisons']+=1
            row['status']='passed';cases.append(row)
    result={'compiler_sha256':hashlib.sha256(compiler.read_bytes()).hexdigest(),'cases':cases,'passed':sum(r['status']=='passed' for r in cases),'comparisons':sum(r['comparisons'] for r in cases)};args.output.write_text(json.dumps(result,indent=2)+'\n');print(result['passed'],len(cases),result['comparisons'])
if __name__=='__main__':main()

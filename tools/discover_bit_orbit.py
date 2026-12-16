"""Generate and compiler-check an exact cyclic XOR cellular automaton jump."""
import argparse,json,subprocess,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from benchmarks.bit_orbit import discover,emit

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--compiler',required=True,type=Path);p.add_argument('--output',required=True,type=Path);p.add_argument('offset',type=int,nargs='+');a=p.parse_args()
    try:
        if a.output.suffix!='.skell':raise ValueError('new .skell output required')
        cert=discover(a.offset);source=emit(a.offset)
        with tempfile.TemporaryDirectory() as tmp:
            f=Path(tmp)/'candidate.skell';f.write_text(source);subprocess.run([str(a.compiler.resolve(strict=True)),'check',str(f)],check=True,timeout=30,capture_output=True)
        with a.output.open('x') as f:f.write(source)
        print(json.dumps({'domain':'cyclic GF2 automaton','certificate':cert}))
    except (ValueError,OSError,subprocess.SubprocessError) as e:p.exit(1,str(e)+'\n')
if __name__=='__main__':main()

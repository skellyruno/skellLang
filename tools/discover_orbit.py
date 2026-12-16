"""Generate exact bounded modular orbit code using the SkellLang compiler.
No implicit installation, execution of input text, or overwrite.
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
try:
    from finite_difference import Orbit
except ModuleNotFoundError:
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
    from benchmarks.finite_difference import Orbit


def main(argv=None):
    parser=argparse.ArgumentParser(description='Synthesize exact Rune 2 modular orbit recipes')
    parser.add_argument('--compiler',required=True,type=Path,help='path to standalone skell executable')
    parser.add_argument('--output',required=True,type=Path,help='new .skell file; must not exist')
    parser.add_argument('--number',action='store_true',help='use word-builtin rather than typed-u64 backend')
    parser.add_argument('expressions',nargs='+',help='one to three simultaneous state updates for x,y,z')
    args=parser.parse_args(argv)
    try:
        if args.output.suffix!='.skell':raise ValueError('output extension must be .skell')
        if args.output.exists() or args.output.is_symlink():raise ValueError('output already exists')
        orbit=Orbit(args.expressions);source=orbit.emit(not args.number)
        # Do not leave an output file if the actual frontend rejects the
        # candidate. The source contains only bounded generated arithmetic.
        with tempfile.TemporaryDirectory(prefix='skell-orbit-check-') as folder:
            candidate=Path(folder)/'candidate.skell';candidate.write_text(source,encoding='utf-8')
            subprocess.run([str(args.compiler.resolve(strict=True)),'check',str(candidate)],check=True,timeout=30)
        with args.output.open('x',encoding='utf-8') as file:file.write(source)
        print('Generated',args.output,'orders',[len(t)-1 for t in orbit.towers])
        return 0
    except (ValueError,SyntaxError,OSError,subprocess.SubprocessError) as exc:
        print('Orbit synthesis rejected:',exc,file=sys.stderr);return 1


if __name__=='__main__':raise SystemExit(main())

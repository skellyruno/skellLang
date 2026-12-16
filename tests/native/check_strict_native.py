"""Native strict arithmetic differential, eager traps and fixed owner regression."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = """
skell recipe ignores with x as number, y as number yields number
skell return x
skell end
skell recipe hidden with x as number, y as number yields number
skell return ignores(x,y*y)
skell end
skell recipe masked with x as number yields number
skell return 1/(x*x)
skell end
reveal hidden
reveal masked
"""

def check(compiler):
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder)
        source = out/'arithmetic.skell'
        source.write_text((ROOT/'examples/NativeArithmetic.skell').read_text().replace(
            'reveal smooth', CASES+'reveal smooth'))
        for mode in ('raw','optimized'):
            ir = out/(mode+'.ll')
            subprocess.run([compiler,'compile',source,ir]+(['--no-opt'] if mode=='raw' else []),
                           check=True,timeout=30)
            text = ir.read_text()
            def body(name):
                return text.split('define double @sk_'+name+'(',1)[1].split('}',1)[0]
            assert ('call ptr @skell_heap_allocate' in body('scratch')) == (mode=='raw')
            assert ('@skell_proven_distance(' in body('distance')) == (mode=='optimized')
            assert '@skell_proven_hidden(' not in body('hidden')
            assert '@skell_proven_masked(' not in body('masked')
            if mode=='optimized':
                loop = body('smooth').split('fmul double',1)[1]
                assert 'skell_checked_number' not in loop.split('br label',1)[0]
                assert 'skell_checked_number' in loop.split('br label',1)[1]
            if '--ir-only' in sys.argv:
                continue
            exe = out/mode
            subprocess.run(['clang++','-std=c++17','-O3','-ffp-contract=off',
                            '-fsanitize=address,undefined',ir,ROOT/'tests/native/strict_native.cpp',
                            '-o',exe],check=True,timeout=90)
            subprocess.run([exe],check=True,timeout=30)
            for fault in range(8):
                r = subprocess.run([exe,str(fault)],capture_output=True,timeout=10)
                if r.returncode != -4:
                    raise AssertionError((mode,fault,r.returncode,r.stderr[:300]))


if __name__ == '__main__':
    check(Path(sys.argv[1]).resolve())

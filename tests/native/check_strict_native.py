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
skell recipe overwritten with x as number, y as number yields number
skell let temp as numbers = allocate 4
skell put temp at 1 = x*x
skell put temp at 1 = y
skell let current = lookup temp at 1
skell return current
skell end
skell recipe inverse with x as number yields number
skell let temp as numbers = allocate 4
skell put temp at 1 = x*x
skell let current = lookup temp at 1
skell return 1/current
skell end
reveal overwritten
reveal inverse
reveal hidden
reveal masked
"""

def windows_build(ir, exe):
    """Use the same LLVM target and strict MSVC harness as strict_native.py."""
    import llvmlite.binding as llvm
    llvm.initialize_native_target()
    llvm.initialize_native_asmprinter()
    machine = llvm.Target.from_default_triple().create_target_machine(
        cpu=llvm.get_host_cpu_name(), opt=3, codemodel='default')
    module = llvm.parse_assembly(ir.read_text())
    module.triple = llvm.get_default_triple()
    module.data_layout = str(machine.target_data)
    module.verify()
    builder = llvm.create_pass_builder(machine, llvm.PipelineTuningOptions(speed_level=3))
    builder.getModulePassManager().run(module, builder)
    obj = ir.with_suffix('.obj')
    obj.write_bytes(machine.emit_object(module))
    subprocess.run(['cl', '/nologo', '/O2', '/fp:strict', '/EHsc', '/std:c++17',
                    ROOT/'tests/native/strict_native.cpp', obj, '/Fe:'+str(exe)],
                   cwd=ir.parent, check=True, timeout=120)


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
            for name in ('overwritten', 'inverse'):
                assert body(name).count('@skell_checked_number(') >= 2
            if mode=='optimized':
                assert body('scratch').count('@skell_checked_number(') == 1
                loop = body('smooth').split('fmul double',1)[1]
                assert 'skell_checked_number' not in loop.split('br label',1)[0]
                assert 'skell_checked_number' in loop.split('br label',1)[1]
            if '--ir-only' in sys.argv:
                continue
            if sys.platform == 'win32':
                exe = out/(mode+'.exe')
                windows_build(ir, exe)
            else:
                exe = out/mode
                subprocess.run(['clang++','-std=c++17','-O3','-ffp-contract=off',
                                '-fsanitize=address,undefined',ir,ROOT/'tests/native/strict_native.cpp',
                                '-o',exe],check=True,timeout=90)
            subprocess.run([exe],check=True,timeout=30)
            for fault in range(12):
                r = subprocess.run([exe,str(fault)],capture_output=True,timeout=10)
                if r.returncode != (0xC000001D if sys.platform == 'win32' else -4):
                    raise AssertionError((mode,fault,r.returncode,r.stderr[:300]))
            print(mode, 'passed 4096 vectors and 12 traps')


if __name__ == '__main__':
    check(Path(sys.argv[1]).resolve())

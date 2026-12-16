"""Windows x64 native comparison in a VS developer prompt. Supply old/new compiler and fresh output path."""
import csv
import json
import statistics
import subprocess
import sys
from pathlib import Path
import llvmlite.binding as llvm

root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[3]).resolve()
out.mkdir()
llvm.initialize_native_target()
llvm.initialize_native_asmprinter()
machine = llvm.Target.from_default_triple().create_target_machine(
    cpu=llvm.get_host_cpu_name(), opt=3, codemodel='default')
objects = []
metrics = {}
for name, exe in zip(('before', 'after'), sys.argv[1:3]):
    for source in ('RuneFlash', 'NativeArithmetic'):
        p = out / (name + source + '.ll')
        subprocess.run([exe, 'compile', root/'examples'/(source+'.skell'), p], check=True)
        ir = p.read_text().replace('@skell_', '@'+name+'_skell_').replace('@sk_', '@'+name+'_')
        mod = llvm.parse_assembly(ir)
        mod.triple = llvm.get_default_triple()
        mod.data_layout = str(machine.target_data)
        mod.verify()
        builder = llvm.create_pass_builder(machine, llvm.PipelineTuningOptions(speed_level=3))
        builder.getModulePassManager().run(mod, builder)
        asm = machine.emit_assembly(mod)
        p.with_suffix('.asm').write_text(asm)
        obj = p.with_suffix('.obj')
        obj.write_bytes(machine.emit_object(mod))
        objects.append(obj)
        for kernel in (['integrate'] if source=='RuneFlash' else ['scratch','distance','filtertap','smooth']):
            body = asm.split(name+'_'+kernel+':',1)[1].split('retq',1)[0]
            ops = [line.strip().split()[0] for line in body.splitlines() if line.strip() and line.startswith('\t') and not line.strip().startswith('.')]
            metrics[name+'_'+kernel] = dict(instructions_to_ret=len(ops),branches=sum(op.startswith('j') for op in ops),calls=sum(op.startswith('call') for op in ops))
print(metrics, flush=True)
(out/'metrics.json').write_text(json.dumps(metrics,indent=2))
bench = root/'benchmarks'
flags = ['cl','/nologo','/O2','/arch:AVX2','/fp:strict']
subprocess.run(flags+['/c',bench/'strict_ref.c'],cwd=out,check=True)
subprocess.run(flags+['/EHsc','/std:c++17',bench/'strict_native.cpp','strict_ref.obj',*objects,'/Fe:bench.exe'],cwd=out,check=True)
for run in (1,2):
    path = out/f'run{run}.csv'
    with path.open('wb') as f:
        subprocess.run([out/'bench.exe'],stdout=f,check=True)
    rows = list(csv.DictReader(path.open()))
    assert len(rows)==440
    for key in sorted({(r['kernel'],r['size']) for r in rows}):
        group=[r for r in rows if (r['kernel'],r['size'])==key]
        assert len({r['checksum_bits'] for r in group})==1
        print(key, [round(statistics.median(float(r['ns_per_call']) for r in group if r['backend']==n),3)
                    for n in ('before','after','C','C++')])

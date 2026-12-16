"""Frozen exact word challenges with independently specified observable matrices."""
import json
from pathlib import Path


def challenge():
    cfg = json.loads((Path(__file__).resolve().parents[2] /
                      'benchmarks/geometric_challenge.json').read_text())
    matrices = [
        ([[2, 1], [0, 1]], lambda x: [x, 1]),
        ([[3, 1], [0, 1]], list_pair),
        ([[5, 1], [0, -1]], list_pair),
        ([[6, 0, 1], [0, 1, 0], [0, 0, 1]], lambda x, y: [x, y, y*y]),
        ([[65537, 1], [0, -1]], list_pair),
        ([[2147483647, 1], [0, -1]], list_pair),
        ([[3, 1, 0], [0, 0, 1], [0, -1, 0]], lambda *v: list(v)),
        ([[0, 1], [0, -1]], list_pair),
    ]
    cases = [(tuple(e), m, lift) for e, (m, lift) in zip(cfg['challenge'], matrices, strict=True)]
    cases.append((('-x+y', 'y'), [[-1, 1], [0, 1]], list_pair))
    return cases, cfg['negative'], cfg['seed']


def list_pair(x, y):
    return [x, y]


def native(ll, obj=None):
    import llvmlite.binding as llvm
    llvm.initialize_native_target()
    llvm.initialize_native_asmprinter()
    machine = llvm.Target.from_default_triple().create_target_machine(
        cpu=llvm.get_host_cpu_name(), opt=3, codemodel='default' if obj else 'jitdefault')
    mod = llvm.parse_assembly(ll.read_text())
    mod.triple = llvm.get_default_triple()
    mod.data_layout = str(machine.target_data)
    mod.verify()
    builder = llvm.create_pass_builder(machine, llvm.PipelineTuningOptions(speed_level=3))
    builder.getModulePassManager().run(mod, builder)
    if obj:
        obj.write_bytes(machine.emit_object(mod))
        return
    engine = llvm.create_mcjit_compiler(mod, machine)
    engine.finalize_object()
    return engine

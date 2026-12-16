"""Rune CLI: one numeric IR, three compiled targets."""
from pathlib import Path
import argparse
from . import SkellLangError
from .native_controls import read_source
from . import rune_ir
from importlib import import_module

def compile_rune(source,target="wasm",optimize=True):
    module=rune_ir.parse(source)
    rune_ir.verify(module)
    return _emit_verified(module,target,optimize)

def _emit_verified(module,target,optimize=True,*,optimized=None):
    if target=="kernel-llvm-f64": return import_module(".rune_llvm",__package__).emit(module).encode("utf-8")
    # Magic has explicit f32 semantics; never fold it using the f64 optimizer.
    if target in ("kernel-f32","kernel-f64","kernel-f32x4","kernel-f32-array"): return import_module(".rune_kernel",__package__).emit(module,target.removeprefix("kernel-")).encode("utf-8")
    if target=="magic-f32": return import_module(".rune_magic",__package__).emit(module).encode("utf-8")
    if target=="magic-ir": return import_module(".rune_magic",__package__).manifest(module).encode("utf-8")
    if optimize:
        if optimized is None:
            module=rune_ir.optimize(module)
            rune_ir.verify(module)
        else: module=optimized
    if target in ("wasm","wasm-batch","wasm-simd","wasm-flash","wasm-simd-baseline"):
        return import_module(".rune_wasm",__package__).emit(module,optimize=optimize,batch=target!="wasm",
                              simd=target in ("wasm-simd","wasm-flash","wasm-simd-baseline"),
                              flash=target in ("wasm-simd","wasm-flash") and optimize)
    if target=="realtime": return import_module(".rune_realtime",__package__).emit(module).encode("utf-8")
    if target=="vector": return import_module(".rune_vector",__package__).emit(module).encode("utf-8")
    if target=="audio-f32": return import_module(".rune_audio",__package__).emit(module).encode("utf-8")
    if target=="ir": return rune_ir.manifest(module).encode("utf-8")
    if target in ("cpp","web"): return rune_ir.emit_text(module,target=="web").encode("utf-8")
    raise SkellLangError("unknown Rune target")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--target",choices=("wasm","wasm-batch","wasm-simd","wasm-flash","wasm-simd-baseline","cpp","web","ir","realtime","vector","audio-f32","magic-f32","magic-ir","kernel-f32","kernel-f64","kernel-f32x4","kernel-f32-array","kernel-llvm-f64"),default="wasm")
    p.add_argument("--no-opt",action="store_true")
    a=p.parse_args()
    try:
        result=compile_rune(read_source(a.source),a.target,not a.no_opt)
        with a.output.open("xb") as f: f.write(result)
    except (SkellLangError,OSError,UnicodeError) as exc:
        p.exit(1,f"Skell Rune: {exc}\n")

if __name__=="__main__": main()

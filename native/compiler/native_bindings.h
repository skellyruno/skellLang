#pragma once
#include "rune_llvm.h"
namespace skell {
inline std::string native_bindings(const Module& m,View format){
    const auto eligible=proven_functions(m,reachable(m,m.exports,true),true);
    std::vector<const Function*> functions;
    for(auto i:m.exports)if(eligible[i]&&!m.functions[i].inputs.empty())functions.push_back(&m.functions[i]);
    if(functions.empty())throw std::runtime_error("no eligible checked numerical exports");
    std::string s;
    if(format=="h"){
        s="#pragma once\n#include <stdint.h>\n/* Native 64-bit ABI. Valid, aligned arrays; output disjoint from every input. */\n/* Status: 0 success, 1 bad count/address/overlap, 2 outside proven finite domain. */\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n";
        for(const auto* f:functions){
            s+="int32_t skell_try_"+f->name+"(int64_t count, double* out";
            for(std::size_t i=0;i<f->inputs.size();++i)s+=", const double* input"+std::to_string(i);
            s+=");\n";
        }
        s+="#ifdef __cplusplus\n}\n#endif\n";
    }else if(format=="rs"){
        s="// Native 64-bit ABI; link the generated native library. Unsafe raw pointers.\nextern \"C\" {\n";
        for(const auto* f:functions){
            s+="    pub fn skell_try_"+f->name+"(count: i64, out: *mut f64";
            for(std::size_t i=0;i<f->inputs.size();++i)s+=", input"+std::to_string(i)+": *const f64";
            s+=") -> i32;\n";
        }
        s+="}\n";
    }else if(format=="py"){
        s=R"PY(# Generated SkellLang native batch bindings. Standard library only.
# Trusted native library; do not mutate buffers through foreign code concurrently.
import ctypes as _ct
from array import array as _array
from time import perf_counter_ns as _clock
def bind(library, *, profile=False):
    # Keep the GIL during calls to prevent ordinary Python-thread writes
    # between the native validation and execution passes.
    lib = _ct.PyDLL(str(library))
    functions = {}
    def check(values):
        if type(values) is not _array or values.typecode != "d" or values.itemsize != 8:
            raise TypeError("expected array('d') with binary64 elements")
    def wrap(name, arity):
        native = getattr(lib, "skell_try_" + name)
        pointer = _ct.POINTER(_ct.c_double)
        native.argtypes = [_ct.c_int64] + [pointer] * (arity + 1)
        native.restype = _ct.c_int32
        stats = {"calls": 0, "elements": 0, "elapsed_ns": 0, "native_ns": 0, "rejected": 0}
        def run(*values, out=None):
            start = _clock() if profile else 0
            if len(values) != arity:
                raise TypeError("incorrect input count")
            for value in values:
                check(value)
            n = len(values[0])
            if n > 1048576 or any(len(v) != n for v in values):
                raise ValueError("batch limit or mismatched input lengths")
            if out is None:
                out = _array("d", [0.0]) * n
            else:
                check(out)
                if len(out) != n or any(out is v for v in values):
                    raise ValueError("output length or alias")
            if n == 0:
                return out
            sources = [(_ct.c_double * n).from_buffer(v) for v in values]
            target = (_ct.c_double * n).from_buffer(out)
            native_start = _clock() if profile else 0
            status = native(n, target, *sources)
            if profile:
                end = _clock()
                stats["calls"] += 1
                stats["elements"] += n
                stats["elapsed_ns"] += end - start
                stats["native_ns"] += end - native_start
                stats["rejected"] += bool(status)
            if status:
                raise ValueError("SkellLang batch rejected: " + str(status))
            return out
        run.statistics = lambda: dict(stats)
        return run
)PY";
        for(const auto* f:functions)s+="    functions[\""+f->name+"\"] = wrap(\""+f->name+"\", "+std::to_string(f->inputs.size())+")\n";
        s+="    return functions\n";
    }else throw std::runtime_error("bindings require .h, .rs or .py");
    return s;
}
}

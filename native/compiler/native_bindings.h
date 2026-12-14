#pragma once
#include "rune_llvm.h"
namespace skell {
inline std::string native_bindings(const Module& m,View format){
    const auto ir=emit_llvm(m,true,1);
    std::vector<std::string> names;
    for(auto i:m.exports){
        const auto& f=m.functions.at(i);
        if(ir.find("define i32 @skell_try_"+f.name+"(")!=std::string::npos)names.push_back(f.name);
    }
    if(names.empty())throw std::runtime_error("no eligible checked unary numerical exports");
    std::string s;
    if(format=="h"){
        s="#pragma once\n#include <stdint.h>\n/* Native 64-bit ABI. Valid, aligned, disjoint double arrays; immutable input during call. */\n/* Status: 0 success, 1 bad count/address/overlap, 2 outside proven finite domain. */\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n";
        for(const auto& name:names)s+="int32_t skell_try_"+name+"(int64_t count, double* out, const double* input);\n";
        s+="#ifdef __cplusplus\n}\n#endif\n";
    }else if(format=="rs"){
        s="// Native 64-bit ABI; link the generated native library. Unsafe raw pointers.\nextern \"C\" {\n";
        for(const auto& name:names)s+="    pub fn skell_try_"+name+"(count: i64, out: *mut f64, input: *const f64) -> i32;\n";
        s+="}\n";
    }else if(format=="py"){
        s=R"PY(# Generated SkellLang native batch bindings. Standard library only.
# Input must not be mutated from another thread while the call runs.
import ctypes as _ct
from array import array as _array
def bind(library):
    lib = _ct.CDLL(str(library))
    functions = {}
    def wrap(name):
        native = getattr(lib, "skell_try_" + name)
        native.argtypes = [_ct.c_int64, _ct.POINTER(_ct.c_double), _ct.POINTER(_ct.c_double)]
        native.restype = _ct.c_int32
        def run(values):
            if type(values) is not _array or values.typecode != "d" or values.itemsize != 8:
                raise TypeError("expected array('d') with binary64 elements")
            n = len(values)
            if n > 1048576:
                raise ValueError("batch limit")
            if n == 0:
                return _array("d")
            out = _array("d", [0.0]) * n
            source = (_ct.c_double * n).from_buffer(values)
            target = (_ct.c_double * n).from_buffer(out)
            status = native(n, target, source)
            if status:
                raise ValueError("SkellLang batch rejected: " + str(status))
            return out
        return run
)PY";
        for(const auto& name:names)s+="    functions[\""+name+"\"] = wrap(\""+name+"\")\n";
        s+="    return functions\n";
    }else throw std::runtime_error("bindings require .h, .rs or .py");
    return s;
}
}

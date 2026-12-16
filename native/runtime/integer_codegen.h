#pragma once
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace skell::native {
using U64=std::uint64_t;
enum class Op {add,mul,bit_xor,sub};
struct Step {Op op;U64 value;};
inline void validate(const std::vector<Step>& steps){if(steps.size()>256)throw std::invalid_argument("program bound");for(auto s:steps)switch(s.op){case Op::add:case Op::mul:case Op::bit_xor:case Op::sub:break;default:throw std::invalid_argument("unknown opcode");}}
inline U64 interpret(const std::vector<Step>& steps,U64 x){validate(steps);for(auto s:steps)switch(s.op){case Op::add:x+=s.value;break;case Op::mul:x*=s.value;break;case Op::sub:x-=s.value;break;case Op::bit_xor:x^=s.value;break;}return x;}
// Synthesize maximal affine segments over Z/(2^64). XOR is a boundary.
inline std::vector<Step> synthesize(const std::vector<Step>& steps){validate(steps);std::vector<Step> out;U64 a=1,b=0;
    auto flush=[&]{if(a!=1)out.push_back({Op::mul,a});if(b)out.push_back({Op::add,b});a=1;b=0;};
    for(auto s:steps)switch(s.op){case Op::add:b+=s.value;break;case Op::sub:b-=s.value;break;case Op::mul:a*=s.value;b*=s.value;break;case Op::bit_xor:if(s.value){flush();out.push_back(s);}break;}
    flush();return out;
}
// x86-64 leaf function: uint64_t f(uint64_t). ABI argument register is
// selected explicitly. Fixed allowlist, no jumps, memory operands or syscalls.
inline std::vector<unsigned char> emit_x64(const std::vector<Step>& steps,bool windows_abi){auto ops=synthesize(steps);std::vector<unsigned char> out{0x48,0x89,static_cast<unsigned char>(windows_abi?0xc8:0xf8)};
    for(auto s:ops){out.push_back(0x48);out.push_back(0xb9);for(unsigned j=0;j<8;++j)out.push_back(static_cast<unsigned char>(s.value>>(8*j)));switch(s.op){case Op::mul:out.insert(out.end(),{0x48,0x0f,0xaf,0xc1});break;case Op::add:out.insert(out.end(),{0x48,0x01,0xc8});break;case Op::sub:out.insert(out.end(),{0x48,0x29,0xc8});break;case Op::bit_xor:out.insert(out.end(),{0x48,0x31,0xc8});break;}}
    out.push_back(0xc3);return out;
}
}

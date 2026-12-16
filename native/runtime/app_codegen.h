#pragma once
#include "flow_codegen.h"
namespace skell::native {
// Freestanding i386 application, fixed unsigned 32-bit inputs. Only the
// validated research flow instruction set and a terminal int 0x80 exit.
inline std::uint32_t interpret_app(const std::vector<FlowStep>& p,std::uint32_t x,std::uint32_t y){
    validate_flow(p);for(std::size_t pc=0;pc<p.size();){const auto s=p[pc++];auto v=static_cast<std::uint32_t>(s.value);switch(s.op){
    case FlowOp::add:x+=v;break;case FlowOp::mul:x*=v;break;case FlowOp::bit_xor:x^=v;break;case FlowOp::add_y:x+=y;break;case FlowOp::xor_y:x^=y;break;case FlowOp::jz:if(!x)pc=static_cast<std::size_t>(s.value);break;}}
    return x;
}
inline std::vector<unsigned char> emit_app_i386(const std::vector<FlowStep>& p,std::uint32_t x,std::uint32_t y){
    validate_flow(p);std::vector<unsigned char> out;
    auto imm=[&](std::uint32_t v){for(unsigned j=0;j<4;++j)out.push_back(static_cast<unsigned char>(v>>(8*j)));};
    out.push_back(0xb8);imm(x);out.push_back(0xba);imm(y);
    std::vector<std::size_t> offsets,patches,targets;
    for(auto s:p){offsets.push_back(out.size());switch(s.op){
    case FlowOp::add:out.push_back(0x05);imm(static_cast<std::uint32_t>(s.value));break;
    case FlowOp::mul:out.insert(out.end(),{0x69,0xc0});imm(static_cast<std::uint32_t>(s.value));break;
    case FlowOp::bit_xor:out.push_back(0x35);imm(static_cast<std::uint32_t>(s.value));break;
    case FlowOp::add_y:out.insert(out.end(),{0x01,0xd0});break;
    case FlowOp::xor_y:out.insert(out.end(),{0x31,0xd0});break;
    case FlowOp::jz:out.insert(out.end(),{0x85,0xc0,0x0f,0x84});patches.push_back(out.size());targets.push_back(static_cast<std::size_t>(s.value));imm(0);break;
    }}offsets.push_back(out.size());out.insert(out.end(),{0xcd,0x80,0x0f,0x0b});
    for(std::size_t i=0;i<patches.size();++i){const auto delta=offsets[targets[i]]-patches[i]-4;for(unsigned j=0;j<4;++j)out[patches[i]+j]=static_cast<unsigned char>(delta>>(8*j));}
    if(out.size()>4096)throw std::invalid_argument("app exceeds one page");
    return out;
}
}

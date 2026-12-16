#pragma once
#include "integer_codegen.h"
#include <charconv>
#include <string_view>
namespace skell::native {
enum class FlowOp {add,mul,bit_xor,add_y,xor_y,jz};
struct FlowStep {FlowOp op;U64 value;};
inline void validate_flow(const std::vector<FlowStep>& p){
    if(p.empty()||p.size()>256)throw std::invalid_argument("flow size");
    for(std::size_t i=0;i<p.size();++i)switch(p[i].op){
        case FlowOp::add:case FlowOp::mul:case FlowOp::bit_xor:break;
        case FlowOp::add_y:case FlowOp::xor_y:if(p[i].value)throw std::invalid_argument("unexpected operand");break;
        case FlowOp::jz:if(p[i].value<=i||p[i].value>p.size())throw std::invalid_argument("forward target");break;
        default:throw std::invalid_argument("flow opcode");
    }
}
// Research source subset, not the production .skell grammar. One instruction
// per line. JZ targets are zero-based instruction indices; size means return.
inline std::vector<FlowStep> parse_flow(std::string_view source){
    if(source.empty()||source.size()>16384)throw std::invalid_argument("source size");
    std::vector<FlowStep> p;
    while(!source.empty()){
        const auto nl=source.find('\n');auto line=source.substr(0,nl);source=nl==source.npos?std::string_view{}:source.substr(nl+1);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        const auto space=line.find(' ');const auto name=line.substr(0,space);U64 value=0;FlowOp op;
        if(name=="add")op=FlowOp::add;else if(name=="mul")op=FlowOp::mul;else if(name=="xor")op=FlowOp::bit_xor;else if(name=="jz")op=FlowOp::jz;
        else if(name=="add_y")op=FlowOp::add_y;else if(name=="xor_y")op=FlowOp::xor_y;else throw std::invalid_argument("source opcode");
        if(op==FlowOp::add_y||op==FlowOp::xor_y){if(space!=line.npos)throw std::invalid_argument("source operand");}
        else {if(space==line.npos)throw std::invalid_argument("missing operand");auto arg=line.substr(space+1);if(arg.empty())throw std::invalid_argument("missing operand");auto r=std::from_chars(arg.data(),arg.data()+arg.size(),value);if(r.ec!=std::errc{}||r.ptr!=arg.data()+arg.size())throw std::invalid_argument("source integer");}
        p.push_back({op,value});if(p.size()>256)throw std::invalid_argument("source instructions");
    }validate_flow(p);return p;
}
inline U64 interpret_flow(const std::vector<FlowStep>& p,U64 x,U64 y){validate_flow(p);for(std::size_t pc=0;pc<p.size();){const auto s=p[pc++];switch(s.op){case FlowOp::add:x+=s.value;break;case FlowOp::mul:x*=s.value;break;case FlowOp::bit_xor:x^=s.value;break;case FlowOp::add_y:x+=y;break;case FlowOp::xor_y:x^=y;break;case FlowOp::jz:if(!x)pc=static_cast<std::size_t>(s.value);break;}}return x;}
inline std::vector<unsigned char> emit_flow_x64(const std::vector<FlowStep>& p,bool win){
    validate_flow(p);std::vector<unsigned char> out{0x48,0x89,static_cast<unsigned char>(win?0xc8:0xf8),0x49,0x89,static_cast<unsigned char>(win?0xd0:0xf0)};
    std::vector<std::size_t> offsets,patches,targets;
    for(auto s:p){offsets.push_back(out.size());switch(s.op){
        case FlowOp::add_y:out.insert(out.end(),{0x4c,0x01,0xc0});break;
        case FlowOp::xor_y:out.insert(out.end(),{0x4c,0x31,0xc0});break;
        case FlowOp::jz:out.insert(out.end(),{0x48,0x85,0xc0,0x0f,0x84});patches.push_back(out.size());targets.push_back(static_cast<std::size_t>(s.value));out.insert(out.end(),4,0);break;
        default:out.insert(out.end(),{0x48,0xb9});for(unsigned j=0;j<8;++j)out.push_back(static_cast<unsigned char>(s.value>>(8*j)));
            if(s.op==FlowOp::add)out.insert(out.end(),{0x48,0x01,0xc8});else if(s.op==FlowOp::mul)out.insert(out.end(),{0x48,0x0f,0xaf,0xc1});else out.insert(out.end(),{0x48,0x31,0xc8});break;
    }}offsets.push_back(out.size());out.push_back(0xc3);
    for(std::size_t i=0;i<patches.size();++i){const auto delta=offsets[targets[i]]-patches[i]-4;for(unsigned j=0;j<4;++j)out[patches[i]+j]=static_cast<unsigned char>(delta>>(8*j));}return out;
}
}

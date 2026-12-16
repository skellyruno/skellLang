#include "../runtime/flow_codegen.h"
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#elif defined(__x86_64__)
#include <sys/mman.h>
#endif
using namespace skell::native;
static U64 number(const char* s){U64 v=0;const auto end=s+std::strlen(s);auto r=std::from_chars(s,end,v);if(r.ec!=std::errc{}||r.ptr!=end||s==end)throw std::invalid_argument("unsigned decimal input required");return v;}
static std::vector<FlowStep> load(const char* file){std::ifstream in(file,std::ios::binary);if(!in)throw std::runtime_error("cannot open source");std::string s(16385,'\0');in.read(s.data(),static_cast<std::streamsize>(s.size()));s.resize(static_cast<std::size_t>(in.gcount()));if(in.bad()||s.size()>16384)throw std::runtime_error("source exceeds limit or read failed");return parse_flow(s);}
#if defined(_M_X64) || defined(__x86_64__)
class NativeFunction {
    void* p_=nullptr;std::size_t size_;using Fn=U64(*)(U64,U64);Fn fn_=nullptr;
public:
    explicit NativeFunction(const std::vector<unsigned char>& bytes):size_(bytes.size()){
#if defined(_WIN32)
        p_=VirtualAlloc(nullptr,size_,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);if(!p_)throw std::runtime_error("native allocation failed");std::memcpy(p_,bytes.data(),size_);DWORD old=0;if(!VirtualProtect(p_,size_,PAGE_EXECUTE_READ,&old)||!FlushInstructionCache(GetCurrentProcess(),p_,size_)){VirtualFree(p_,0,MEM_RELEASE);throw std::runtime_error("native protection failed");}
#else
        p_=mmap(nullptr,size_,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);if(p_==MAP_FAILED)throw std::runtime_error("native allocation failed");std::memcpy(p_,bytes.data(),size_);if(mprotect(p_,size_,PROT_READ|PROT_EXEC)){munmap(p_,size_);throw std::runtime_error("native protection failed");}
#endif
        static_assert(sizeof(fn_)==sizeof(p_),"function pointer representation");std::memcpy(&fn_,&p_,sizeof(fn_));
    }
    NativeFunction(const NativeFunction&)=delete;NativeFunction& operator=(const NativeFunction&)=delete;
    ~NativeFunction(){
#if defined(_WIN32)
        VirtualFree(p_,0,MEM_RELEASE);
#else
        munmap(p_,size_);
#endif
    }
    U64 operator()(U64 x,U64 y)const{return fn_(x,y);}
};
#endif
int main(int argc,char** argv){try{
    if(argc==2&&std::string_view(argv[1])=="--version"){std::cout<<"skell-flow 0.1 research\n";return 0;}
    if(argc!=5){std::cerr<<"usage: skell-flow run|interpret|verify source.flow x y\n";return 2;}
    const std::string_view mode=argv[1];if(mode!="run"&&mode!="interpret"&&mode!="verify")throw std::invalid_argument("unknown mode");const auto p=load(argv[2]);const auto x=number(argv[3]),y=number(argv[4]);
    if(mode=="interpret"){std::cout<<interpret_flow(p,x,y)<<'\n';return 0;}
#if defined(_M_X64) || defined(__x86_64__)
#if defined(_WIN32)
    NativeFunction fn(emit_flow_x64(p,true));
#else
    NativeFunction fn(emit_flow_x64(p,false));
#endif
    const auto value=fn(x,y);if(mode=="verify"&&value!=interpret_flow(p,x,y))throw std::runtime_error("native/interpreter mismatch");std::cout<<value<<'\n';return 0;
#else
    throw std::runtime_error("native x86-64 required; use interpret explicitly");
#endif
}catch(const std::exception& e){std::cerr<<"skell-flow: "<<e.what()<<'\n';return 1;}}

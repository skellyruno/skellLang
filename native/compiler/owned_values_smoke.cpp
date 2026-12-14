#include "../runtime/owned_values.h"
#include <cstdio>
#include <type_traits>
using namespace skell::runtime;
static_assert(!std::is_copy_constructible<OwnedNumbers>::value,"unique ownership");
static_assert(!std::is_copy_constructible<OwnedText>::value,"unique ownership");
static void square(std::int64_t n,double* out,const double* in){
    for(std::int64_t i=0;i<n;++i)out[i]=in[i]*in[i];
}
static void fail(std::int64_t,double*,const double*){throw std::runtime_error("test");}
int main(){
    OwnedNumbers values(1048576,2.);
    values.set(1048575,3.);
    WorkerPool pool(4);
    auto result=values.mapped(pool,square);
    if(result.at(1048575)!=9||result.at(0)!=4||values.at(1048575)!=3)return 1;
    bool rejected=false;
    try{(void)values.mapped(pool,fail);}catch(const std::runtime_error&){rejected=true;}
    if(!rejected||values.at(0)!=2)return 2;
    OwnedNumbers moved=std::move(result);
    if(result.size()!=0||moved.size()!=1048576)return 3;
    rejected=false;try{moved.append(1);}catch(const std::length_error&){rejected=true;}
    if(!rejected)return 4;
    OwnedText text("Skelly");text.append("\xE2\x98\x83");text.append("\xF0\x9F\xA9\xBB");
    if(text.bytes()!=13||text.scalars()!=8)return 5;
    const auto prior=text.copy();
    for(const char* bad:{"\xC0\x80","\xED\xA0\x80","\xF4\x90\x80\x80","\xE2\x98"}){
        rejected=false;try{text.append(bad);}catch(const std::invalid_argument&){rejected=true;}
        if(!rejected||text.copy()!=prior)return 6;
    }
    OwnedText moved_text=std::move(text);
    if(text.bytes()!=0||text.scalars()!=0||moved_text.copy()!=prior)return 7;
    std::puts("PASS: owned dynamic numbers and UTF-8 strings, move semantics, transactional maps and bounds");
}

#include "rune_lexer.h"
#include <array>
#include <cstdio>
#include <random>
#include <string>

extern "C" double sk_scan(double,double,double);
extern "C" double sk_mix(double);

static bool compare(const std::string& source){
    using namespace skell;
    std::array<Token,128> expected{};
    std::size_t count=0;
    const auto status=lex_rune(source.data(),source.size(),expected.data(),expected.size(),count,true);
    const auto byte=[&](std::size_t i){
        return i<source.size()?static_cast<int>(static_cast<unsigned char>(source[i])):-1;
    };
    std::size_t i=0,used=0;
    while(i<source.size()){
        const auto start=i;
        double state=0;
        for(;;){
            const double next=sk_scan(state,byte(i),byte(i+1));
            if(next==-1)return status==LexStatus::invalid;
            if(next==0)break;
            if(i==source.size()||next<1||next>9)return false;
            state=next;
            ++i;
        }
        if(i==start)return false;
        if(state==6)continue;
        if(used==expected.size())return status==LexStatus::limit;
        if(used>=count||expected[used].start!=start||expected[used].size!=i-start)return false;
        ++used;
    }
    return status==LexStatus::ok&&used==count;
}

int main(){
    for(int i=-4096;i<=4096;++i){
        const double x=i/16.;
        if(sk_mix(x)!=(x+x+3)+x*x-x)return 1;
    }
    for(const auto& s:{"", "item.flag and data.value2", "values[0]+a2[123]", ".2!=42.1", "a[", "a[]", "a[1", "a[1b]", "1.2.3", "x<=y and b>=a", "a == b"})
        if(!compare(s))return 2;
    if(!compare(std::string(129,'+')))return 3;
    for(int i=0;i<256;++i)if(!compare(std::string(1,static_cast<char>(i))))return 4;
    const std::string alphabet="abcXYZ901_[] .\t+-,!*/<>=()";
    std::mt19937 rng(504);
    for(int trial=0;trial<20000;++trial){
        std::string s;
        const auto length=rng()%80;
        for(unsigned j=0;j<length;++j)s+=alphabet[rng()%alphabet.size()];
        if(!compare(s)){std::fprintf(stderr,"scanner mismatch trial %d\n",trial);return 5;}
    }
    std::puts("PASS: 20000 scanner mutations, all byte values and 8193 linked collection results");
}

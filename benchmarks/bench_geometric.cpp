#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <stdexcept>
extern "C" double sk_prior0(double,double,double), sk_scalar0(double,double,double),
                  sk_table0(double,double,double);
using Fn = double(*)(double,double,double);
using U = uint32_t;
using W = uint64_t;

static U word(double x) {
    if (!(x >= 0 && x <= 4294967295.) || std::trunc(x) != x)
        throw std::domain_error("word");
    return U(x);
}
// Independent diagonalization gives y coefficient (5^n - (-1)^n)/6.
// Compute modulo 2^33 before halving, then multiply by inverse of 3.
static double result(U n, U x, U y, W p) {
    W sign = n & 1 ? ~W(0) : W(1);
    return U(p*x + ((p-sign)>>1)*2863311531u*y);
}
static double doubling(double count, double a, double b) {
    U n=word(count);
    W p=1, base=5;
    for (U k=n; k; k>>=1,base*=base) if (k&1) p*=base;
    return result(n,word(a),word(b),p);
}
static constexpr auto make_table() {
    std::array<std::array<W,256>,4> t{};
    W base=5;
    for (auto& row:t) {
        W p=1;
        for(auto& v:row) { v=p; p*=base; }
        base=p;
    }
    return t;
}
static double lookup(double count, double a, double b) {
    constexpr static auto t=make_table();
    U n=word(count);
    W p=t[0][n&255]*t[1][(n>>8)&255]*t[2][(n>>16)&255]*t[3][n>>24];
    return result(n,word(a),word(b),p);
}
struct Input {double n,x,y;};
int main() {
    std::mt19937 rng(36017);
    std::array<Fn,5> fs{sk_prior0,sk_scalar0,sk_table0,doubling,lookup};
    const char* names[]={"prior","scalar","table","cpp_power","cpp_lookup"};
    puts("steps,round,order,backend,ns_per_call,checksum");
    for (U size:{1u,16u,1024u,1048576u,4294967295u,0u}) {
        std::array<Input,257> data{};
        W expected=0;
        for (auto& v:data) {
            v={double(size?size:rng()),double(rng()),double(rng())};
            auto e=doubling(v.n,v.x,v.y);
            for(auto f:fs) if(f(v.n,v.x,v.y)!=e) return 1;
            expected+=U(e);
        }
        std::array<int,5> order{0,1,2,3,4};
        for(int round=-3;round<11;++round) {
            std::shuffle(order.begin(),order.end(),rng);
            int pos=0;
            for(auto id:order) {
                auto f=fs[id];
                W sum=0;
                constexpr int repeats=128;
                auto start=std::chrono::steady_clock::now();
                for(int k=0;k<repeats;++k) for(auto v:data) sum+=U(f(v.n,v.x,v.y));
                double ns=std::chrono::duration<double,std::nano>(
                    std::chrono::steady_clock::now()-start).count()/(data.size()*repeats);
                if(sum!=expected*repeats) return 2;
                if(round>=0) std::printf("%u,%d,%d,%s,%.6f,%llu\n",size,round,pos++,names[id],ns,sum);
            }
        }
    }
}

#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
struct Law {
    unsigned a=0,b=0,c=0,m=2;
    unsigned apply(unsigned x) const{return ((a*x+b)*x+c)%m;}
};
using Edge=std::pair<unsigned,unsigned>;
// Search a bounded hierarchy of constant, affine and quadratic laws.
// Require all observations and reject underdetermined minimum-degree laws.
Law infer(const std::vector<Edge>& edges,unsigned m){
    if(m<3||m>31||edges.size()<3||edges.size()>m)throw std::invalid_argument("law evidence budget");
    std::array<bool,32> seen{};
    for(const auto& edge:edges){
        if(edge.first>=m||edge.second>=m||seen[edge.first])throw std::invalid_argument("law evidence");
        seen[edge.first]=true;
    }
    for(unsigned degree=0;degree<=2;++degree){
        unsigned matches=0;Law found;
        for(unsigned a=0;a<(degree==2?m:1u);++a)
            for(unsigned b=0;b<(degree>=1?m:1u);++b)
                for(unsigned c=0;c<m;++c){
                    if((degree==2&&!a)||(degree==1&&!b))continue;
                    const Law test{a,b,c,m};
                    if(std::all_of(edges.begin(),edges.end(),[&](const Edge& edge){return test.apply(edge.first)==edge.second;})){
                        found=test;if(++matches>1)throw std::domain_error("ambiguous law");
                    }
                }
        if(matches==1)return found;
    }
    throw std::domain_error("no supported law");
}
// Exponentiation by squaring of affine composition; general quadratic
// recurrence uses bounded explicit evaluation, not an invalid affine shortcut.
unsigned iterate(Law law,unsigned x,unsigned steps){
    if(x>=law.m||steps>4096)throw std::invalid_argument("composition budget");
    if(law.a){for(unsigned i=0;i<steps;++i)x=law.apply(x);return x;}
    unsigned multiplier=law.b,offset=law.c;
    while(steps){
        if(steps&1u)x=(multiplier*x+offset)%law.m;
        offset=(multiplier*offset+offset)%law.m;
        multiplier=multiplier*multiplier%law.m;steps>>=1u;
    }
    return x;
}
void law_test(){
    std::size_t laws=0,cases=0;
    for(unsigned m:{7u,11u,19u})for(unsigned a:{0u,1u,2u})for(unsigned b:{0u,1u,3u})for(unsigned c:{0u,2u,4u}){
        const Law oracle{a,b,c,m};
        const auto fit=infer({{0,oracle.apply(0)},{2,oracle.apply(2)},{4,oracle.apply(4)},{6,oracle.apply(6)}},m);
        ++laws;
        for(unsigned x=1;x<m;++x){
            if(x==2||x==4||x==6)continue;
            for(unsigned depth:{0u,1u,2u,7u,31u,127u}){
                unsigned expected=x;for(unsigned j=0;j<depth;++j)expected=oracle.apply(expected);
                if(iterate(fit,x,depth)!=expected)throw std::logic_error("law generalization");
                ++cases;
            }
        }
    }
    bool rejected=false;
    try{(void)infer({{0,0},{1,0},{2,0},{3,1}},7);}catch(const std::domain_error&){rejected=true;}
    if(!rejected)throw std::logic_error("unsupported law accepted");
    // A composite ring can admit distinct quadratics on sparse inputs.
    rejected=false;
    try{(void)infer({{0,0},{2,0},{4,4}},8);}catch(const std::domain_error&){rejected=true;}
    if(!rejected)throw std::logic_error("ambiguous law accepted");
    std::printf("Structural law search: %zu laws, %zu unseen input/depth cases\n",laws,cases);
}
// Static shape-specialized graph source generator: A*B+A. The input
// matrices are affine functions of two scalar arguments, not arbitrary
// buffers. Two schedules preserve increasing-k arithmetic.
std::string emit_graph(){
    std::ostringstream out;out<<"skelly rune 2\n";
    for(unsigned n:{2u,3u,4u})for(unsigned variant=0;variant<2;++variant){
        const auto name=std::string("graph")+std::to_string(n)+(variant?"staged":"inline");
        out<<"skell recipe "<<name<<" with row as number, col as number, x as number, y as number yields number\n";
        out<<"skell let a as tensor = "<<n<<','<<n<<": [";
        for(unsigned i=0;i<n*n;++i)out<<(i?", ":"")<<"x+"<<i;
        out<<"]\nskell let b as tensor = "<<n<<','<<n<<": [";
        for(unsigned i=0;i<n*n;++i)out<<(i?", ":"")<<"y-"<<i;
        out<<"]\nskell let result as tensor = allocate "<<n<<','<<n<<"\n";
        for(unsigned i=0;i<n;++i)for(unsigned j=0;j<n;++j){
            if(variant){
                out<<"skell var acc"<<i<<j<<" = 0\n";
                for(unsigned k=0;k<n;++k)
                    out<<"skell set acc"<<i<<j<<" = acc"<<i<<j<<"+(cell a at "<<i<<','<<k<<")*(cell b at "<<k<<','<<j<<")\n";
                out<<"skell put result at "<<i<<','<<j<<" = acc"<<i<<j<<"+(cell a at "<<i<<','<<j<<")\n";
            }else{
                out<<"skell put result at "<<i<<','<<j<<" = 0";
                for(unsigned k=0;k<n;++k)out<<"+(cell a at "<<i<<','<<k<<")*(cell b at "<<k<<','<<j<<')';
                out<<"+(cell a at "<<i<<','<<j<<")\n";
            }
        }
        out<<"skell return cell result at row,col\nskell end\nreveal "<<name<<'\n';
    }
    out<<"awaken\n";return out.str();
}
void save(const char* path,const std::string& data){
    std::FILE* file=nullptr;
#ifdef _MSC_VER
    if(fopen_s(&file,path,"wbx")!=0)file=nullptr;
#else
    file=std::fopen(path,"wbx");
#endif
    if(!file)throw std::runtime_error("exclusive output");
    const auto written=std::fwrite(data.data(),1,data.size(),file);const auto closed=std::fclose(file);
    if(written!=data.size()||closed!=0)throw std::runtime_error("output write");
}
}
int main(int argc,char** argv){
    try{
        if(argc>2)return 2;
        law_test();
        if(argc==2)save(argv[1],emit_graph());
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}

#include "rune_symbolic.h"
#include "../runtime/scientific.h"
#include <cstdio>
#include <sstream>
namespace {
using namespace skell;
struct Random {
    std::uint64_t state;
    std::size_t below(std::size_t n){state=state*6364136223846793005ULL+1442695040888963407ULL;return static_cast<std::size_t>((state>>32)%n);}
};
Polynomial generate(Random& rng){
    PolynomialRing ring(Kind::u64);Polynomial p;
    const auto count=4+rng.below(10);
    for(std::size_t i=0;i<count;++i){
        Monomial term;const auto degree=1+rng.below(4);
        for(std::size_t j=0;j<degree;++j)term.push_back(rng.below(4));
        std::sort(term.begin(),term.end());ring.insert(p,term,Coefficient(std::to_string(1+rng.below(3))));
    }
    return p;
}
std::string identity(const Polynomial& p){
    std::string key;
    for(const auto& t:p){key+=':';for(auto v:t.first)key+=static_cast<char>('a'+v);key+='=';key+=t.second.decimal();}
    return key;
}
struct Sample {std::array<double,AwakenProfile::features> x;double target;};
using Samples=std::vector<Sample>;
Samples collect(const std::vector<Polynomial>& cases){
    Samples out;
    for(const auto& p:cases)for(const auto& order:factor_orders(p)){
        const auto plan=ordered_candidate(Kind::u64,p,128,order);
        if(plan)out.push_back({order_features(p,order),static_cast<double>(plan.nodes.size())/128.});
    }
    return out;
}
AwakenProfile fit(const Samples& data){
    constexpr auto n=AwakenProfile::features;
    math::Numbers a(n*n,0.),b(n,0.);
    for(const auto& row:data)for(std::size_t i=0;i<n;++i){
        b[i]+=row.x[i]*row.target;
        for(std::size_t j=0;j<n;++j)a[i*n+j]+=row.x[i]*row.x[j];
    }
    for(std::size_t i=0;i<n;++i)a[i*n+i]+=.01;
    const auto solution=math::solve(a,b,n);
    AwakenProfile p;std::copy(solution.begin(),solution.end(),p.weights.begin());p.validate();return p;
}
double mse(const Samples& samples,const AwakenProfile& model){
    double error=0.;for(const auto& r:samples){const auto d=model.score(r.x)-r.target;error+=d*d;}
    return error/static_cast<double>(samples.size());
}
void save(const AwakenProfile& model,const char* path){
    std::ostringstream output;model.write(output);const auto data=output.str();
    std::FILE* f=nullptr;
#ifdef _MSC_VER
    if(fopen_s(&f,path,"wbx")!=0)f=nullptr;
#else
    f=std::fopen(path,"wbx");
#endif
    if(!f)throw std::runtime_error("cannot exclusively create profile");
    const auto written=std::fwrite(data.data(),1,data.size(),f);const auto closed=std::fclose(f);
    if(written!=data.size()||closed!=0)throw std::runtime_error("profile write failed");
}
}
int main(int argc,char** argv){
    try{
        if(argc>2)return 2;
        Random rng{0x65aef5d2c093b117ULL};
        std::vector<Polynomial> training,holdout;std::set<std::string> seen;
        for(std::size_t attempts=0;attempts<4096&&training.size()+holdout.size()<512;++attempts){
            auto p=generate(rng);
            if(factor_orders(p).empty()||!seen.insert(identity(p)).second)continue;
            if(training.size()<384)training.push_back(std::move(p));else holdout.push_back(std::move(p));
        }
        if(training.size()!=384||holdout.size()!=128)return 3;
        const auto train=collect(training),test=collect(holdout);
        if(train.size()<1000||test.size()<300)return 4;
        const auto model=fit(train);
        AwakenProfile constant;
        for(const auto& r:train)constant.weights[0]+=r.target/static_cast<double>(train.size());
        const auto before=mse(test,constant),after=mse(test,model);
        std::size_t baseline_nodes=0,learned_nodes=0,oracle_nodes=0,wins=0;
        for(const auto& p:holdout){
            const auto baseline=search_symbolic(Kind::u64,p,128);
            const auto learned=search_symbolic(Kind::u64,p,128,&model);
            if(!baseline||!learned||!verify_symbolic(learned,p)||symbolic_cost(learned)>symbolic_cost(baseline))return 5;
            auto optimal=baseline;
            for(const auto& order:factor_orders(p)){
                const auto candidate=ordered_candidate(Kind::u64,p,128,order);
                if(candidate&&symbolic_cost(candidate)<symbolic_cost(optimal))optimal=candidate;
            }
            baseline_nodes+=baseline.nodes.size();learned_nodes+=learned.nodes.size();oracle_nodes+=optimal.nodes.size();
            if(symbolic_cost(learned)<symbolic_cost(baseline))++wins;
        }
        std::printf("Awaken learned policy: %zu train polynomials/%zu candidates, %zu held-out/%zu candidates, cost MSE %.9g -> %.9g, baseline %zu nodes, learned %zu, exhaustive %zu, %zu wins\n",
            training.size(),train.size(),holdout.size(),test.size(),before,after,baseline_nodes,learned_nodes,oracle_nodes,wins);
        if(!(after<before)||learned_nodes>baseline_nodes||oracle_nodes>learned_nodes)return 6;
        std::ostringstream serialized;model.write(serialized);
        std::istringstream input(serialized.str());const auto restored=AwakenProfile::read(input);
        if(restored.weights!=model.weights)return 7;
        if(argc==2)save(restored,argv[1]);
        std::puts("PASS: learned structural cost, disjoint evaluation, proof-gated selection and profile round trip");
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}

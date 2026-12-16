#include "../runtime/neural.h"
#include "../runtime/quantum.h"
#include <chrono>
#include <cstdio>
using namespace skell::math;
namespace q=skell::quantum;
static int neural(){
    DenseNetwork check({2,5,4,3},17);
    const Numbers x={.2,.5,-.8,.4,.9,-.1};
    const std::vector<std::size_t> y={0,2,1};
    check.differentiate(x,y);
    const auto analytic=check.gradient(),base=check.parameters();
    double max_error=0.;
    for(std::size_t i=0;i<base.size();++i){
        auto p=base;p[i]+=1e-5;check.set_parameters(p);const auto hi=check.loss(x,y);
        p[i]-=2e-5;check.set_parameters(p);const auto lo=check.loss(x,y);
        max_error=std::max(max_error,std::abs((hi-lo)/2e-5-analytic[i]));
    }
    if(max_error>2e-8)return 1;
    DenseNetwork model({2,32,16,2},43);
    Numbers train;std::vector<std::size_t> labels;
    for(int i=-8;i<=8;++i)for(int j=-8;j<=8;++j){
        const double a=static_cast<double>(i)/8.,b=static_cast<double>(j)/8.;
        train.push_back(a);train.push_back(b);labels.push_back(a*a+b*b>.50?1u:0u);
    }
    const double before=model.loss(train,labels);
    const auto start=std::chrono::steady_clock::now();
    Numbers batch(128);std::vector<std::size_t> classes(64);
    std::uint64_t seed=19;
    for(unsigned step=0;step<800;++step){
        for(std::size_t j=0;j<64;++j){
            seed=seed*6364136223846793005ULL+1;
            const auto at=static_cast<std::size_t>((seed>>32)%labels.size());
            batch[2*j]=train[2*at];batch[2*j+1]=train[2*at+1];classes[j]=labels[at];
        }
        model.train(batch,classes,.012);
    }
    const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    const double after=model.loss(train,labels);
    std::size_t correct=0,total=0;
    // Offset grid, disjoint from all training points.
    for(int i=-16;i<16;++i)for(int j=-16;j<16;++j){
        const double a=(static_cast<double>(i)+.5)/16.,b=(static_cast<double>(j)+.5)/16.;
        correct+=model.predict({a,b})==(a*a+b*b>.50?1u:0u)?1u:0u;++total;
    }
    const double accuracy=static_cast<double>(correct)/static_cast<double>(total);
    if(!(after<before*.3&&accuracy>=.94&&model.steps()==800))return 2;
    const auto trained=model.parameters();
    bool rejected=false;try{model.train({0.,0.},{2},.01);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected||model.parameters()!=trained||model.steps()!=800)return 3;
    std::printf("AI training: %zu parameters, %llu Adam steps, loss %.9f -> %.9f, held-out %zu/%zu (%.3f%%), gradient error %.3g, %.3f ms\n",
        trained.size(),static_cast<unsigned long long>(model.steps()),before,after,correct,total,accuracy*100.,max_error,elapsed);
    return 0;
}
static int quantum(){
    using q::Gate;
    q::Circuit bell(2);bell.append(Gate::h,0);bell.append(Gate::cx,0,1);
    q::StateVector state(2);state.execute(bell);
    const auto& a=state.amplitudes();
    if(std::abs(std::norm(a[0])-.5)>1e-12||std::abs(std::norm(a[3])-.5)>1e-12||
       std::abs(a[1])+std::abs(a[2])>1e-12)return 10;
    if(bell.openqasm()!="OPENQASM 3.0;\ninclude \"stdgates.inc\";\nqubit[2] q;\nh q[0];\ncx q[0], q[1];\n")return 11;
    q::Circuit ghz(20);ghz.append(Gate::h,0);
    for(std::size_t k=1;k<20;++k)ghz.append(Gate::cx,0,k);
    const auto start=std::chrono::steady_clock::now();
    q::StateVector large(20);large.execute(ghz);
    const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    const auto& g=large.amplitudes();
    if(std::abs(large.norm()-1.)>1e-12||std::abs(std::norm(g.front())-.5)>1e-12||std::abs(std::norm(g.back())-.5)>1e-12)return 12;
    for(std::size_t i=1;i+1<g.size();++i)if(g[i]!=Complex{})return 13;
    q::Circuit mixed(4),inverse(4);
    mixed.append(Gate::h,1);mixed.append(Gate::rx,0,0,.37);mixed.append(Gate::ry,2,0,-.91);
    mixed.append(Gate::cp,1,2,.81);mixed.append(Gate::rz,3,0,.21);mixed.append(Gate::swap,0,3);
    mixed.append(Gate::cz,2,3);mixed.append(Gate::cx,1,0);
    for(auto it=mixed.instructions().rbegin();it!=mixed.instructions().rend();++it)
        inverse.append(it->gate,it->a,it->b,-it->angle);
    for(std::size_t basis=0;basis<16;++basis){
        q::StateVector trial(4,basis);trial.execute(mixed);trial.execute(inverse);
        for(std::size_t j=0;j<16;++j)if(std::abs(trial.amplitudes()[j]-Complex(j==basis?1.:0.,0.))>2e-12)return 14;
    }
    q::Circuit redundant(2);redundant.append(Gate::h,0);redundant.append(Gate::cx,0,1);
    redundant.append(Gate::cx,0,1);redundant.append(Gate::h,0);
    if(!redundant.simplified().instructions().empty())return 15;
    // Variational quantum optimization via the parameter-shift derivative.
    const auto expectation=[](double theta){
        q::Circuit circuit(1);circuit.append(Gate::ry,0,0,theta);
        q::StateVector v(1);v.execute(circuit);return v.expectation_z(0);
    };
    double theta=.3;const double pi=std::acos(-1.);
    for(unsigned k=0;k<100;++k)theta-=.1*(expectation(theta+pi/2)-expectation(theta-pi/2))*.5;
    if(expectation(theta)>-.99999)return 16;
    bool rejected=false;try{bell.append(Gate::cx,0,0);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected||bell.instructions().size()!=2)return 17;
    std::printf("Quantum: 20-qubit GHZ, %zu amplitudes, norm %.12f, %.3f ms, inverse on 16 basis states, variational energy %.12f\n",g.size(),large.norm(),elapsed,expectation(theta));
    return 0;
}
int main(){
    const auto a=neural();if(a)return a;
    const auto b=quantum();if(b)return b;
    std::puts("PASS: multilayer AI training, independent gradient, held-out classification, circuit export, quantum state and variational optimization");
}

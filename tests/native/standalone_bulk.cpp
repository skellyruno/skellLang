#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <limits>
#include <vector>
#include "../../native/runtime/numbers.h"
#include "../../native/runtime/cpu_dispatch.h"
extern "C" void skell_batch_integrate(std::int64_t,double*,const double*,const double*,const double*);
extern "C" double sk_integrate(double,double,double);
extern "C" void skell_uniform_integrate(std::int64_t,double*,const double*,const double*,double);
extern "C" void skell_uniform_integrate_avx2(std::int64_t,double*,const double*,const double*,double);
extern "C" void skell_uniform_integrate_avx512(std::int64_t,double*,const double*,const double*,double);
int main(int argc,char** argv){
    if(argc==2){
        const double x[]={1.,std::numeric_limits<double>::quiet_NaN()},v[]={0.,0.},dt[]={1.,1.};double out[2]{};
        skell_batch_integrate(2,out,x,v,dt);
        return 0;
    }
    (void)argv;
    const auto cpu=skell::runtime::cpu_features();
    const auto portable=skell_uniform_integrate;
    const auto selected=skell::runtime::select_kernel(cpu,portable,skell_uniform_integrate_avx2,skell_uniform_integrate_avx512);
    const auto wide=skell::runtime::select_kernel(cpu,portable,skell_uniform_integrate_avx2,skell_uniform_integrate_avx512,true);
    if(skell::runtime::select_kernel(skell::runtime::CpuFeatures{},portable,skell_uniform_integrate_avx2,skell_uniform_integrate_avx512,true)!=portable)return 7;
    std::printf("Runtime ISA capabilities AVX2=%d AVX512F=%d\n",int(cpu.avx2),int(cpu.avx512));
    skell_batch_integrate(0,nullptr,nullptr,nullptr,nullptr);
    skell_uniform_integrate(0,nullptr,nullptr,nullptr,0.);
    for(std::int64_t n:{1,2,3,7,8,9,63,64,65,8191,8192,262144}){
        std::vector<double>x(static_cast<std::size_t>(n)),v(x),dt(x),out(x),ref(x);
        for(std::int64_t i=0;i<n;++i){x[i]=double(i-37)/32;v[i]=double(i%77-38);dt[i]=1./60.;}
        x[0]=v[0]=-0.;dt[0]=1.;
        for(std::int64_t i=0;i<n;++i)ref[i]=sk_integrate(x[i],v[i],dt[i]);
        skell_batch_integrate(n,out.data(),x.data(),v.data(),dt.data());
        if(std::memcmp(out.data(),ref.data(),out.size()*sizeof(double)))return 1;
        x[0]=std::ldexp(1.,300);v[0]=0;
        skell_batch_integrate(n,out.data(),x.data(),v.data(),dt.data());
        if(out[0]!=x[0])return 2;
        for(std::int64_t i=0;i<n;++i)ref[i]=sk_integrate(x[i],v[i],1./60.);
        skell_uniform_integrate(n,out.data(),x.data(),v.data(),1./60.);
        if(std::memcmp(out.data(),ref.data(),out.size()*sizeof(double)))return 3;
        for(auto kernel:{selected,wide}){
            kernel(n,out.data(),x.data(),v.data(),1./60.);
            if(std::memcmp(out.data(),ref.data(),out.size()*sizeof(double)))return 8;
        }
        for(unsigned workers:{1u,2u,4u,8u}){
            skell::runtime::map_uniform(out,x,v,1./60.,skell_uniform_integrate,workers,4096);
            if(std::memcmp(out.data(),ref.data(),out.size()*sizeof(double)))return 4;
        }
        if(n!=8192)continue;
        x[0]=0.;
        using clock=std::chrono::steady_clock;
        std::vector<double> scalar,bulk,uniform,dispatched;
        for(int t=0;t<9;++t){
            for(int k=0;k<4;++k){
                const int mode=(k+t)%4;
                const auto start=clock::now();
                for(int r=0;r<256;++r){
                    if(mode==1)skell_batch_integrate(n,out.data(),x.data(),v.data(),dt.data());
                    else if(mode==2)skell_uniform_integrate(n,out.data(),x.data(),v.data(),1./60.);
                    else if(mode==3)selected(n,out.data(),x.data(),v.data(),1./60.);
                    else for(std::int64_t i=0;i<n;++i)out[i]=sk_integrate(x[i],v[i],dt[i]);
                }
                const auto ms=std::chrono::duration<double,std::milli>(clock::now()-start).count();
                (mode==0?scalar:mode==1?bulk:mode==2?uniform:dispatched).push_back(ms);
            }
        }
        std::sort(scalar.begin(),scalar.end());std::sort(bulk.begin(),bulk.end());
        std::sort(uniform.begin(),uniform.end());std::sort(dispatched.begin(),dispatched.end());
        std::printf("Hardware dispatch: portable %.6f ms selected %.6f ms speedup %.3fx\n",uniform[4],dispatched[4],uniform[4]/dispatched[4]);
        std::printf("Guarded native bulk: scalar %.6f ms bulk %.6f ms uniform %.6f ms speedup %.3fx / %.3fx\n",scalar[4],bulk[4],uniform[4],scalar[4]/bulk[4],scalar[4]/uniform[4]);
    }
    {
        const std::size_t n=1048576;
        skell::runtime::Numbers x(n,.25),v(n,.5),out,ref(n);
        for(std::size_t i=0;i<n;++i)ref[i]=sk_integrate(x[i],v[i],1./60.);
        std::vector<double> serial,parallel,persistent;
        skell::runtime::WorkerPool pool(4);
        for(int trial=0;trial<9;++trial)for(int k=0;k<3;++k){
            const int mode=(trial+k)%3;
            const auto start=std::chrono::steady_clock::now();
            for(int r=0;r<12;++r){
                if(mode==2)skell::runtime::map_uniform(pool,out,x,v,1./60.,skell_uniform_integrate);
                else skell::runtime::map_uniform(out,x,v,1./60.,skell_uniform_integrate,mode==1?4:1);
            }
            const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            if(std::memcmp(out.data(),ref.data(),out.size()*sizeof(double)))return 5;
            (mode==0?serial:mode==1?parallel:persistent).push_back(ms);
        }
        std::sort(serial.begin(),serial.end());std::sort(parallel.begin(),parallel.end());
        std::sort(persistent.begin(),persistent.end());
        std::printf("Native collections: serial %.6f ms 4-worker %.6f ms persistent %.6f ms speedup %.3fx / %.3fx\n",serial[4],parallel[4],persistent[4],serial[4]/parallel[4],serial[4]/persistent[4]);
        bool rejected=false;
        try{skell::runtime::map_uniform(x,x,v,1.,skell_uniform_integrate);}catch(const std::invalid_argument&){rejected=true;}
        if(!rejected)return 6;
    }
    std::puts("PASS: guarded native bulk exact output, scalar fallback, tails, native collections and multicore");
}

#include "../runtime/scientific.h"
#include <chrono>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>
using namespace skell::math;
static std::atomic<std::size_t> allocations{0};
void* operator new(std::size_t n){++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{std::free(p);}
void operator delete(void* p,std::size_t) noexcept{std::free(p);}
int main(){
    if(dot({1e16,1.,-1e16},{1.,1.,1.})!=1.)return 1;
    const auto stat=statistics({1,2,3,4,5});
    if(stat.count!=5||stat.mean!=3||stat.variance!=2||stat.minimum!=1||stat.maximum!=5)return 2;
    if(matmul({1,2,3,4,5,6},{7,8,9,10,11,12},2,3,2)!=Numbers{58,64,139,154})return 3;
    auto x=solve({0,2,1,3},{4,7},2);
    if(std::abs(x[0]-1)>1e-12||std::abs(x[1]-2)>1e-12)return 4;
    bool rejected=false;try{(void)solve({1,2,2,4},{1,2},2);}catch(const std::domain_error&){rejected=true;}
    if(!rejected)return 5;
    const double pi=std::acos(-1.);
    for(std::size_t n:{1u,2u,4u,16u,64u,256u}){
        FFTPlan plan(n);
        std::vector<Complex> data(n);
        for(std::size_t i=0;i<n;++i)data[i]={std::sin(static_cast<double>(i)*.31),std::cos(static_cast<double>(i)*.17)};
        const auto original=data;
        const auto before=allocations.load();
        if(!plan.execute(data)||allocations!=before)return 6;
        for(std::size_t k=0;k<n;++k){
            Complex ref{};
            for(std::size_t j=0;j<n;++j){
                const double phase=-2*pi*static_cast<double>(k*j)/static_cast<double>(n);
                ref+=original[j]*Complex(std::cos(phase),std::sin(phase));
            }
            if(std::abs(data[k]-ref)>1e-9)return 7;
        }
        if(!plan.execute(data,true)||allocations!=before)return 8;
        for(std::size_t i=0;i<n;++i)if(std::abs(data[i]-original[i])>1e-11)return 9;
        data[0]={std::numeric_limits<double>::infinity(),0};
        if(plan.execute(data)||!std::isinf(data[0].real()))return 10;
    }
    const BigUInt a("12345678901234567890"),b("98765432109876543210");
    if((a+b).decimal()!="111111111011111111100"||(a*b).decimal()!="1219326311370217952237463801111263526900")return 11;
    const std::string digits(2000,'9');
    if((BigUInt(digits)+BigUInt("1")).decimal()!="1"+std::string(2000,'0'))return 12;
    if((BigUInt(digits)*BigUInt(digits)).decimal()!=std::string(1999,'9')+"8"+std::string(1999,'0')+"1")return 13;
    rejected=false;try{(void)BigUInt("12x");}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)return 14;
    // Matmul reference follows identical k order and strict FP settings.
    constexpr std::size_t n=192;
    Numbers m(n*n),v(n*n);
    for(std::size_t i=0;i<m.size();++i){m[i]=static_cast<double>(i%31)/16.;v[i]=static_cast<double>(i%23)/16.;}
    const auto reference=[&](){
        Numbers result(n*n);
        for(std::size_t i=0;i<n;++i)for(std::size_t j=0;j<n;++j)
            for(std::size_t k=0;k<n;++k)result[i*n+j]+=m[i*n+k]*v[k*n+j];
        return result;
    };
    skell::runtime::WorkerPool pool(4);
    std::vector<double> ref_times,fast_times,parallel_times;
    const auto expected=reference();
    for(int trial=0;trial<7;++trial)for(int j=0;j<3;++j){
        const int mode=(trial+j)%3;const auto start=std::chrono::steady_clock::now();
        const auto actual=mode==2?matmul(pool,m,v,n,n,n):mode==1?matmul(m,v,n,n,n):reference();
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        if(actual!=expected)return 15;
        (mode==2?parallel_times:mode==1?fast_times:ref_times).push_back(ms);
    }
    std::sort(ref_times.begin(),ref_times.end());std::sort(fast_times.begin(),fast_times.end());
    std::sort(parallel_times.begin(),parallel_times.end());
    std::printf("Scientific 192x192 matmul reference %.6f ms tiled %.6f ms parallel %.6f ms speedup %.3fx / %.3fx\n",ref_times[3],fast_times[3],parallel_times[3],ref_times[3]/fast_times[3],ref_times[3]/parallel_times[3]);
    for(std::size_t rows:{1u,17u,33u,65u}){
        constexpr std::size_t inner=67,cols=71;
        Numbers left(rows*inner),right(inner*cols);
        for(std::size_t i=0;i<left.size();++i)left[i]=(static_cast<double>(i%31)-15.)/16.;
        for(std::size_t i=0;i<right.size();++i)right[i]=(static_cast<double>(i%23)-11.)/16.;
        if(matmul(pool,left,right,rows,inner,cols)!=matmul(left,right,rows,inner,cols))return 16;
    }
    std::puts("PASS: compensated dot, statistics, matrix parity, pivoted solve, FFT/DFT parity, allocation-free FFT execution and exact large integers");
}

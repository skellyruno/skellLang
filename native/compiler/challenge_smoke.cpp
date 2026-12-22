#include "../runtime/sparse.h"
#include <chrono>
#include <cstdio>
using namespace skell::math;
int large_challenge(){
    constexpr std::size_t width=1024,n=width*width;
    constexpr double shift=2.;
    Numbers expected(n),rhs(n);
    for(std::size_t i=0;i<n;++i)
        expected[i]=static_cast<double>(i%97)/64.-.5+std::sin(static_cast<double>(i)*.013);
    const auto stencil=[&](const Numbers& x,std::size_t i){
        // Independent boundary handling and summation grouping.
        double neighbors=0.;
        if(i%width)neighbors+=x[i-1];
        if(i%width!=width-1)neighbors+=x[i+1];
        if(i>=width)neighbors+=x[i-width];
        if(i+width<n)neighbors+=x[i+width];
        return (4.+shift)*x[i]-neighbors;
    };
    for(std::size_t i=0;i<n;++i)rhs[i]=stencil(expected,i);
    const auto start=std::chrono::steady_clock::now();
    const auto solved=screened_poisson(width,width,shift,rhs,1e-10);
    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    double rr=0.,bb=0.,error=0.;
    for(std::size_t i=0;i<n;++i){
        const auto residual=stencil(solved.x,i)-rhs[i];
        rr+=residual*residual;bb+=rhs[i]*rhs[i];
        error=std::max(error,std::abs(solved.x[i]-expected[i]));
    }
    const auto independent=std::sqrt(rr/bb);
    if(!solved.converged||independent>2e-10||error>1e-7)return 20;
    // Exact small rectangular operator and degenerate one-cell case.
    const auto small=screened_poisson(1,2,2.,{4.,11.});
    if(!small.converged||std::abs(small.x[0]-1.)>1e-10||std::abs(small.x[1]-2.)>1e-10)return 21;
    const auto one=screened_poisson(1,1,2.,{12.});
    if(!one.converged||one.x[0]!=2.)return 22;
    const auto early=screened_poisson(1,2,2.,{4.,11.},1e-14,1);
    if(early.converged||early.iterations!=1)return 23;
    bool rejected=false;try{(void)screened_poisson(1,1,0.,{1.});}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)return 24;
    std::printf("Challenge screened Poisson 1024x1024: %zu unknowns, %zu iterations, residual %.12g, max error %.12g, %.3f ms, 40 MiB solver vector payload\n",n,solved.iterations,independent,error,ms);
    return 0;
}
int main(){
    constexpr std::size_t width=64,n=width*width;
    CSR a;a.n=n;a.rows.push_back(0);
    // Manufactured nontrivial solution on a 2D Dirichlet grid.
    Numbers expected(n),rhs(n);
    for(std::size_t i=0;i<n;++i)expected[i]=static_cast<double>(i%17)/16.+std::sin(static_cast<double>(i)*.013);
    for(std::size_t i=0;i<n;++i){
        const auto row=i/width,col=i%width;
        const auto add=[&](std::size_t j,double v){a.columns.push_back(j);a.values.push_back(v);};
        if(row)add(i-width,-1.);
        if(col)add(i-1,-1.);
        add(i,4.);
        if(col+1<width)add(i+1,-1.);
        if(row+1<width)add(i+width,-1.);
        a.rows.push_back(a.values.size());
        // Independent stencil, not the CSR matrix-vector routine.
        double b=4*expected[i];
        if(row)b-=expected[i-width];
        if(col)b-=expected[i-1];
        if(col+1<width)b-=expected[i+1];
        if(row+1<width)b-=expected[i+width];
        rhs[i]=b;
    }
    const auto start=std::chrono::steady_clock::now();
    const auto result=conjugate_gradient(a,rhs,1e-11,1024);
    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    double error=0,rr=0,bb=0;
    for(std::size_t i=0;i<n;++i){
        error=std::max(error,std::abs(result.x[i]-expected[i]));
        double r=4*result.x[i]-rhs[i];
        if(i>=width)r-=result.x[i-width];
        if(i%width)r-=result.x[i-1];
        if(i%width+1<width)r-=result.x[i+1];
        if(i+width<n)r-=result.x[i+width];
        rr+=r*r;bb+=rhs[i]*rhs[i];
    }
    const auto independent=std::sqrt(rr/bb);
    if(!result.converged||error>1e-7||independent>2e-11)return 1;
    const auto early=conjugate_gradient(a,rhs,1e-11,1);
    if(early.converged||early.iterations!=1)return 2;
    const auto zero=conjugate_gradient(a,Numbers(n));
    if(!zero.converged||zero.iterations||zero.relative_residual!=0)return 3;
    bool rejected=false;auto bad=a;bad.columns[0]=n;
    try{(void)conjugate_gradient(bad,rhs);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)return 4;
    rejected=false;bad=a;bad.values[1]=-.5;
    try{(void)conjugate_gradient(bad,rhs);}catch(const std::domain_error&){rejected=true;}
    if(!rejected)return 5;
    const CSR tiny{1,{0,1},{0},{2.}};
    const auto rounded=conjugate_gradient(tiny,{std::numeric_limits<double>::denorm_min()});
    if(rounded.converged||rounded.x[0]!=0.||rounded.relative_residual!=1.)return 6;
    const CSR asymmetric{2,{0,1,3},{0,0,1},{2.,-1.,2.}};
    rejected=false;
    try{asymmetric.validate();}catch(const std::domain_error&){rejected=true;}
    if(!rejected)return 7;
    std::printf("Challenge Poisson 64x64: %zu unknowns, %zu nonzeros, %zu iterations, residual %.12g, max error %.12g, %.3f ms\n",n,a.values.size(),result.iterations,independent,error,ms);
    std::puts("PASS: sparse Poisson solve, independent residual, invalid CSR and nonconvergence");
    return large_challenge();
}

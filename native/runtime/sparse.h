#pragma once
#include "scientific.h"
namespace skell::math {
struct CSR {
    std::size_t n=0;
    std::vector<std::size_t> rows,columns;
    Numbers values;
    void validate() const{
        if(!n||n>65536||rows.size()!=n+1||columns.size()!=values.size()||
           values.size()>max_elements||rows.front()!=0||rows.back()!=values.size())
            throw std::invalid_argument("CSR shape budget");
        domain(values);
        for(std::size_t i=0;i<n;++i){
            if(rows[i]>rows[i+1]||rows[i+1]>values.size())throw std::invalid_argument("CSR row bounds");
            bool diagonal=false;
            for(std::size_t k=rows[i];k<rows[i+1];++k){
                if(columns[k]>=n||(k>rows[i]&&columns[k]<=columns[k-1]))
                    throw std::invalid_argument("CSR columns must be sorted and unique");
                if(columns[k]==i){diagonal=true;if(values[k]<=0)throw std::domain_error("CG needs positive diagonal");}
            }
            if(!diagonal)throw std::invalid_argument("CG needs diagonal");
        }
        // Exact structural/numerical symmetry, not a full SPD proof.
        for(std::size_t i=0;i<n;++i)for(std::size_t k=rows[i];k<rows[i+1];++k){
            const auto col=columns[k];
            const auto first=columns.begin()+static_cast<std::ptrdiff_t>(rows[col]);
            const auto last=columns.begin()+static_cast<std::ptrdiff_t>(rows[col+1]);
            const auto it=std::lower_bound(first,last,i);
            if(it==last||*it!=i||values[static_cast<std::size_t>(it-columns.begin())]!=values[k])
                throw std::domain_error("CG needs symmetric matrix");
        }
    }
};
struct CGResult {Numbers x;std::size_t iterations;double relative_residual;bool converged;};
// Preconditioned CG (Jacobi). SPD is a caller condition. Normalize RHS to
// avoid underflow in residual tests. Explicit true residual checks prevent
// accepting a small recursively updated residual after numerical drift.
inline CGResult conjugate_gradient(const CSR& a,const Numbers& rhs,double tolerance=1e-10,std::size_t limit=1024){
    a.validate();
    if(rhs.size()!=a.n||!std::isfinite(tolerance)||tolerance<1e-14||tolerance>0.1||
       !limit||limit>4096||a.values.size()>134217728/limit)
        throw std::invalid_argument("CG workload budget");
    domain(rhs);
    double scale=0;
    for(double v:rhs)scale=std::max(scale,std::abs(v));
    Numbers x(a.n,0.);
    if(scale==0)return {std::move(x),0,0.,true};
    Numbers b(a.n),r(a.n),z(a.n),p(a.n),q(a.n),diag(a.n);
    for(std::size_t i=0;i<a.n;++i){
        b[i]=rhs[i]/scale;r[i]=b[i];
        for(std::size_t k=a.rows[i];k<a.rows[i+1];++k)
            if(a.columns[k]==i)diag[i]=a.values[k];
        z[i]=finite(r[i]/diag[i]);p[i]=z[i];
    }
    const auto multiply=[&](const Numbers& in,Numbers& out){
        for(std::size_t i=0;i<a.n;++i){
            double sum=0;
            for(std::size_t k=a.rows[i];k<a.rows[i+1];++k)
                sum=finite(sum+finite(a.values[k]*in[a.columns[k]]));
            out[i]=sum;
        }
    };
    const auto bnorm=std::sqrt(dot(b,b));
    double rz=dot(r,z);
    if(rz<=0)throw std::domain_error("CG preconditioner breakdown");
    std::size_t iterations=0;
    double relative=1.;
    for(;iterations<limit;){
        multiply(p,q);
        const auto curvature=dot(p,q);
        if(curvature<=0)throw std::domain_error("CG nonpositive curvature");
        const auto alpha=finite(rz/curvature);
        for(std::size_t i=0;i<a.n;++i){
            x[i]=finite(x[i]+alpha*p[i]);
            r[i]=finite(r[i]-alpha*q[i]);
        }
        ++iterations;
        relative=std::sqrt(dot(r,r))/bnorm;
        if(relative<=tolerance||iterations==limit){
            multiply(x,q);
            for(std::size_t i=0;i<a.n;++i)r[i]=finite(b[i]-q[i]);
            relative=std::sqrt(dot(r,r))/bnorm;
            if(relative<=tolerance||iterations==limit)break;
            // Restart on residual drift, not with stale conjugate direction.
            for(std::size_t i=0;i<a.n;++i)p[i]=z[i]=finite(r[i]/diag[i]);
            rz=dot(r,z);
            if(rz<=0)throw std::domain_error("CG restart breakdown");
            continue;
        }
        for(std::size_t i=0;i<a.n;++i)z[i]=finite(r[i]/diag[i]);
        const auto next=dot(r,z);
        if(next<=0)throw std::domain_error("CG residual breakdown");
        const auto beta=finite(next/rz);
        for(std::size_t i=0;i<a.n;++i)p[i]=finite(z[i]+beta*p[i]);
        rz=next;
    }
    for(auto& v:x)v=finite(v*scale);
    return {std::move(x),iterations,relative,relative<=tolerance};
}
}

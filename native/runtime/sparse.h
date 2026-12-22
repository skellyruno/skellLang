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
        // Transposed entries arrive in sorted row order. Consume one
        // matching slot per entry in O(n + nnz), with one cursor per row.
        auto cursor=rows;
        for(std::size_t i=0;i<n;++i)for(std::size_t k=rows[i];k<rows[i+1];++k){
            const auto col=columns[k];
            const auto slot=cursor[col]++;
            if(slot>=rows[col+1]||columns[slot]!=i||values[slot]!=values[k])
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
    // Include rounding from rescaling in the reported residual.
    for(std::size_t i=0;i<a.n;++i)p[i]=x[i]/scale;
    multiply(p,q);
    for(std::size_t i=0;i<a.n;++i)r[i]=finite(b[i]-q[i]);
    relative=std::sqrt(dot(r,r))/bnorm;
    return {std::move(x),iterations,relative,relative<=tolerance};
}

// Matrix-free screened Poisson on a rectangular Dirichlet grid. The
// positive shift gives a known SPD operator; no CSR matrix is allocated.
// Explicit preflight and fixed iteration cap keep memory/work bounded.
inline CGResult screened_poisson(std::size_t rows,std::size_t cols,double shift,
                                 const Numbers& rhs,double tolerance=1e-10,
                                 std::size_t limit=128){
    const auto n=matrix_size(rows,cols);
    if(rhs.size()!=n||!std::isfinite(shift)||shift<1.||shift>16.||
       !std::isfinite(tolerance)||tolerance<1e-14||tolerance>0.1||
       !limit||limit>128||n>134217728/limit)
        throw std::invalid_argument("screened Poisson budget");
    domain(rhs);
    double scale=0.;
    for(double v:rhs)scale=std::max(scale,std::abs(v));
    Numbers x(n,0.);
    if(scale==0.)return {std::move(x),0,0.,true};
    Numbers b(n),r(n),p(n),q(n);
    for(std::size_t i=0;i<n;++i)p[i]=r[i]=b[i]=rhs[i]/scale;
    const auto apply=[&](const Numbers& in,Numbers& out){
        const double diagonal=4.+shift;
        // Split boundary decisions by row; contiguous interior has no
        // indexed sparse gathers. Keep deterministic arithmetic order.
        for(std::size_t row=0;row<rows;++row){
            const auto base=row*cols;
            for(std::size_t col=0;col<cols;++col){
                const auto i=base+col;
                double v=diagonal*in[i];
                if(row)v-=in[i-cols];
                if(col)v-=in[i-1];
                if(col+1<cols)v-=in[i+1];
                if(row+1<rows)v-=in[i+cols];
                out[i]=v;
            }
        }
    };
    const double bnorm=std::sqrt(dot(b,b));
    double rr=dot(r,r),relative=1.;
    std::size_t steps=0;
    for(;steps<limit;){
        apply(p,q);
        const auto curvature=dot(p,q);
        if(curvature<=0.||rr<=0.)throw std::domain_error("screened Poisson breakdown");
        const auto alpha=finite(rr/curvature);
        for(std::size_t i=0;i<n;++i){
            x[i]=finite(x[i]+alpha*p[i]);
            r[i]=finite(r[i]-alpha*q[i]);
        }
        ++steps;
        const auto next=dot(r,r);
        relative=std::sqrt(next)/bnorm;
        if(relative<=tolerance||steps==limit){
            apply(x,q);
            for(std::size_t i=0;i<n;++i)r[i]=finite(b[i]-q[i]);
            rr=dot(r,r);relative=std::sqrt(rr)/bnorm;
            if(relative<=tolerance||steps==limit)break;
            p=r;continue;
        }
        const auto beta=finite(next/rr);
        for(std::size_t i=0;i<n;++i)p[i]=finite(r[i]+beta*p[i]);
        rr=next;
    }
    for(auto& v:x)v=finite(v*scale);
    // Qualify returned (rescaled) values, including rounding at tiny RHS.
    for(std::size_t i=0;i<n;++i)p[i]=x[i]/scale;
    apply(p,q);
    for(std::size_t i=0;i<n;++i)r[i]=finite(b[i]-q[i]);
    relative=std::sqrt(dot(r,r))/bnorm;
    return {std::move(x),steps,relative,relative<=tolerance};
}
}

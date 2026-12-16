#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <vector>
#include <utility>
#if defined(_M_X64) || defined(__x86_64__)
#include <emmintrin.h>
#endif
#if defined(SKELL_MS_SIMD) && defined(_M_X64)
#include <intrin.h>
#endif
#if (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__) && !defined(_MSC_VER)
#include <immintrin.h>
#define SKELL_RESEARCH_AVX2 1
#else
#define SKELL_RESEARCH_AVX2 0
#endif
namespace skell::schedule {
using Values=std::vector<double>;
struct Shape {std::size_t rows,inner,cols;};
using Kernel=void(*)(const double*,const double*,double*,Shape);
inline void dot(const double* a,const double* b,double* c,Shape s){
    for(std::size_t i=0;i<s.rows;++i)for(std::size_t j=0;j<s.cols;++j){
        double sum=0.;for(std::size_t k=0;k<s.inner;++k)sum+=a[i*s.inner+k]*b[k*s.cols+j];
        c[i*s.cols+j]=sum;
    }
}
inline void row(const double* a,const double* b,double* c,Shape s){
    std::fill(c,c+s.rows*s.cols,0.);
    for(std::size_t i=0;i<s.rows;++i)for(std::size_t k=0;k<s.inner;++k)
        for(std::size_t j=0;j<s.cols;++j)c[i*s.cols+j]+=a[i*s.inner+k]*b[k*s.cols+j];
}
#if SKELL_RESEARCH_AVX2 || defined(SKELL_AVX_UNIT)
#if SKELL_RESEARCH_AVX2
#define SKELL_AVX_FN __attribute__((target("avx2")))
#else
#define SKELL_AVX_FN
#endif
SKELL_AVX_FN
inline void vector_row(const double* a,const double* b,double* c,Shape s){
    for(std::size_t i=0;i<s.rows;++i){
        std::size_t j=0;
        for(;j+4<=s.cols;j+=4){
            __m256d sum=_mm256_setzero_pd();
            for(std::size_t k=0;k<s.inner;++k){
                const auto x=_mm256_set1_pd(a[i*s.inner+k]);
                const auto y=_mm256_loadu_pd(b+k*s.cols+j);
                sum=_mm256_add_pd(sum,_mm256_mul_pd(x,y));
            }
            _mm256_storeu_pd(c+i*s.cols+j,sum);
        }
        for(;j<s.cols;++j){
            double sum=0.;for(std::size_t k=0;k<s.inner;++k)sum+=a[i*s.inner+k]*b[k*s.cols+j];
            c[i*s.cols+j]=sum;
        }
    }
}
// Four independent sums share each broadcast. No horizontal
// reductions or contraction: each output sees increasing k.
SKELL_AVX_FN
inline void tiled(const double* a,const double* b,double* c,Shape s){
    for(std::size_t i=0;i<s.rows;++i){
        std::size_t j=0;
        for(;j+16<=s.cols;j+=16){
            auto u=_mm256_setzero_pd(),v=u,w=u,z=u;
            for(std::size_t k=0;k<s.inner;++k){
                const auto x=_mm256_set1_pd(a[i*s.inner+k]);
                const auto* y=b+k*s.cols+j;
                u=_mm256_add_pd(u,_mm256_mul_pd(x,_mm256_loadu_pd(y)));
                v=_mm256_add_pd(v,_mm256_mul_pd(x,_mm256_loadu_pd(y+4)));
                w=_mm256_add_pd(w,_mm256_mul_pd(x,_mm256_loadu_pd(y+8)));
                z=_mm256_add_pd(z,_mm256_mul_pd(x,_mm256_loadu_pd(y+12)));
            }
            auto* out=c+i*s.cols+j;
            _mm256_storeu_pd(out,u);_mm256_storeu_pd(out+4,v);
            _mm256_storeu_pd(out+8,w);_mm256_storeu_pd(out+12,z);
        }
        for(;j<s.cols;++j){
            double sum=0.;
            for(std::size_t k=0;k<s.inner;++k)sum+=a[i*s.inner+k]*b[k*s.cols+j];
            c[i*s.cols+j]=sum;
        }
    }
}
#undef SKELL_AVX_FN
#endif
#if defined(SKELL_MS_SIMD) && defined(_M_X64)
void windows_tile(const double*,const double*,double*,Shape);
inline bool windows_avx2(){
    int r[4]{};
    __cpuid(r,0);
    if(r[0]<7)return false;
    __cpuidex(r,1,0);
    if((r[2]&0x18000000)!=0x18000000||(_xgetbv(0)&6)!=6)return false;
    __cpuidex(r,7,0);
    return (r[1]&32)!=0;
}
#endif
struct Choice {const char* name;Kernel run;};
inline std::vector<Choice> choices(){
    std::vector<Choice> out{{"dot",dot},{"row",row}};
#if SKELL_RESEARCH_AVX2
    __builtin_cpu_init();if(__builtin_cpu_supports("avx2")){out.push_back({"avx2",vector_row});out.push_back({"avx2x4",tiled});}
#elif defined(SKELL_MS_SIMD) && defined(_M_X64)
    if(windows_avx2())out.push_back({"avx2x4",windows_tile});
#endif
    return out;
}
inline Kernel wide_product(){
#if SKELL_RESEARCH_AVX2
    if(__builtin_cpu_supports("avx2"))return tiled;
#elif defined(SKELL_MS_SIMD) && defined(_M_X64)
    if(windows_avx2())return windows_tile;
#endif
    return nullptr;
}
// Bound arbitrary rectangular buffers at the research API boundary.
inline void checked(Kernel kernel,const Values& a,const Values& b,Values& c,Shape s){
    if(!kernel||!s.rows||!s.inner||!s.cols||s.rows>128||s.inner>128||s.cols>128||
       a.size()!=s.rows*s.inner||b.size()!=s.inner*s.cols||c.size()!=s.rows*s.cols||&c==&a||&c==&b)
        throw std::invalid_argument("tensor shape/alias");
    for(const auto* input:{&a,&b})for(double x:*input)if(!std::isfinite(x)||std::abs(x)>1e100)
        throw std::domain_error("tensor domain");
    kernel(a.data(),b.data(),c.data(),s);
}
inline Values data(std::size_t n,unsigned salt){
    Values v(n);unsigned x=salt;
    for(auto& value:v){x=x*1664525u+1013904223u;value=static_cast<double>(static_cast<int>((x>>24)%127)-63)/67.;}
    return v;
}
struct Measurement {Shape shape;std::vector<double> time;};
inline Measurement measure(const std::vector<Choice>& kernels,Shape s,unsigned salt){
    if(!s.rows||!s.inner||!s.cols||s.rows>128||s.inner>128||s.cols>128||kernels.empty())
        throw std::invalid_argument("calibration dimensions");
    const auto a=data(s.rows*s.inner,salt),b=data(s.inner*s.cols,salt+13);
    Values reference(s.rows*s.cols),output(reference.size());checked(dot,a,b,reference,s);
    Measurement m{s,{}};
    const auto calls=std::max<std::size_t>(8,1000000/(s.rows*s.inner*s.cols));
    for(const auto& choice:kernels){
        checked(choice.run,a,b,output,s);
        if(output!=reference)throw std::logic_error("strict tensor parity");
    }
    std::vector<std::array<double,5>> times(kernels.size());
    for(std::size_t trial=0;trial<5;++trial)for(std::size_t offset=0;offset<kernels.size();++offset){
        const auto k=(offset+trial)%kernels.size();
        const auto start=std::chrono::steady_clock::now();
        for(std::size_t i=0;i<calls;++i)kernels[k].run(a.data(),b.data(),output.data(),s);
        times[k][trial]=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/static_cast<double>(calls);
        if(output!=reference)throw std::logic_error("timed tensor parity");
    }
    for(auto& t:times){std::sort(t.begin(),t.end());m.time.push_back(t[2]);}
    return m;
}
// Nearest calibration shape in log dimension space. Select on measured
// relative time at calibration points, not on the held-out measurements.
inline std::size_t predict(const std::vector<Measurement>& train,Shape s){
    const Measurement* nearest=nullptr;double best=1e100;
    for(const auto& item:train){
        if(item.time.empty()||!item.shape.rows||!item.shape.inner||!item.shape.cols)
            throw std::invalid_argument("empty schedule");
        for(double t:item.time)if(!(t>0.)||!std::isfinite(t))throw std::invalid_argument("invalid timing");
        const auto distance=[](std::size_t a,std::size_t b){const double d=std::log(static_cast<double>(a)/static_cast<double>(b));return d*d;};
        const double d=distance(item.shape.rows,s.rows)+distance(item.shape.inner,s.inner)+distance(item.shape.cols,s.cols);
        if(d<best){best=d;nearest=&item;}
    }
    if(!nearest)throw std::logic_error("missing calibration");
    const auto fastest=std::min_element(nearest->time.begin(),nearest->time.end());
    return *fastest<nearest->time[0]*.95?static_cast<std::size_t>(fastest-nearest->time.begin()):0;
}
// Reusable host-side typed lowering for arbitrary rectangular buffers.
// Not a source parser: references must target already validated nodes.
enum class Op {input,product,add,relu};
struct Node {Op op;std::size_t rows,cols,a=0,b=0;};
class Plan {
    std::vector<Node> nodes_;
public:
    const std::vector<Node>& nodes()const{return nodes_;}
    std::size_t append(Node n){
        if(!n.rows||!n.cols||n.rows>128||n.cols>128||nodes_.size()>=64)throw std::invalid_argument("graph shape budget");
        if(n.op!=Op::input){
            const auto& a=nodes_.at(n.a);
            if(n.op==Op::product){const auto& b=nodes_.at(n.b);if(a.rows!=n.rows||b.cols!=n.cols||a.cols!=b.rows)throw std::invalid_argument("graph product");}
            else if(n.op==Op::add){const auto& b=nodes_.at(n.b);if(a.rows!=n.rows||a.cols!=n.cols||b.rows!=n.rows||b.cols!=n.cols)throw std::invalid_argument("graph add");}
            else if(n.op!=Op::relu||a.rows!=n.rows||a.cols!=n.cols)throw std::invalid_argument("graph activation");
        }
        nodes_.push_back(n);return nodes_.size()-1;
    }
    Values execute(const std::vector<Values>& inputs,Kernel kernel) const{
        if(nodes_.empty())throw std::invalid_argument("empty graph");
        std::vector<Values> values;values.reserve(nodes_.size());std::size_t input=0;
        for(const auto& n:nodes_){
            Values out(n.rows*n.cols);
            switch(n.op){
                case Op::input:out=inputs.at(input++);if(out.size()!=n.rows*n.cols)throw std::invalid_argument("graph input");break;
                case Op::product:checked(kernel,values.at(n.a),values.at(n.b),out,{n.rows,nodes_[n.a].cols,n.cols});break;
                case Op::add:for(std::size_t j=0;j<out.size();++j)out[j]=values[n.a][j]+values[n.b][j];break;
                case Op::relu:for(std::size_t j=0;j<out.size();++j)out[j]=std::max(0.,values[n.a][j]);break;
            }
            for(double x:out)if(!std::isfinite(x)||std::abs(x)>1e100)throw std::domain_error("graph numeric domain");
            values.push_back(std::move(out));
        }
        if(input!=inputs.size())throw std::invalid_argument("graph input count");
        return std::move(values.back());
    }
};
// Prepared programs own a snapshot of the graph and a reusable arena.
// One execution at a time per instance. Inputs remain caller-owned.
class Prepared {
    std::vector<Node> nodes_;
    std::array<std::size_t,64> slot_{};
    std::array<Kernel,64> kernels_{};
    std::vector<Values> arena_;
    std::size_t count_=0;
    template<Op operation>
    static void process(const Values& v,const Values* b=nullptr,Values* output=nullptr){
        // Ordered comparisons reject NaNs and both infinities.
        std::size_t i=0;
#if defined(_M_X64) || defined(__x86_64__)
        auto valid=_mm_castsi128_pd(_mm_set1_epi32(-1));
        const auto mask=_mm_set1_pd(-0.0),limit=_mm_set1_pd(1e100);
        for(;i+2<=v.size();i+=2){
            auto pair=_mm_loadu_pd(v.data()+i);
            if constexpr(operation==Op::add)pair=_mm_add_pd(pair,_mm_loadu_pd(b->data()+i));
            if constexpr(operation==Op::relu)pair=_mm_max_pd(pair,_mm_setzero_pd());
            if constexpr(operation!=Op::input)_mm_storeu_pd(output->data()+i,pair);
            const auto magnitude=_mm_andnot_pd(mask,pair);
            valid=_mm_and_pd(valid,_mm_cmple_pd(magnitude,limit));
        }
        if(_mm_movemask_pd(valid)!=3)throw std::domain_error("graph numeric domain");
#endif
        for(;i<v.size();++i){
            double x=v[i];
            if constexpr(operation==Op::add)x+=(*b)[i];
            if constexpr(operation==Op::relu)x=std::max(0.,x);
            if constexpr(operation!=Op::input)(*output)[i]=x;
            if(!(std::abs(x)<=1e100))throw std::domain_error("graph numeric domain");
        }
    }
public:
    explicit Prepared(const Plan& graph,const std::vector<Measurement>& train={}):nodes_(graph.nodes()){
        if(nodes_.empty())throw std::invalid_argument("empty graph");
        const auto available=choices();
        for(const auto& t:train)if(t.time.size()!=available.size())throw std::invalid_argument("schedule width");
        std::array<std::size_t,64> last{},until{};
        for(std::size_t i=0;i<nodes_.size();++i){
            const auto& n=nodes_[i];last[i]=i;
            if(n.op!=Op::input)last[n.a]=i;
            if(n.op==Op::product||n.op==Op::add)last[n.b]=i;
        }
        for(std::size_t i=0;i<nodes_.size();++i){
            const auto& n=nodes_[i];
            if(n.op==Op::input){++count_;continue;}
            if(n.op==Op::product){
                const Shape shape{n.rows,nodes_[n.a].cols,n.cols};
                kernels_[i]=available.at(train.empty()?0:predict(train,shape)).run;
            }
            // An elementwise op may overwrite its last-use operand.
            // A product must never overlap a source, even on its last use.
            auto id=arena_.size();
            if(n.op!=Op::product&&nodes_[n.a].op!=Op::input&&last[n.a]==i)id=slot_[n.a];
            if(id==arena_.size())for(std::size_t j=0;j<arena_.size();++j)
                if(until[j]<i&&arena_[j].size()==n.rows*n.cols){id=j;break;}
            if(id==arena_.size())arena_.emplace_back(n.rows*n.cols);
            slot_[i]=id;until[id]=last[i];
        }
    }
    std::size_t workspace_bytes()const{
        std::size_t bytes=0;for(const auto& v:arena_)bytes+=v.size()*sizeof(double);
        return bytes;
    }
    void execute(const std::vector<Values>& inputs,Values& result){
        if(nodes_.empty()||inputs.size()!=count_||result.size()!=nodes_.back().rows*nodes_.back().cols)
            throw std::invalid_argument("graph input/output count");
        std::array<const Values*,64> refs{};
        std::size_t input=0;
        for(std::size_t i=0;i<nodes_.size();++i){
            const auto& n=nodes_[i];
            if(n.op==Op::input){
                const auto& v=inputs[input++];
                if(v.size()!=n.rows*n.cols||&result==&v)throw std::invalid_argument("graph input or alias");
                process<Op::input>(v);refs[i]=&v;continue;
            }
            auto& out=arena_[slot_[i]];
            const auto& a=*refs[n.a];
            if(n.op==Op::product){
                kernels_[i](a.data(),refs[n.b]->data(),out.data(),{n.rows,nodes_[n.a].cols,n.cols});
                process<Op::input>(out);
            }else if(n.op==Op::add)process<Op::add>(a,refs[n.b],&out);
            else process<Op::relu>(a,nullptr,&out);
            refs[i]=&out;
        }
        const auto& final=*refs[nodes_.size()-1];
        std::copy(final.begin(),final.end(),result.begin());
    }
};
}
#undef SKELL_RESEARCH_AVX2

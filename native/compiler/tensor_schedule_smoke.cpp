#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <vector>
#include <utility>
#if (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__) && !defined(_MSC_VER)
#include <immintrin.h>
#define SKELL_RESEARCH_AVX2 1
#else
#define SKELL_RESEARCH_AVX2 0
#endif
namespace {
using Values=std::vector<double>;
struct Shape {std::size_t rows,inner,cols;};
using Kernel=void(*)(const double*,const double*,double*,Shape);
void dot(const double* a,const double* b,double* c,Shape s){
    for(std::size_t i=0;i<s.rows;++i)for(std::size_t j=0;j<s.cols;++j){
        double sum=0.;for(std::size_t k=0;k<s.inner;++k)sum+=a[i*s.inner+k]*b[k*s.cols+j];
        c[i*s.cols+j]=sum;
    }
}
void row(const double* a,const double* b,double* c,Shape s){
    std::fill(c,c+s.rows*s.cols,0.);
    for(std::size_t i=0;i<s.rows;++i)for(std::size_t k=0;k<s.inner;++k)
        for(std::size_t j=0;j<s.cols;++j)c[i*s.cols+j]+=a[i*s.inner+k]*b[k*s.cols+j];
}
#if SKELL_RESEARCH_AVX2
__attribute__((target("avx2,no-fma")))
void vector_row(const double* a,const double* b,double* c,Shape s){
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
#endif
struct Choice {const char* name;Kernel run;};
std::vector<Choice> choices(){
    std::vector<Choice> out{{"dot",dot},{"row",row}};
#if SKELL_RESEARCH_AVX2
    __builtin_cpu_init();if(__builtin_cpu_supports("avx2"))out.push_back({"avx2",vector_row});
#endif
    return out;
}
// Bound arbitrary rectangular buffers at the research API boundary.
void checked(Kernel kernel,const Values& a,const Values& b,Values& c,Shape s){
    if(!s.rows||!s.inner||!s.cols||s.rows>128||s.inner>128||s.cols>128||
       a.size()!=s.rows*s.inner||b.size()!=s.inner*s.cols||c.size()!=s.rows*s.cols||&c==&a||&c==&b)
        throw std::invalid_argument("tensor shape/alias");
    for(const auto* input:{&a,&b})for(double x:*input)if(!std::isfinite(x)||std::abs(x)>1e100)
        throw std::domain_error("tensor domain");
    kernel(a.data(),b.data(),c.data(),s);
}
Values data(std::size_t n,unsigned salt){
    Values v(n);unsigned x=salt;
    for(auto& value:v){x=x*1664525u+1013904223u;value=static_cast<double>(static_cast<int>((x>>24)%127)-63)/67.;}
    return v;
}
struct Measurement {Shape shape;std::vector<double> time;};
Measurement measure(const std::vector<Choice>& kernels,Shape s,unsigned salt){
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
std::size_t predict(const std::vector<Measurement>& train,Shape s){
    const Measurement* nearest=nullptr;double best=1e100;
    for(const auto& item:train){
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
void graph_test(const std::vector<Choice>& kernels){
    Plan p;const auto a=p.append({Op::input,3,5}),b=p.append({Op::input,5,7}),c=p.append({Op::input,3,7});
    const auto product=p.append({Op::product,3,7,a,b}),sum=p.append({Op::add,3,7,product,c});
    p.append({Op::relu,3,7,sum});
    for(unsigned seed:{17u,43u,97u}){
        const std::vector<Values> inputs{data(15,seed),data(35,seed+1),data(21,seed+2)};
        Values reference(21);dot(inputs[0].data(),inputs[1].data(),reference.data(),{3,5,7});
        for(std::size_t i=0;i<reference.size();++i)reference[i]=std::max(0.,reference[i]+inputs[2][i]);
        for(const auto& kernel:kernels)if(p.execute(inputs,kernel.run)!=reference)throw std::logic_error("graph parity");
    }
    bool rejected=false;try{p.append({Op::add,3,7,a,b});}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)throw std::logic_error("invalid graph accepted");
    std::puts("PASS: arbitrary-buffer rectangular graph lowering, residual, activation and shape rejection");
}
void run(){
    const auto kernels=choices();graph_test(kernels);std::vector<Measurement> train;
    for(Shape s:std::array<Shape,6>{{{4,8,8},{8,16,16},{16,16,32},{24,32,16},{32,32,32},{8,64,64}}})train.push_back(measure(kernels,s,17));
    double predicted=0.,baseline=0.,oracle=0.;unsigned hits=0;
    for(Shape s:std::array<Shape,6>{{{3,7,5},{6,12,13},{12,24,25},{21,31,17},{28,29,35},{9,57,61}}}){
        const auto selected=predict(train,s);const auto measured=measure(kernels,s,97);
        const auto best=std::min_element(measured.time.begin(),measured.time.end());
        hits+=selected==static_cast<std::size_t>(best-measured.time.begin())?1u:0u;
        predicted+=measured.time[selected]/measured.time[0];baseline+=1.;oracle+=*best/measured.time[0];
        std::printf("Heldout %zux%zux%zu: predicted %s %.3f ns, dot %.3f ns, oracle %s %.3f ns\n",s.rows,s.inner,s.cols,kernels[selected].name,measured.time[selected],measured.time[0],kernels[static_cast<std::size_t>(best-measured.time.begin())].name,*best);
    }
    bool rejected=false;Values a(4),b(4),c(4);
    try{checked(dot,a,b,a,{2,2,2});}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)throw std::logic_error("invalid shape accepted");
    rejected=false;a[0]=std::nan("");
    try{checked(dot,a,b,c,{2,2,2});}catch(const std::domain_error&){rejected=true;}
    if(!rejected)throw std::logic_error("nonfinite data accepted");
    std::printf("Schedule calibration: %zu kernels, 6 heldout shapes, %u oracle matches; mean normalized time predicted %.6f, oracle %.6f\n",kernels.size(),hits,predicted/baseline,oracle/baseline);
}
}
int main(){try{run();return 0;}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}

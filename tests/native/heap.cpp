#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <cstddef>
#include <initializer_list>
extern "C" double sk_sample(double,double,double);
extern "C" double sk_zeroed(double,double);
extern "C" double sk_empty(double);
extern "C" double sk_independent(double,double);
extern "C" double sk_update(double,double,double);
extern "C" double sk_resized(double,double);
extern "C" double sk_transferred(double);
extern "C" double sk_shrinkzero();
extern "C" double sk_overbudget();
extern "C" double sk_borrowed(double);
extern "C" double sk_implicitborrow(double);
extern "C" double sk_heaptext(double,double);
extern "C" double sk_exclusive(double);
extern "C" double sk_exclusive_text(double);
extern "C" double sk_tensorwork(double,double,double);
extern "C" double sk_scanchunk(double,double,double);
extern "C" double sk_tensorshared();
#ifdef SKELL_WRAP_ALLOC
extern "C" void* __real_calloc(std::size_t,std::size_t);
extern "C" void __real_free(void*);
static std::size_t live=0,peak=0,allocations=0,frees=0;
static bool fail_allocation=false;
extern "C" void* __wrap_calloc(std::size_t n,std::size_t s){
    if(fail_allocation)return nullptr;
    auto* p=__real_calloc(n,s);
    if(p){++live;++allocations;if(live>peak)peak=live;}
    return p;
}
extern "C" void __wrap_free(void* p){if(p){--live;++frees;}__real_free(p);}
#endif
int main(int argc,char** argv){
    if(argc==2){
        if(std::strcmp(argv[1],"negative")==0)(void)sk_empty(-1);
        else if(std::strcmp(argv[1],"fraction")==0)(void)sk_empty(0.5);
        else if(std::strcmp(argv[1],"limit")==0)(void)sk_empty(1048577);
        else if(std::strcmp(argv[1],"empty")==0)(void)sk_zeroed(0,0);
        else if(std::strcmp(argv[1],"bounds")==0)(void)sk_sample(4,4,1);
        else if(std::strcmp(argv[1],"index")==0)(void)sk_zeroed(4,1.5);
        else if(std::strcmp(argv[1],"resize")==0)(void)sk_resized(0,1);
        else if(std::strcmp(argv[1],"budget")==0)(void)sk_overbudget();
        else if(std::strcmp(argv[1],"mut_text_surrogate")==0)(void)sk_exclusive_text(55296);
        else if(std::strcmp(argv[1],"surrogate")==0)(void)sk_heaptext(1,55296);
        else if(std::strcmp(argv[1],"text_range")==0)(void)sk_heaptext(1,1114112);
        else if(std::strcmp(argv[1],"text_fraction")==0)(void)sk_heaptext(1,65.5);
        else if(std::strcmp(argv[1],"tensor_axis")==0)(void)sk_tensorwork(0,1024,1);
        else if(std::strcmp(argv[1],"tensor_fraction")==0)(void)sk_tensorwork(.5,0,1);
        else if(std::strcmp(argv[1],"scan_bounds")==0)(void)sk_scanchunk(7,2,1);
        else if(std::strcmp(argv[1],"scan_fraction")==0)(void)sk_scanchunk(0,.5,1);
        else if(std::strcmp(argv[1],"scan_limit")==0)(void)sk_scanchunk(0,1025,1);
        else if(std::strcmp(argv[1],"nan")==0)(void)sk_sample(4,0,std::numeric_limits<double>::quiet_NaN());
#ifdef SKELL_WRAP_ALLOC
        else if(std::strcmp(argv[1],"oom")==0){fail_allocation=true;(void)sk_empty(1);}
#endif
        else return 3;
        return 0;
    }
    if(sk_empty(0)!=0||sk_empty(1048576)!=1048576)return 1;
    for(int i=0;i<10000;++i){
        const int n=1+i%257,index=i%n;
        const double x=(i-5000)/16.;
        if(sk_sample(n,index,x)!=x||sk_zeroed(n,index)!=0||
           sk_independent(n,index)!=9||sk_update(n,index,x)!=x+2)return 2;
    }
    for(int i=0;i<24;++i){
        if(sk_sample(1048576,1048575,42)!=42||sk_zeroed(1048576,1048575)!=0)return 4;
    }
    for(int i=0;i<1024;++i){
        const double x=i/16.;
        if(sk_resized(1+i%31,x)!=x+1+i%31||sk_transferred(x)!=x||sk_shrinkzero()!=0)return 7;
    }
    for(int i=0;i<2048;++i){
        const double x=i/16.;
        if(sk_borrowed(x)!=2*x||sk_implicitborrow(x)!=x||sk_heaptext(1+i%127,0x1fa7b)!=0x1fa7b)return 8;
    }
    for(double code:{0.,65.,55295.,57344.,1114111.})if(sk_heaptext(128,code)!=code)return 9;
    for(int i=0;i<1024;++i)if(sk_exclusive(i/16.)!=i/8.||sk_exclusive_text(0x1fa7b)!=0x1fa7b)return 10;
    constexpr double tail=4194294.;
    if(sk_tensorwork(0,0,7)!=tail+7||sk_tensorwork(1023,1023,7)!=2*(tail+7)||sk_tensorshared()!=42)return 11;
    for(int start=0;start<=8;++start)for(int count=0;count<=8-start;++count){
        double values[8]{};values[3]=7;double acc=1.;
        for(int i=start;i<start+count;++i){acc+=values[i]+2*i;values[i]=acc;}
        if(sk_scanchunk(start,count,7)!=values[3])return 12;
    }
    const double negative_zero=sk_sample(1,0,-0.);
    if(!std::signbit(negative_zero))return 5;
#ifdef SKELL_WRAP_ALLOC
    if(live!=0||allocations!=frees||peak!=2||allocations<50000)return 6;
    std::printf("PASS: heap allocation balance %zu allocations / %zu frees, peak %zu live owners\n",allocations,frees,peak);
#endif
    std::puts("PASS: native heap allocation, mutation, isolation, zeroing, signed zero and repeated cleanup");
}

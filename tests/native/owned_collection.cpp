#include <cstdio>
#include <cstring>
extern "C" double sk_prefixvalue(double,double,double);
extern "C" double sk_prefixsize(double);
extern "C" double sk_codepoint(double);
extern "C" double sk_textsize();
extern "C" double sk_emptytext();
extern "C" double sk_uniform(double,double,double);
extern "C" double sk_uniformlength(double);
int main(int argc,char** argv){
    if(argc==2){
        if(std::strcmp(argv[1],"length")==0)(void)sk_prefixsize(4.5);
        else if(std::strcmp(argv[1],"hidden")==0)(void)sk_prefixvalue(2,3,5);
        else if(std::strcmp(argv[1],"text")==0)(void)sk_codepoint(4);
        else if(std::strcmp(argv[1],"uniform")==0)(void)sk_uniform(1048576,1048576,1);
        else return 2;
        return 0;
    }
    for(int n=0;n<=4;++n){
        if(sk_prefixsize(n)!=n)return 1;
        for(int j=-100;j<=100;++j){
            const double x=j,expected[]={x,x+2,x*x,-x};
            for(int i=0;i<n;++i){const double y=sk_prefixvalue(n,i,x);if(std::memcmp(&y,&expected[i],sizeof(double)))return 2;}
        }
    }
    if(sk_textsize()!=4||sk_emptytext()!=0||sk_codepoint(2)!=0x1fa7b)return 3;
    if(sk_uniformlength(1048576)!=1048576||sk_uniform(1048576,1048575,17)!=17||sk_uniformlength(0)!=0)return 4;
    std::puts("PASS: native runtime-length collection, compressed uniform value and Unicode scalar parity");
}

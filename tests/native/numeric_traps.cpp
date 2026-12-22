// Windows-only test harness. Catch only the compiler's llvm.trap instruction.
#define NOMINMAX
#include <windows.h>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
extern "C" double sk_test_root(double);
extern "C" double sk_test_clamp(double,double,double);
extern "C" double sk_test_lerp(double,double,double);

static bool traps(int op,const double* x){
    __try{
        if(op==0)sk_test_root(x[0]);
        if(op==1)sk_test_clamp(x[0],x[1],x[2]);
        if(op==2)sk_test_lerp(x[0],x[1],x[2]);
    }__except(GetExceptionCode()==EXCEPTION_ILLEGAL_INSTRUCTION?
             EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){
        return true;
    }
    return false;
}

int main(){
    std::string line;
    unsigned seen=0;
    while(std::getline(std::cin,line)){
        std::istringstream row(line);
        std::string name,token;
        row>>name;
        const int op=name=="root"?0:name=="clamp"?1:name=="lerp"?2:-1;
        if(op<0)return 2;
        double x[3]={};
        for(int i=0;i<(op==0?1:3);++i){
            if(!(row>>token))return 3;
            x[i]=std::strtod(token.c_str(),nullptr);
        }
        if(!traps(op,x)){std::cerr<<line<<'\n';return 4;}
        seen|=1u<<op;
    }
    return seen==7u?0:5;
}

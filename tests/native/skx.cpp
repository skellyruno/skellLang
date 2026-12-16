#include "../../native/runtime/skx.h"
#include "../../native/runtime/app_codegen.h"
#include <iostream>
#include <random>
using namespace skell::skx;
int main(){using namespace skell::native;std::mt19937 rng(4901);unsigned cases=0,rejected=0;
 for(unsigned k=0;k<512;++k){auto x=rng(),y=rng();auto p=parse_flow("xor_y\njz 3\nadd 7\nmul 6\n");auto c=emit_app_i386(p,x,y);auto size=static_cast<U>(c.size());std::vector<unsigned char> f(header+size);auto* b=f.data();write(b,magic);write(b+4,version);write(b+8,arch);write(b+12,abi);write(b+16,size);write(b+20,0);write(b+24,interpret_app(p,x,y));write(b+28,checksum(c.data(),size));for(U i=0;i<size;++i)b[header+i]=c[i];Image img;
 if(!inspect(b,header+size,img)||img.expected!=interpret_app(p,x,y)||img.size!=size)return 1;
 ++cases;
 for(U i=0;i<header+size;++i){if(inspect(b,i,img))return 2;++rejected;}
 for(U i=0;i<header+size;++i){if(i>=24&&i<28)continue;f[i]^=1;if(inspect(b,header+size,img))return 3;f[i]^=1;++rejected;}
 // Deliberately valid checksum, invalid opcode and jump target.
 f[header+10]=0xf4;write(b+28,checksum(b+header,size));if(inspect(b,header+size,img))return 4;++rejected;
 f[header+10]=c[10];write(b+header+16,1);write(b+28,checksum(b+header,size));if(inspect(b,header+size,img))return 5;++rejected;
 write(b+header+16,~U(0));write(b+28,checksum(b+header,size));if(inspect(b,header+size,img))return 6;++rejected;
 }
 std::cout<<"PASS "<<cases<<" SKX images; "<<rejected<<" invalid inputs rejected\n";
}

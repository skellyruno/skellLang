#include "../../native/runtime/affine_table.h"
#include <iostream>
#include <random>
using namespace skell::genesis;
int main(){std::mt19937_64 rng(4311);std::size_t n=0;for(unsigned k=0;k<8;++k){Affine64 f;f.bias=rng();for(auto& c:f.columns)c=rng();AffineJump base(f);auto bytes=AffineTable::required_bytes(base);if(!bytes||bytes>1048576)return 1;AdaptiveAffine yes(f,bytes,1000,100),low(f,bytes-1,1000,100),rare(f,bytes,99,100);if(!yes.prepared()||low.prepared()||rare.prepared())return 2;for(unsigned i=0;i<512;++i){auto count=rng(),x=rng(),want=base.jump(count,x);if(yes.jump(count,x)!=want||low.jump(count,x)!=want||rare.jump(count,x)!=want)return 3;n+=3;}}std::cout<<"PASS "<<n<<" adaptive path comparisons, memory and reuse gates\n";}

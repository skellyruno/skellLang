#pragma once
// Shared freestanding SKX v1 restricted i386 exit ABI. No host library dependencies.
namespace skell::skx {
using U=unsigned int;
static_assert(sizeof(U)==4,"SKX requires 32-bit unsigned");
constexpr U header=32,magic=0x00584b53u,version=1,arch=3,abi=1;
inline U read(const unsigned char* p){return U(p[0])|(U(p[1])<<8)|(U(p[2])<<16)|(U(p[3])<<24);}
inline void write(unsigned char* p,U v){for(U i=0;i<4;++i)p[i]=static_cast<unsigned char>(v>>(i*8));}
inline U checksum(const unsigned char* p,U n){U h=2166136261u;for(U i=0;i<n;++i){h^=p[i];h*=16777619u;}return h;}
struct Image {const unsigned char* code=nullptr;U size=0,expected=0;};
// Validate exact emitted instruction subset, with forward-only jumps to instruction boundaries.
inline bool inspect(const unsigned char* p,U n,Image& image){
    image={};if(!p||n<header+14||n>header+4096)return false;
    if(read(p)!=magic||read(p+4)!=version||read(p+8)!=arch||read(p+12)!=abi||read(p+16)!=n-header||read(p+20)!=0)return false;
    const U size=n-header;const auto* c=p+header;
    if(checksum(c,size)!=read(p+28)||c[0]!=0xb8||c[5]!=0xba||c[size-4]!=0xcd||c[size-3]!=0x80||c[size-2]!=0x0f||c[size-1]!=0x0b)return false;
    const U end=size-4;unsigned char boundaries[4096]{};U targets[256]{};U count=0,steps=0;
    for(U i=10;i<end;){if(++steps>256)return false;boundaries[i]=1;const U remaining=end-i;const auto op=c[i];
        if(op==0x05||op==0x35){if(remaining<5)return false;i+=5;}
        else if(op==0x69){if(remaining<6||c[i+1]!=0xc0)return false;i+=6;}
        else if(op==0x01||op==0x31){if(remaining<2||c[i+1]!=0xd0)return false;i+=2;}
        else if(op==0x85){if(remaining<8||c[i+1]!=0xc0||c[i+2]!=0x0f||c[i+3]!=0x84)return false;const U delta=read(c+i+4);if(delta>end-i-8)return false;targets[count++]=i+8+delta;i+=8;}
        else return false;
    }
    boundaries[end]=1;for(U i=0;i<count;++i)if(!boundaries[targets[i]])return false;
    image={c,size,read(p+24)};return true;
}
}

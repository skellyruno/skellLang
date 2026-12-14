#pragma once
// Standalone lexical core; no CPython dependencies or dynamic allocation.
// The caller supplies a bounded token span buffer.
#include <cstddef>

namespace skell {
struct Token { std::size_t start, size; };
enum class LexStatus { ok, invalid, limit };

inline bool digit(char c) noexcept { return c >= '0' && c <= '9'; }
inline bool alpha(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
#ifdef SKELL_BOOTSTRAP_SCANNER
extern "C" double sk_scan(double,double,double);
inline LexStatus scan_tokens(const char* p,std::size_t size,Token* out,
                             std::size_t capacity,std::size_t& count) noexcept {
    const auto byte=[&](std::size_t i){
        return i<size?static_cast<int>(static_cast<unsigned char>(p[i])):-1;
    };
    count=0;
    std::size_t i=0;
    while(i<size){
        const auto start=i;
        double state=0;
        for(;;){
            const auto next=sk_scan(state,byte(i),byte(i+1));
            if(next==0)break;
            if(i==size||!(next>=1&&next<=9))return LexStatus::invalid;
            state=next;++i;
        }
        if(start==i)return LexStatus::invalid;
        if(state==6)continue;
        if(count==capacity)return LexStatus::limit;
        out[count++]={start,i-start};
    }
    return LexStatus::ok;
}
#endif
inline LexStatus lex_rune(const char* p, std::size_t size, Token* out,
                          std::size_t capacity, std::size_t& count,bool indexed=false) noexcept {
#ifdef SKELL_BOOTSTRAP_SCANNER
    if(indexed)return scan_tokens(p,size,out,capacity,count);
#endif
    count = 0;
    std::size_t i = 0;
    while (i < size) {
        const auto start = i;
        const char c = p[i++];
        if (c == ' ' || c == '\t') continue;
        if (digit(c)) {
            while (i < size && digit(p[i])) ++i;
            if (i + 1 < size && p[i] == '.' && digit(p[i+1])) {
                ++i; while (i < size && digit(p[i])) ++i;
            }
        } else if (c == '.' && i < size && digit(p[i])) {
            while (i < size && digit(p[i])) ++i;
        } else if (alpha(c)) {
            while (i < size && (alpha(p[i]) || digit(p[i]) || p[i] == '_')) ++i;
            if(indexed&&i+1<size&&p[i]=='.'&&alpha(p[i+1])){
                i+=2;
                while(i<size&&(alpha(p[i])||digit(p[i])||p[i]=='_'))++i;
            }else if(indexed&&i<size&&p[i]=='['){
                ++i;
                if(i==size||!digit(p[i]))return LexStatus::invalid;
                while(i<size&&digit(p[i]))++i;
                if(i==size||p[i++]!=']')return LexStatus::invalid;
            }
        } else if (c == '=' || c == '!') {
            if (i == size || p[i] != '=') return LexStatus::invalid;
            ++i;
        } else if (c == '<' || c == '>') {
            if (i < size && p[i] == '=') ++i;
        } else if (!(c == '(' || c == ')' || c == '+' || c == '-' ||
                     c == '*' || c == '/' || c == ',')) {
            return LexStatus::invalid;
        }
        if (count == capacity) return LexStatus::limit;
        out[count++] = Token{start,i-start};
    }
    return LexStatus::ok;
}
}

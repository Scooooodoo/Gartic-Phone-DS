#include "station_codec.hpp"
#include <cstring>
namespace gp {
namespace {
constexpr uint8_t Magic[8]={'L','Z','O','n',0,0x2f,0xf1,0x71};
uint32_t big32(const uint8_t* p){return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];}
}
bool stationCompressed(const uint8_t* p,size_t n){return p && n>=8 && !std::memcmp(p,Magic,8);}
size_t stationExpandedSize(const uint8_t* p,size_t n){
    if(!stationCompressed(p,n) || n<20 || (n&1))return 0;
    size_t packed=big32(p+12);
    if(packed<3 || packed>n-16 || ((16+packed+1)&~size_t(1))!=n || (16+packed<n && p[n-1]))return 0;
    return big32(p+8);
}
bool unpackStation(const uint8_t* p,size_t n,uint8_t* out,size_t capacity){
    size_t expected=stationExpandedSize(p,n);if(!expected || expected!=capacity || !out)return false;
    const uint8_t* in=p+16;size_t bytes=big32(p+12),at=0,used=0;
    auto take=[&](unsigned& value){if(at>=bytes)return false;value=in[at++];return true;};
    auto extend=[&](size_t base,size_t& count){unsigned b;do{if(!take(b) || base>capacity)return false;if(!b)base+=255;}while(!b);count=base+b;return count<=capacity;};
    auto literal=[&](size_t count){if(count>bytes-at || count>capacity-used)return false;std::memcpy(out+used,in+at,count);at+=count;used+=count;return true;};
    unsigned token;if(!take(token))return false;
    if(token>17){if(!literal(token-17) || !take(token))return false;}
    while(true){
        size_t count=0,distance=0;unsigned lo=0,hi=0;
        if(token<16){if(token)count=token+3;else if(!extend(18,count))return false;if(!literal(count) || !take(token))return false;}
        if(token>=64){lo=token;if(!take(hi))return false;distance=1+((token>>2)&7)+(hi<<3);count=(token>>5)+1;}
        else if(token>=32){
            if(token&31)count=(token&31)+2;else if(!extend(33,count))return false;
            if(!take(lo)||!take(hi))return false;
            distance=1+(lo>>2)+(hi<<6);
        }else if(token>=16){
            if(token&7)count=(token&7)+2;else if(!extend(9,count))return false;
            if(!take(lo)||!take(hi))return false;
            size_t far=((token&8)<<11)+(lo>>2)+(hi<<6);
            if(!far)return token==17 && !lo && !hi && at==bytes && used==capacity;
            distance=16384+far;
        }else return false;
        if(distance>used || count>capacity-used)return false;
        while(count--){out[used]=out[used-distance];++used;}
        if((lo&3) && !literal(lo&3))return false;
        if(!take(token))return false;
    }
}
}

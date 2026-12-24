#pragma once
#include <cstdint>
namespace gp {
#ifndef GARTIC_GUEST
// Clockwise perimeter positions in a row-major 3x3 grid. The middle square
// pulses independently; it must never interrupt the eight-square chase.
inline constexpr uint8_t ConnectionDotPath[]={0,1,2,5,8,7,6,3};
constexpr unsigned connectionDotAge(unsigned cell,uint32_t elapsed){
    const unsigned phase=(elapsed/100)%8;
    for(unsigned i=0;i<8;++i)if(ConnectionDotPath[i]==cell)return (phase+8-i)%8;
    return 8;
}
#endif
}

#pragma once
#include <vector>
#include <cstdint>
// Independent all-feature Wii export fixture; names/identity deliberately differ.
inline std::vector<uint8_t> testWirelessMii(){
    // Literal native little-endian words, not a round trip through the
    // importer's normalization algorithm. Feature values are specified in
    // wii_mii_tests and the independent big-endian import test.
    std::vector<uint8_t> p={0x97,0x73,0x51,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,128,127,1,2,3,4,5,6,7,8,
        0x40,0x6a,0xe0,0x8f,0xc0,0xba,0x2c,0xd1,0xf2,0xbc,0x80,0xaf,0x90,0xb8,0xb2,0xba,0xf4,0x8a,0x10,0xff,0xa0,0xc7,
        0x41,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
    return p;
}
inline std::vector<uint8_t> testWiiPacket(uint8_t seq,uint8_t command,unsigned mask=2,bool invalid=false){
    std::vector<uint8_t> p={uint8_t(command==0x10?39:2),0x14,seq,0,command,0};
    if(command==0x10){auto m=testWirelessMii();if(invalid)m[35]=0xff;p.insert(p.end(),m.begin(),m.end());}
    p.push_back(uint8_t(mask));p.push_back(uint8_t(mask>>8));return p;
}

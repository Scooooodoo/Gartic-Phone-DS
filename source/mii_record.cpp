#include "mii_record.hpp"
#ifndef GARTIC_GUEST
namespace gp {
bool encodeNativeMiiRecord(const Avatar& a,uint8_t* out){
    if(!out || !validAvatar(a))return false;
    uint8_t record[74]{};
    auto word=[&](unsigned at,unsigned v){record[at]=uint8_t(v);record[at+1]=uint8_t(v>>8);};
    word(0,a.body<<14|a.birthMonth<<10|a.birthDay<<5|a.shirt<<1|a.favorite);record[22]=a.height;record[23]=a.build;
    const unsigned words[]={
        unsigned(a.face<<13|a.skin<<10|a.feature<<6|(!a.mingle)<<2),unsigned(a.hair<<9|a.hairColor<<6|a.hairFlip<<5),
        unsigned(a.brows<<11|a.browRotation<<6),unsigned(a.browColor<<13|a.browSize<<9|a.browY<<4|a.browSpacing),
        unsigned(a.eyes<<10|a.eyeRotation<<5|a.eyeY),unsigned(a.eyeColor<<13|a.eyeSize<<9|a.eyeSpacing<<5),
        unsigned(a.nose<<12|a.noseSize<<8|a.noseY<<3),unsigned(a.mouth<<11|a.mouthColor<<9|a.mouthSize<<5|a.mouthY),
        unsigned(a.glasses<<12|a.glassesColor<<9|a.glassesSize<<5|a.glassesY),unsigned(a.mustache<<14|a.beard<<12|a.beardColor<<9|a.mustacheSize<<5|a.mustacheY),
        unsigned(a.mole<<15|a.moleSize<<11|a.moleY<<6|a.moleX<<1)};
    for(unsigned i=0;i<11;++i)word(32+i*2,words[i]);
    std::memcpy(out,record,sizeof(record));return true;
}
}
#endif

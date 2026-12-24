#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace gp {
// Wii Mii appearance values. Never transmitted to Download Play guests.
// One active profile only; names and a multi-Mii database are deliberately absent.
struct Avatar {
    uint8_t face=0,skin=0,hair=1,hairColor=1,brows=6,eyes=2,nose=1,mouth=23,glasses=0,shirt=5,body=0;
    uint8_t feature=0,hairFlip=0,browColor=1,browSize=4,browRotation=6,browY=10,browSpacing=2;
    uint8_t eyeColor=0,eyeSize=4,eyeRotation=4,eyeY=12,eyeSpacing=2;
    uint8_t noseSize=4,noseY=9,mouthColor=0,mouthSize=4,mouthY=13;
    uint8_t glassesColor=0,glassesSize=4,glassesY=10;
    uint8_t mustache=0,beard=0,beardColor=1,mustacheSize=4,mustacheY=10;
    uint8_t mole=0,moleSize=4,moleX=2,moleY=20;
    uint8_t height=64,build=64,birthMonth=0,birthDay=0,favorite=0,mingle=1;
};
constexpr size_t AVATAR_BYTES=sizeof(Avatar);
inline bool validBirthday(unsigned month,unsigned day){
    constexpr uint8_t days[]={0,31,29,31,30,31,30,31,31,30,31,30,31};
    return month<=12 && day<=days[month] && ((month==0)==(day==0));
}
inline bool validAvatar(const Avatar& a){
    return a.face<8 && a.skin<6 && a.hair<72 && a.hairColor<8 && a.brows<24 && a.eyes<48 && a.nose<12 && a.mouth<24 && a.glasses<9 && a.shirt<12 && a.body<2 &&
        a.feature<12 && a.hairFlip<2 && a.browColor<8 && a.browSize<=8 && a.browRotation<=11 && a.browY>=3 && a.browY<=18 && a.browSpacing<=12 &&
        a.eyeColor<6 && a.eyeSize<=7 && a.eyeRotation<=7 && a.eyeY<=18 && a.eyeSpacing<=12 && a.noseSize<=8 && a.noseY<=18 &&
        a.mouthColor<3 && a.mouthSize<=8 && a.mouthY<=18 && a.glassesColor<6 && a.glassesSize<=7 && a.glassesY<=20 &&
        a.mustache<4 && a.beard<4 && a.beardColor<8 && a.mustacheSize<=8 && a.mustacheY<=16 && a.mole<2 && a.moleSize<=8 && a.moleX<=16 && a.moleY<=30 &&
        a.height<=128 && a.build<=128 && validBirthday(a.birthMonth,a.birthDay) && a.favorite<2 && a.mingle<2;
}
inline bool decodeAvatar(const uint8_t* data,Avatar& out){Avatar a;std::memcpy(&a,data,AVATAR_BYTES);if(!validAvatar(a))return false;out=a;return true;}
inline void encodeAvatar(uint8_t* data,const Avatar& a){std::memcpy(data,&a,AVATAR_BYTES);}
inline unsigned neutralEyeRotation(unsigned){return 4;}
inline unsigned neutralBrowRotation(unsigned){return 6;}
inline Avatar presetAvatar(unsigned i){
    Avatar a;
    constexpr uint8_t skins[]={0,3,5,1,4,2},hairs[]={1,15,27,42,56,70};
    constexpr uint8_t colors[]={2,0,5,7,3,6},shirts[]={5,2,7,1,4,8};
    i%=6;a.skin=skins[i];a.hair=hairs[i];a.hairColor=a.browColor=colors[i];
    a.shirt=shirts[i];a.body=i%2;a.face=i;a.brows=unsigned(i*3);a.eyes=unsigned(i*5);
    a.eyeColor=i;a.eyeRotation=4;a.browRotation=6;a.beardColor=colors[i];return a;
}
struct MiiImportReport;
// Raw big-endian RFLCharData (.mii/.mae/.miigx/.rcd), or CRC-protected RFLStoreData.
bool importWiiMii(const uint8_t* data,size_t size,Avatar& out,MiiImportReport* report=nullptr);
// Native Wii-to-DS RFLiCharData: 74 bytes, with little-endian 16-bit words.
bool importWiiMiiWireless(const uint8_t* data,size_t size,Avatar& out,MiiImportReport* report=nullptr);
} // namespace gp

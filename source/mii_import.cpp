#include "mii_import.hpp"
#include <cstdio>
#ifndef GARTIC_GUEST
namespace gp {
namespace {
struct Bits {const uint8_t* p;unsigned at=0;unsigned get(unsigned n){unsigned v=0;while(n--){v=(v<<1)|((p[at/8]>>(7-at%8))&1);++at;}return v;}void skip(unsigned n){at+=n;}};
uint16_t crc16(const uint8_t* p,size_t n){uint16_t crc=0;while(n--){crc^=uint16_t(*p++)<<8;for(int i=0;i<8;++i)crc=uint16_t(crc&0x8000?(crc<<1)^0x1021:crc<<1);}return crc;}
}
const MiiField* miiFields(size_t& count){
    static const MiiField fields[]={
        {"Face",&Avatar::face,0,7},
        {"Skin",&Avatar::skin,0,5},
        {"Face details",&Avatar::feature,0,11},
        {"Hair",&Avatar::hair,0,71},
        {"Hair color",&Avatar::hairColor,0,7},
        {"Hair flip",&Avatar::hairFlip,0,1},
        {"Eyebrows",&Avatar::brows,0,23},
        {"Brow color",&Avatar::browColor,0,7},
        {"Brow size",&Avatar::browSize,0,8},
        {"Brow rotation",&Avatar::browRotation,0,11},
        {"Brow height",&Avatar::browY,3,18},
        {"Brow spacing",&Avatar::browSpacing,0,12},
        {"Eyes",&Avatar::eyes,0,47},
        {"Eye color",&Avatar::eyeColor,0,5},
        {"Eye size",&Avatar::eyeSize,0,7},
        {"Eye rotation",&Avatar::eyeRotation,0,7},
        {"Eye height",&Avatar::eyeY,0,18},
        {"Eye spacing",&Avatar::eyeSpacing,0,12},
        {"Nose",&Avatar::nose,0,11},
        {"Nose size",&Avatar::noseSize,0,8},
        {"Nose height",&Avatar::noseY,0,18},
        {"Mouth",&Avatar::mouth,0,23},
        {"Mouth color",&Avatar::mouthColor,0,2},
        {"Mouth size",&Avatar::mouthSize,0,8},
        {"Mouth height",&Avatar::mouthY,0,18},
        {"Glasses",&Avatar::glasses,0,8},
        {"Glasses color",&Avatar::glassesColor,0,5},
        {"Glasses size",&Avatar::glassesSize,0,7},
        {"Glasses height",&Avatar::glassesY,0,20},
        {"Mustache",&Avatar::mustache,0,3},
        {"Beard",&Avatar::beard,0,3},
        {"Beard color",&Avatar::beardColor,0,7},
        {"Mustache size",&Avatar::mustacheSize,0,8},
        {"Mustache height",&Avatar::mustacheY,0,16},
        {"Mole",&Avatar::mole,0,1},
        {"Mole size",&Avatar::moleSize,0,8},
        {"Mole horizontal",&Avatar::moleX,0,16},
        {"Mole height",&Avatar::moleY,0,30},
        {"Body height",&Avatar::height,0,128},
        {"Build",&Avatar::build,0,128},
        {"Gender",&Avatar::body,0,1},
        {"Shirt",&Avatar::shirt,0,11},
        {"Birth month",&Avatar::birthMonth,0,12},
        {"Birth day",&Avatar::birthDay,0,31},
        {"Favorite",&Avatar::favorite,0,1},
        {"Mingle",&Avatar::mingle,0,1},
    };
    count=sizeof(fields)/sizeof(*fields);return fields;
}
void miiImportMessage(const MiiImportReport& r,char* out,size_t n){
    switch(r.code){
    case MiiImportReport::Code::Ok:std::snprintf(out,n,"Mii received.");break;
    case MiiImportReport::Code::Size:std::snprintf(out,n,"Incomplete Mii record.");break;
    case MiiImportReport::Code::Checksum:std::snprintf(out,n,"Mii file checksum failed.");break;
    case MiiImportReport::Code::Range:std::snprintf(out,n,"%s: %u (supported %u-%u).",r.field,r.value,r.minimum,r.maximum);break;
    case MiiImportReport::Code::Birthday:std::snprintf(out,n,"Invalid birthday: %u/%u.",unsigned(r.decoded.birthMonth),unsigned(r.decoded.birthDay));break;
    }
}
bool normalizeWiiMiiWireless(const uint8_t* data,size_t size,uint8_t out[74]){
    if(!data || size!=74 || !out)return false;
    uint8_t normalized[74];std::memcpy(normalized,data,74);
    // Header, UTF-16 names and feature words; height/build and identity bytes
    // retain their byte order. This is not a 76-byte CRC-protected SD export.
    for(unsigned i=0;i<74;i+=2){
        if(i>=22 && i<32)continue;
        normalized[i]=data[i+1];normalized[i+1]=data[i];
    }
    std::memcpy(out,normalized,74);return true;
}
bool importWiiMiiWireless(const uint8_t* data,size_t size,Avatar& out,MiiImportReport* report){
    uint8_t normalized[74];
    if(!normalizeWiiMiiWireless(data,size,normalized))return importWiiMii(nullptr,0,out,report);
    return importWiiMii(normalized,74,out,report);
}
bool importWiiMii(const uint8_t* data,size_t size,Avatar& out,MiiImportReport* report){
    MiiImportReport local;auto& info=report?*report:local;info=MiiImportReport{};
    if(!data || (size!=74 && size!=76)){info.code=MiiImportReport::Code::Size;return false;}
    if(size==76 && crc16(data,size)){info.code=MiiImportReport::Code::Checksum;return false;}
    Avatar a;Bits b{data};
    b.skip(1); // Unused header padding, ignored by the original receiver.
    a.body=b.get(1);a.birthMonth=b.get(4);a.birthDay=b.get(5);a.shirt=b.get(4);a.favorite=b.get(1);
    b.skip(160);a.height=b.get(8);a.build=b.get(8);b.skip(64);
    a.face=b.get(3);a.skin=b.get(3);a.feature=b.get(4);b.skip(3);a.mingle=uint8_t(!b.get(1));b.skip(2);
    a.hair=b.get(7);a.hairColor=b.get(3);a.hairFlip=b.get(1);b.skip(5);
    a.brows=b.get(5);a.browRotation=b.get(5);b.skip(6);a.browColor=b.get(3);a.browSize=b.get(4);a.browY=b.get(5);a.browSpacing=b.get(4);
    a.eyes=b.get(6);a.eyeRotation=b.get(5);a.eyeY=b.get(5);a.eyeColor=b.get(3);a.eyeSize=b.get(4);a.eyeSpacing=b.get(4);b.skip(5);
    a.nose=b.get(4);a.noseSize=b.get(4);a.noseY=b.get(5);b.skip(3);
    a.mouth=b.get(5);a.mouthColor=b.get(2);a.mouthSize=b.get(4);a.mouthY=b.get(5);
    a.glasses=b.get(4);a.glassesColor=b.get(3);a.glassesSize=b.get(4);a.glassesY=b.get(5);
    a.mustache=b.get(2);a.beard=b.get(2);a.beardColor=b.get(3);a.mustacheSize=b.get(4);a.mustacheY=b.get(5);
    a.mole=b.get(1);a.moleSize=b.get(4);a.moleY=b.get(5);a.moleX=b.get(5);b.skip(1);
    info.decoded=a;
    size_t count;auto* fields=miiFields(count);
    for(size_t i=0;i<count;++i){const auto& f=fields[i];unsigned v=a.*(f.member);
        if(v<f.minimum || v>f.maximum){info.code=MiiImportReport::Code::Range;info.field=f.name;info.value=v;info.minimum=f.minimum;info.maximum=f.maximum;return false;}}
    if(!validBirthday(a.birthMonth,a.birthDay)){info.code=MiiImportReport::Code::Birthday;return false;}
    out=a;return true;
}
}
#endif

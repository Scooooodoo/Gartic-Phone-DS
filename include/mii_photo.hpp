#pragma once
#include <cstddef>
#include <cstdint>
namespace gp {
constexpr unsigned MII_PHOTO_WIDTH=96,MII_PHOTO_HEIGHT=160;
constexpr size_t MII_PHOTO_PIXELS=MII_PHOTO_WIDTH*MII_PHOTO_HEIGHT;
constexpr size_t MII_PHOTO_BYTES=MII_PHOTO_PIXELS+16;
struct MiiPhoto {uint8_t pixels[MII_PHOTO_PIXELS]{};};
struct PhotoRegion {uint8_t x,y,width,height;};
const MiiPhoto& presetPhoto(unsigned index);
uint32_t presetPhotoId(unsigned index);
const PhotoRegion& presetHeadRegion(unsigned index);
PhotoRegion photoHeadRegion(const MiiPhoto& photo);
uint32_t photoHash(const MiiPhoto& photo);
bool validPhotoPixels(const uint8_t* pixels);
bool decodePhoto(const uint8_t* data,size_t size,MiiPhoto& out);
size_t encodePhoto(uint8_t* data,const MiiPhoto& photo);
uint8_t miiSwatch(unsigned kind,unsigned index);
void miiPalette(uint16_t* palette);
bool expandMiiData(const uint8_t* data,size_t size,uint8_t* out,size_t outputSize);
} // namespace gp

#include "mii_photo.hpp"
#include "avatar.hpp"
namespace gp {
void renderOriginalPortrait(const Avatar&,MiiPhoto&);
const MiiPhoto& presetPhoto(unsigned index){
    static MiiPhoto photos[6];static bool loaded[6]{};index%=6;
    if(!loaded[index]){renderOriginalPortrait(presetAvatar(index),photos[index]);loaded[index]=true;}return photos[index];
}
uint32_t presetPhotoId(unsigned index){return photoHash(presetPhoto(index));}
const PhotoRegion& presetHeadRegion(unsigned index){
    static PhotoRegion regions[6]{};index%=6;
    if(!regions[index].width)regions[index]=photoHeadRegion(presetPhoto(index));
    return regions[index];
}
}

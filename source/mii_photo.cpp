#include "mii_photo.hpp"
#include "mii_photo_palette.hpp"
#include "ui.hpp"
#include <algorithm>
#include <cstring>
namespace gp {
uint32_t photoHash(const MiiPhoto& p){return crc32(p.pixels,sizeof(p.pixels));}
PhotoRegion photoHeadRegion(const MiiPhoto& photo){
    // The portrait format reserves its upper 100 rows for the head. Match
    // the baked preset crops and remove transparent padding before scaling.
    int left=MII_PHOTO_WIDTH,top=100,right=-1,bottom=-1;
    for(int y=0;y<100;++y)for(int x=0;x<int(MII_PHOTO_WIDTH);++x)if(photo.pixels[y*MII_PHOTO_WIDTH+x]){
        left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=y;
    }
    if(right<left)return {};
    return {uint8_t(left),uint8_t(top),uint8_t(right-left+1),uint8_t(bottom-top+1)};
}
bool validPhotoPixels(const uint8_t* pixels){
    bool allowed[256]{};allowed[0]=true;for(auto i:miiphotoart::PaletteSlots)allowed[i]=true;
    bool visible=false;for(size_t i=0;i<MII_PHOTO_PIXELS;++i){if(!allowed[pixels[i]])return false;visible|=pixels[i]!=0;}return visible;
}
namespace {
size_t pack(const uint8_t* raw,uint8_t* out,size_t capacity){
    size_t i=0,used=0;
    while(i<MII_PHOTO_PIXELS){
        size_t n=1;while(i+n<MII_PHOTO_PIXELS && n<128 && raw[i+n]==raw[i])++n;
        if(n>=3){if(used+2>capacity)return 0;out[used++]=uint8_t(127+n);out[used++]=raw[i];i+=n;}
        else{size_t start=i;i+=n;while(i<MII_PHOTO_PIXELS && i-start<128){if(i+2<MII_PHOTO_PIXELS && raw[i]==raw[i+1] && raw[i]==raw[i+2])break;++i;}
            size_t len=i-start;if(used+len+1>capacity)return 0;out[used++]=uint8_t(len-1);std::memcpy(out+used,raw+start,len);used+=len;}
    }return used;
}
bool unpack(const uint8_t* p,size_t n,uint8_t* out){
    size_t used=0,pos=0;while(pos<n){unsigned tag=p[pos++],len=tag>=128?tag-127:tag+1;if(len>MII_PHOTO_PIXELS-used)return false;
        if(tag>=128){if(pos>=n)return false;std::memset(out+used,p[pos++],len);}
        else{if(len>n-pos)return false;std::memcpy(out+used,p+pos,len);pos+=len;}used+=len;}
    return used==MII_PHOTO_PIXELS;
}
}
size_t encodePhoto(uint8_t* out,const MiiPhoto& photo){
    std::memcpy(out,"GPMP",4);out[4]=1;out[5]=MII_PHOTO_WIDTH;out[6]=MII_PHOTO_HEIGHT;out[7]=0;
    write32(out+8,miiphotoart::PaletteId);write32(out+12,photoHash(photo));
    size_t n=pack(photo.pixels,out+16,MII_PHOTO_PIXELS-1);if(n){out[7]=1;return n+16;}
    std::memcpy(out+16,photo.pixels,MII_PHOTO_PIXELS);return MII_PHOTO_BYTES;
}
bool decodePhoto(const uint8_t* data,size_t size,MiiPhoto& out){
    if(!data || size<16 || size>MII_PHOTO_BYTES || std::memcmp(data,"GPMP",4) || data[4]!=1 || data[5]!=MII_PHOTO_WIDTH || data[6]!=MII_PHOTO_HEIGHT || data[7]>1 || read32(data+8)!=miiphotoart::PaletteId)return false;
    // Decode in a fixed scratch buffer; invalid packets never corrupt a cached portrait.
    static MiiPhoto scratch;
    if(data[7]){if(!unpack(data+16,size-16,scratch.pixels))return false;}
    else {if(size!=MII_PHOTO_BYTES)return false;std::memcpy(scratch.pixels,data+16,MII_PHOTO_PIXELS);}
    if(!validPhotoPixels(scratch.pixels) || photoHash(scratch)!=read32(data+12))return false;
    out=scratch;return true;
}
bool expandMiiData(const uint8_t* data,size_t size,uint8_t* out,size_t outputSize){
    if(size<4 || data[0]!=0x10 || (unsigned(data[1])|(unsigned(data[2])<<8)|(unsigned(data[3])<<16))!=outputSize)return false;
    size_t pos=4,used=0;while(used<outputSize){if(pos>=size)return false;unsigned flags=data[pos++];
        for(unsigned bit=0;bit<8 && used<outputSize;++bit){if(flags&(128>>bit)){if(size-pos<2)return false;
            unsigned token=(unsigned(data[pos])<<8)|data[pos+1];pos+=2;unsigned n=(token>>12)+3,d=(token&4095)+1;
            if(d>used || n>outputSize-used)return false;
            while(n--){out[used]=out[used-d];++used;}}
            else{if(pos>=size)return false;out[used++]=data[pos++];}}
    }return true;
}
void Screen::photo(int x,int base,int height,const MiiPhoto& p){
    if(height<=0 || height>192)return;
    int w=height*int(MII_PHOTO_WIDTH)/int(MII_PHOTO_HEIGHT),left=x-w/2,top=base-height;
    if(w<=0)return;
    for(int dy=std::max(0,top);dy<std::min(192,base);++dy)for(int dx=std::max(0,left);dx<std::min(256,left+w);++dx){
        uint8_t color=p.pixels[(dy-top)*MII_PHOTO_HEIGHT/height*MII_PHOTO_WIDTH+(dx-left)*MII_PHOTO_WIDTH/w];if(color)pixels[dy*256+dx]=color;}
}
void Screen::photoHead(int x,int y,int height,const MiiPhoto& p){
    if(height<=0 || height>192)return;
    int size=height*3/2,left=x-size/2,top=y-size/2;
    for(int dy=std::max(0,top);dy<std::min(192,top+size);++dy)for(int dx=std::max(0,left);dx<std::min(256,left+size);++dx){
        uint8_t color=p.pixels[(dy-top)*96/size*MII_PHOTO_WIDTH+(dx-left)*96/size];if(color)pixels[dy*256+dx]=color;}
}
void Screen::photoHead(int x,int y,int size,const MiiPhoto& p,const PhotoRegion& region){
    if(size<=0 || size>192 || !region.width || !region.height ||
       unsigned(region.x)+region.width>MII_PHOTO_WIDTH || unsigned(region.y)+region.height>MII_PHOTO_HEIGHT)return;
    const int extent=std::max(region.width,region.height);
    const int width=size*int(region.width)/extent,height=size*int(region.height)/extent;
    if(!width || !height)return;
    const int left=x-width/2,top=y-height/2;
    for(int dy=std::max(0,top);dy<std::min(192,top+height);++dy){
        const int row=(region.y+(2*(dy-top)+1)*region.height/(2*height))*MII_PHOTO_WIDTH;
        for(int dx=std::max(0,left);dx<std::min(256,left+width);++dx){
            const uint8_t color=p.pixels[row+region.x+(2*(dx-left)+1)*region.width/(2*width)];
            if(color)pixels[dy*256+dx]=color;
        }
    }
}
void miiPalette(uint16_t* out){
    for(unsigned i=0;i<sizeof(miiphotoart::PaletteSlots);++i){const uint8_t* c=miiphotoart::PaletteRGB+i*3;out[miiphotoart::PaletteSlots[i]]=uint16_t((c[0]>>3)|((c[1]>>3)<<5)|((c[2]>>3)<<10));}
    // Swatches are UI-only; photo pixels only reference the reserved atlas palette.
    constexpr uint8_t skins[][3]={{255,211,173},{255,182,107},{222,121,66},{255,170,140},{173,81,41},{99,44,24}};
    constexpr uint8_t hair[][3]={{30,26,24},{64,32,16},{92,24,10},{124,58,20},{120,120,128},{78,62,16},{136,88,24},{208,160,74}};
    constexpr uint8_t shirts[][3]={{210,30,30},{245,135,20},{240,210,20},{130,200,30},{25,145,50},{30,80,200},{40,185,220},{245,110,170},{145,60,190},{110,65,25},{240,240,240},{30,30,30}};
    auto rgb=[](const uint8_t* c){return uint16_t((c[0]>>3)|((c[1]>>3)<<5)|((c[2]>>3)<<10));};
    (void)rgb;(void)skins;(void)hair;(void)shirts;
}
uint8_t miiSwatch(unsigned kind,unsigned index){
    constexpr uint8_t colors[][3]={{255,211,173},{255,182,107},{222,121,66},{255,170,140},{173,81,41},{99,44,24},
        {30,26,24},{64,32,16},{92,24,10},{124,58,20},{120,120,128},{78,62,16},{136,88,24},{208,160,74},
        {210,30,30},{245,135,20},{240,210,20},{130,200,30},{25,145,50},{30,80,200},{40,185,220},{245,110,170},{145,60,190},{110,65,25},{240,240,240},{30,30,30},
        {25,25,25},{100,100,100},{105,60,25},{30,110,60},{40,75,180},{40,155,180},
        {175,95,75},{220,60,90},{170,35,55},
        {25,25,25},{100,70,50},{190,40,40},{60,60,140},{210,130,30},{120,120,120}};
    unsigned n=kind==0?6:kind==1?8:kind==2?12:kind==4?3:6;
    unsigned offset=kind==0?0:kind==1?6:kind==2?14:kind==3?26:kind==4?32:35;
    const uint8_t* c=colors[offset+index%n];int best=10000000;uint8_t result=0;
    for(unsigned i=0;i<sizeof(miiphotoart::PaletteSlots);++i){const uint8_t* p=miiphotoart::PaletteRGB+3*i;int dr=int(c[0])-p[0],dg=int(c[1])-p[1],db=int(c[2])-p[2],d=dr*dr+dg*dg+db*db;if(d<best){best=d;result=miiphotoart::PaletteSlots[i];}}
    return result;
}
}

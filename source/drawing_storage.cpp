#include "drawing_storage.hpp"
#ifndef GARTIC_GUEST
#include "ui.hpp"
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <algorithm>
#ifdef __NDS__
#include <fat.h>
#endif
namespace gp {
namespace {
bool makeDir(const char* path){struct stat st{};return !stat(path,&st)?S_ISDIR(st.st_mode):mkdir(path,0777)==0;}
constexpr unsigned AnimationBytes=32;
struct SavedAnimation {uint16_t frameMs=0,files[MAX_ROUNDS]{};uint8_t count=0;};
bool fileNumber(const char* name,bool animation,unsigned& number){
    const unsigned prefix=animation?10:8;
    if(std::strlen(name)!=prefix+8 || std::memcmp(name,animation?"Animation-":"Drawing-",prefix) ||
       std::strcmp(name+prefix+4,animation?".gpa":".bmp"))return false;
    number=0;
    for(unsigned i=0;i<4;++i){const char c=name[prefix+i];if(c<'0'||c>'9')return false;number=number*10+unsigned(c-'0');}
    return number!=0;
}
bool regularFile(const char* path){struct stat st{};return !stat(path,&st) && S_ISREG(st.st_mode);}
bool readAnimation(const char* root,unsigned number,SavedAnimation& animation){
    char path[192];std::snprintf(path,sizeof(path),"%s/Animation-%04u.gpa",root,number);
    FILE* file=std::fopen(path,"rb");if(!file)return false;
    uint8_t data[AnimationBytes];bool ok=std::fread(data,1,sizeof(data),file)==sizeof(data) && std::fgetc(file)==EOF;
    if(std::fclose(file))ok=false;
    if(!ok || std::memcmp(data,"GPDSAN01",8) || data[11] || !data[10] || data[10]>MAX_ROUNDS ||
       read16(data+8)<16 || read16(data+8)>10000 || read32(data+28)!=crc32(data,28))return false;
    animation.count=data[10];animation.frameMs=read16(data+8);
    for(unsigned i=0;i<MAX_ROUNDS;++i){
        animation.files[i]=read16(data+12+2*i);
        if(i>=animation.count){if(animation.files[i])return false;continue;}
        if(!animation.files[i] || animation.files[i]>9999)return false;
        for(unsigned j=0;j<i;++j)if(animation.files[j]==animation.files[i])return false;
    }
    return animation.files[0]==number;
}
bool animationFramesExist(const char* root,const SavedAnimation& animation){
    for(unsigned i=0;i<animation.count;++i){
        char path[192];std::snprintf(path,sizeof(path),"%s/Drawing-%04u.bmp",root,unsigned(animation.files[i]));
        if(!regularFile(path))return false;
    }
    return true;
}
void markDrawing(uint8_t* bits,unsigned number){bits[number/8]|=uint8_t(1u<<(number%8));}
bool markedDrawing(const uint8_t* bits,unsigned number){return bits[number/8]&(1u<<(number%8));}
}
#ifndef __NDS__
void DrawingStorage::setRoot(const char* root){cancel();mounted_=root && std::strlen(root)<sizeof(root_);if(mounted_)std::strcpy(root_,root);}
#endif
bool DrawingStorage::mount(){
#ifdef __NDS__
    if(!mounted_)mounted_=fatInit(2,true);
#endif
    if(!mounted_){std::strcpy(message_,"SD card unavailable. Drawing not saved.");return false;}
    return true;
}
bool DrawingStorage::directory(){
    if(!mount())return false;
#ifdef __NDS__
    if(!makeDir("/data") || !makeDir("/data/gartic-phone-ds-public"))return false;
#endif
    return makeDir(root_);
}
void DrawingStorage::fail(const char* reason){cancelFile();std::snprintf(message_,sizeof(message_),"%s",reason);}
void DrawingStorage::cancelFile(){
    if(file_){std::fclose(file_);file_=nullptr;}
    if(temp_[0])std::remove(temp_);
    temp_[0]=0;
}
void DrawingStorage::releaseRound(){if(roundArchive_){roundArchive_->release();roundArchive_=nullptr;}}
void DrawingStorage::cancel(){
    cancelFile();
    if(roundArchive_)std::snprintf(message_,sizeof(message_),"Save canceled: %u/%u drawings saved.",unsigned(roundSaved_),unsigned(roundTotal_));
    releaseRound();
}
bool DrawingStorage::begin(){
    if(busy())return false;
    roundTotal_=roundSaved_=roundAnimations_=0;roundFrameMs_=0;reserveAnimations();
    return beginFile();
}
void DrawingStorage::reserveAnimations(){
    std::memset(reservedDrawings_,0,sizeof(reservedDrawings_));
    if(!mount())return;
    DIR* dir=opendir(root_);if(!dir)return;
    while(auto* entry=readdir(dir)){
        unsigned number;SavedAnimation animation;
        if(fileNumber(entry->d_name,true,number) && readAnimation(root_,number,animation))
            for(unsigned i=0;i<animation.count;++i)markDrawing(reservedDrawings_,animation.files[i]);
    }
    closedir(dir);
}
bool DrawingStorage::beginFile(){
    rows_=0;filename_[0]=0;std::strcpy(message_,"Could not create the drawings folder.");
    if(!directory())return false;
    struct stat st{};int fd=-1;
    for(unsigned n=1;n<=9999;++n){
        if(markedDrawing(reservedDrawings_,n))continue;
        std::snprintf(filename_,sizeof(filename_),"Drawing-%04u.bmp",n);
        std::snprintf(final_,sizeof(final_),"%s/%s",root_,filename_);
        char candidate[192];std::snprintf(candidate,sizeof(candidate),"%s/Drawing-%04u.tmp",root_,n);
        if(!stat(final_,&st) || !stat(candidate,&st))continue;
        char sequence[192];std::snprintf(sequence,sizeof(sequence),"%s/Animation-%04u.gpa",root_,n);
        if(!stat(sequence,&st))continue;
        std::snprintf(sequence,sizeof(sequence),"%s/Animation-%04u.tmp",root_,n);
        if(!stat(sequence,&st))continue;
        fd=open(candidate,O_WRONLY|O_CREAT|O_EXCL,0666);
        if(fd<0){if(errno==EEXIST)continue;std::strcpy(message_,"SD write failed. Drawing not saved.");return false;}
        std::strcpy(temp_,candidate);fileNumber_=uint16_t(n);break;
    }
    if(fd<0){std::strcpy(message_,"Drawing folder is full (9999 files).");return false;}
    file_=fdopen(fd,"wb");if(!file_){close(fd);fail("Could not open the drawing file.");return false;}
    // Standard 4-bit indexed BMP, with a 16-color table and bottom-up rows.
    uint8_t header[54]{};header[0]='B';header[1]='M';write32(header+2,118+IMAGE_BYTES);write32(header+10,118);
    write32(header+14,40);write32(header+18,WIDTH);write32(header+22,HEIGHT);write16(header+26,1);write16(header+28,4);
    write32(header+34,IMAGE_BYTES);write32(header+38,2835);write32(header+42,2835);write32(header+46,16);
    if(std::fwrite(header,1,sizeof(header),file_)!=sizeof(header)){fail("SD write failed. Drawing not saved.");return false;}
    uint16_t colors[256];palette(colors);
    for(unsigned i=0;i<16;++i){const auto c=colors[i+1];const uint8_t bgra[]={uint8_t(((c>>10)&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t((c&31)*255/31),0};
        if(std::fwrite(bgra,1,4,file_)!=4){fail("SD write failed. Drawing not saved.");return false;}
    }
    std::strcpy(message_,"Saving drawing...");return true;
}
bool DrawingStorage::beginRound(const Archive* archive,unsigned players,unsigned rounds,uint16_t frameMs){
    if(busy())return false;
    roundTotal_=roundSaved_=roundCursor_=roundAnimations_=0;roundFrameMs_=frameMs;
    if(!archive || players<2 || players>MAX_PLAYERS || !rounds || rounds>MAX_ROUNDS){std::strcpy(message_,"The round could not be read.");return false;}
    roundEntries_=uint8_t(players*rounds);roundRounds_=uint8_t(rounds);
    for(unsigned i=0;i<roundEntries_;++i)if(archive->entry(i/rounds,i%rounds).kind==EntryKind::Image)++roundTotal_;
    if(!roundTotal_){std::strcpy(message_,"No drawings in this round.");return false;}
    if(frameMs && (frameMs<16 || frameMs>10000 || roundTotal_!=roundEntries_)){
        std::strcpy(message_,"The animation could not be read.");return false;
    }
    // Keep the cached results alive if the host returns everyone to the lobby.
    // No second image collection or per-drawing copy is allocated.
    roundArchive_=archive->retain();
    std::memset(roundFiles_,0,sizeof(roundFiles_));reserveAnimations();
    return nextRoundDrawing();
}
void DrawingStorage::finishRound(bool success){
    char reason[sizeof(message_)];std::snprintf(reason,sizeof(reason),"%s",message_);
    releaseRound();
    if(success && roundFrameMs_)std::snprintf(message_,sizeof(message_),"Saved %u animations (%u frames).",unsigned(roundAnimations_),unsigned(roundSaved_));
    else if(success)std::snprintf(message_,sizeof(message_),"Saved all %u drawings.",unsigned(roundSaved_));
    else std::snprintf(message_,sizeof(message_),"Saved %u/%u drawings. %.48s",unsigned(roundSaved_),unsigned(roundTotal_),reason);
}
bool DrawingStorage::saveAnimation(){
    uint8_t data[AnimationBytes]{};std::memcpy(data,"GPDSAN01",8);write16(data+8,roundFrameMs_);data[10]=roundRounds_;
    for(unsigned i=0;i<roundRounds_;++i)write16(data+12+2*i,roundFiles_[i]);
    write32(data+28,crc32(data,28));
    char temp[192],final[192];const unsigned number=roundFiles_[0];
    std::snprintf(temp,sizeof(temp),"%s/Animation-%04u.tmp",root_,number);
    std::snprintf(final,sizeof(final),"%s/Animation-%04u.gpa",root_,number);
    struct stat st{};int fd=stat(final,&st)?open(temp,O_WRONLY|O_CREAT|O_EXCL,0666):-1;
    if(fd<0){std::strcpy(message_,"Could not save the animation sequence.");return false;}
    FILE* file=fdopen(fd,"wb");bool ok=false;
    if(file){ok=std::fwrite(data,1,sizeof(data),file)==sizeof(data);if(std::fclose(file))ok=false;}
    else close(fd);
    if(!ok || !stat(final,&st) || std::rename(temp,final)){
        std::remove(temp);std::strcpy(message_,"Could not finish saving the animation.");return false;
    }
    ++roundAnimations_;return true;
}
bool DrawingStorage::nextRoundDrawing(){
    while(roundCursor_<roundEntries_){
        const unsigned index=roundCursor_++;
        const auto& entry=roundArchive_->entry(index/roundRounds_,index%roundRounds_);
        if(entry.kind!=EntryKind::Image)continue;
        roundImage_=entry.imageIndex;
        if(beginFile())return true;
        finishRound(false);return false;
    }
    finishRound(true);return true;
}
void DrawingStorage::advance(const uint8_t* packed){
    if(!file_)return;
    if(roundArchive_)packed=roundArchive_->imageData(roundImage_);
    const bool complete=advanceFile(packed);
    if(!roundArchive_)return;
    if(complete){
        if(roundFrameMs_)roundFiles_[(roundCursor_-1)%roundRounds_]=fileNumber_;
        ++roundSaved_;
        if(roundFrameMs_ && roundSaved_%roundRounds_==0 && !saveAnimation()){finishRound(false);return;}
        nextRoundDrawing();
    }
    else if(!file_)finishRound(false);
}
bool DrawingStorage::advanceFile(const uint8_t* packed){
    if(!packed){fail("The drawing could not be read.");return false;}
    // One KiB per frame keeps wireless polling and display acknowledgments live.
    for(unsigned budget=0;budget<8 && rows_<HEIGHT;++budget){
        uint8_t row[WIDTH/2];const uint8_t* source=packed+(HEIGHT-1-int(rows_))*WIDTH/2;
        for(unsigned x=0;x<sizeof(row);++x)row[x]=uint8_t((source[x]<<4)|(source[x]>>4));
        if(std::fwrite(row,1,sizeof(row),file_)!=sizeof(row)){fail("SD write failed. Drawing not saved.");return false;}
        ++rows_;
    }
    if(rows_!=HEIGHT)return false;
    bool ok=std::fclose(file_)==0;file_=nullptr;struct stat st{};
    if(!ok || !stat(final_,&st) || std::rename(temp_,final_)!=0){fail("Could not finish saving the drawing.");return false;}
    temp_[0]=0;std::snprintf(message_,sizeof(message_),"Saved drawings/%s",filename_);
    return true;
}

bool DrawingStorage::loadDrawing(unsigned number,uint8_t* packed){
    char path[192];std::snprintf(path,sizeof(path),"%s/Drawing-%04u.bmp",root_,number);
    FILE* file=std::fopen(path,"rb");if(!file)return false;
    uint8_t header[118];bool ok=std::fread(header,1,sizeof(header),file)==sizeof(header);
    const int32_t height=ok?int32_t(read32(header+22)):0;
    ok=ok && header[0]=='B' && header[1]=='M' && read32(header+2)==118+IMAGE_BYTES &&
        read32(header+10)==118 && read32(header+14)==40 && read32(header+18)==WIDTH &&
        (height==HEIGHT || height==-HEIGHT) && read16(header+26)==1 && read16(header+28)==4 &&
        read32(header+30)==0 && (read32(header+46)==0 || read32(header+46)==16);
    uint16_t colors[256];palette(colors);
    for(unsigned i=0;ok && i<16;++i){const auto c=colors[i+1];const uint8_t* rgb=header+54+i*4;
        ok=rgb[0]==((c>>10)&31)*255/31 && rgb[1]==((c>>5)&31)*255/31 && rgb[2]==(c&31)*255/31;
    }
    for(int row=0;ok && row<HEIGHT;++row){uint8_t bytes[WIDTH/2];ok=std::fread(bytes,1,sizeof(bytes),file)==sizeof(bytes);
        if(ok){uint8_t* dest=packed+(height>0?HEIGHT-1-row:row)*WIDTH/2;
            for(unsigned x=0;x<sizeof(bytes);++x)dest[x]=uint8_t((bytes[x]<<4)|(bytes[x]>>4));}
    }
    if(std::fclose(file))ok=false;
    return ok;
}
bool DrawingStorage::browse(int direction,uint8_t* packed){
    if(busy() || !packed)return false;
    const unsigned current=direction?unsigned(galleryNumber_)*2+unsigned(galleryAnimation_):0;
    galleryReady_=galleryAnimation_=false;galleryFrameCount_=galleryFrame_=0;galleryFrameMs_=0;
    galleryCount_=galleryPosition_=0;std::memset(packed,0,IMAGE_BYTES);
    if(!mount()){std::strcpy(message_,"SD card unavailable.");return false;}
    DIR* dir=opendir(root_);
    if(!dir){std::strcpy(message_,errno==ENOENT?"No saved drawings yet.":"Could not read the drawings folder.");return false;}
    unsigned first=0,choice=0,newer=0;bool currentExists=false;
    uint8_t grouped[1250]{};
    auto consider=[&](unsigned number,bool animation){
        const unsigned key=number*2+unsigned(animation);
        ++galleryCount_;first=std::max(first,key);
        if(key==current)currentExists=true;
        if(current && key>current)++newer;
        if(!current)return;
        if(direction>0 && key<current)choice=std::max(choice,key);
        if(direction<0 && key>current && (!choice || key<choice))choice=key;
    };
    // Complete sequences appear once, while their unchanged individual BMPs
    // remain available on the card. Damaged/missing sequence data never hides
    // the surviving still drawings from the collection.
    while(auto* entry=readdir(dir)){
        unsigned number;if(!fileNumber(entry->d_name,true,number))continue;
        char path[192];std::snprintf(path,sizeof(path),"%s/Animation-%04u.gpa",root_,number);
        if(!regularFile(path))continue;
        consider(number,true);SavedAnimation animation;
        if(readAnimation(root_,number,animation) && animationFramesExist(root_,animation))
            for(unsigned i=0;i<animation.count;++i)markDrawing(grouped,animation.files[i]);
    }
    closedir(dir);
    dir=opendir(root_);
    if(!dir){galleryCount_=0;std::strcpy(message_,"Could not read the drawings folder.");return false;}
    while(auto* entry=readdir(dir)){
        unsigned number;if(!fileNumber(entry->d_name,false,number) || markedDrawing(grouped,number))continue;
        char path[192];std::snprintf(path,sizeof(path),"%s/Drawing-%04u.bmp",root_,number);
        if(regularFile(path))consider(number,false);
    }
    closedir(dir);
    if(!galleryCount_){galleryNumber_=0;std::strcpy(message_,"No saved drawings yet.");return false;}
    const unsigned selected=!current || (!choice && !currentExists)?first:choice?choice:current;
    galleryNumber_=uint16_t(selected/2);galleryAnimation_=selected&1;
    galleryPosition_=uint16_t(!current || (!choice && !currentExists)?1:direction>0 && choice?newer+(currentExists?2:1):direction<0 && choice?newer:newer+1);
    galleryPosition_=uint16_t(std::min(unsigned(galleryPosition_),unsigned(galleryCount_)));
    if(galleryAnimation_){
        std::snprintf(filename_,sizeof(filename_),"Animation-%04u.gpa",unsigned(galleryNumber_));
        SavedAnimation animation;
        if(!readAnimation(root_,galleryNumber_,animation)){std::strcpy(message_,"This animation could not be opened.");return false;}
        galleryFrameCount_=animation.count;galleryFrameMs_=animation.frameMs;
        std::memcpy(galleryFiles_,animation.files,sizeof(galleryFiles_));
        return showGalleryFrame(0,packed);
    }
    std::snprintf(filename_,sizeof(filename_),"Drawing-%04u.bmp",unsigned(galleryNumber_));galleryFrameCount_=1;
    galleryReady_=loadDrawing(galleryNumber_,packed);
    if(!galleryReady_){std::memset(packed,0,IMAGE_BYTES);std::strcpy(message_,"This drawing could not be opened.");}
    else message_[0]=0;
    return galleryReady_;
}
bool DrawingStorage::showGalleryFrame(unsigned frame,uint8_t* packed){
    if(busy() || !packed || !galleryAnimation_ || frame>=galleryFrameCount_)return false;
    galleryFrame_=uint8_t(frame);std::memset(packed,0,IMAGE_BYTES);
    galleryReady_=loadDrawing(galleryFiles_[frame],packed);
    if(!galleryReady_){std::memset(packed,0,IMAGE_BYTES);std::strcpy(message_,"This animation frame could not be opened.");}
    else message_[0]=0;
    return galleryReady_;
}
}
#endif

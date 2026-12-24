#include "mii_storage.hpp"
#ifndef GARTIC_GUEST
#include "ui.hpp"
#include "mii_renderer.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <dirent.h>
#include <sys/stat.h>
#ifdef __NDS__
#include <fat.h>
#endif
namespace gp {
namespace {
uint8_t buffer[MII_PHOTO_BYTES+AVATAR_BYTES+24];
bool makeDir(const char* p){return mkdir(p,0777)==0 || errno==EEXIST;}
bool readFile(const char* path,uint8_t* out,size_t cap,size_t& size){
    FILE* f=std::fopen(path,"rb");if(!f)return false;size=std::fread(out,1,cap,f);bool ok=!std::ferror(f) && std::fgetc(f)==EOF;std::fclose(f);return ok;
}
bool writeFile(const char* path,const uint8_t* data,size_t n){
    FILE* f=std::fopen(path,"wb");if(!f)return false;bool ok=std::fwrite(data,1,n,f)==n;ok=(std::fclose(f)==0)&&ok;return ok;
}
bool commit(const char* temp,const char* final){
    // Newlib FAT rename does not replace existing files on every loader. Keep
    // the previous valid profile as a recovery copy until the new one commits.
    char backup[400];std::snprintf(backup,sizeof(backup),"%s.bak",final);std::remove(backup);
    bool existed=std::rename(final,backup)==0;
    if(std::rename(temp,final)!=0){if(existed)std::rename(backup,final);return false;}std::remove(backup);return true;
}
bool extension(const char* n){const char* p=std::strrchr(n,'.');if(!p)return false;char ext[12]{};unsigned i=0;for(;p[i] && i<11;++i){char c=p[i];ext[i]=c>='A'&&c<='Z'?char(c+32):c;}if(p[i])return false;return !std::strcmp(ext,".mii")||!std::strcmp(ext,".miigx")||!std::strcmp(ext,".mae")||!std::strcmp(ext,".rcd");}
}
void MiiStorage::path(char* out,size_t size,const char* file)const{std::snprintf(out,size,"%s/%s",root_,file);}
#ifndef __NDS__
void MiiStorage::setRoot(const char* root){std::snprintf(root_,sizeof(root_),"%s",root?root:"");mounted_=true;}
#endif
bool MiiStorage::mount(){
#ifdef __NDS__
    mounted_=fatInit(2,true);
#else
    // Desktop App tests never access the user's filesystem implicitly.
    if(!mounted_){std::strcpy(message_,"No writable SD card. Mii is kept for this session.");return false;}
#endif
    if(!mounted_){std::strcpy(message_,"No writable SD card. Mii is kept for this session.");return false;}return true;
}
bool MiiStorage::ensureDirectories(){
    if(!mounted_)return false;
#ifdef __NDS__
    if(!makeDir("/data"))return false;
#endif
    if(!makeDir(root_))return false;
    char p[400];path(p,sizeof(p),"import");return makeDir(p);
}
bool MiiStorage::load(Avatar& avatar,MiiPhoto& photo){
    if(!mounted_)return false;
    char p[400];size_t n=0;
    for(const char* file:{"profile.gpm","profile.gpm.bak"}){
        path(p,sizeof(p),file);if(!readFile(p,buffer,sizeof(buffer),n) || n<24+AVATAR_BYTES+16 || std::memcmp(buffer,"GPDSMI02",8) || read16(buffer+8)!=AVATAR_BYTES || read16(buffer+10)!=n-24-AVATAR_BYTES || read32(buffer+12)!=crc32(buffer+24,n-24))continue;
        Avatar a;if(!decodeAvatar(buffer+24,a) || !decodePhoto(buffer+24+AVATAR_BYTES,n-24-AVATAR_BYTES,photo))continue;
        avatar=a;
        if(read32(buffer+16)!=MII_RENDER_REVISION){
            // Upgrade an older compositor photo once. Future launches still
            // load the saved photo directly, without rebuilding its parts.
            if(!renderMiiPhoto(a,photo))return false;
            bool saved=save(a,photo);
            std::strcpy(message_,saved?"Your Mii photo was updated.":"Mii photo updated for this session; SD save failed.");
        }else std::strcpy(message_,"Your saved Mii was loaded.");
        return true;
    }return false;
}
bool MiiStorage::save(const Avatar& avatar,const MiiPhoto& photo){
    if(!validAvatar(avatar) || !validPhotoPixels(photo.pixels))return false;
    if(!mounted_ || !ensureDirectories()){std::strcpy(message_,"Mii kept for this session; SD card unavailable.");return false;}
    size_t n=encodePhoto(buffer+24+AVATAR_BYTES,photo);std::memcpy(buffer,"GPDSMI02",8);write16(buffer+8,AVATAR_BYTES);write16(buffer+10,uint16_t(n));
    encodeAvatar(buffer+24,avatar);write32(buffer+12,crc32(buffer+24,n+AVATAR_BYTES));std::memset(buffer+16,0,8);write32(buffer+16,MII_RENDER_REVISION);
    char p[400],temp[400];path(p,sizeof(p),"profile.gpm");path(temp,sizeof(temp),"profile.tmp");
    if(!writeFile(temp,buffer,24+AVATAR_BYTES+n) || !commit(temp,p)){std::strcpy(message_,"Could not save to SD. Mii kept for this session.");return false;}
    // Export a standard indexed BMP as the console's generated photo. The
    // authoritative profile contains this same image, so an interrupted export
    // never loses the active Mii or forces the editor to render it on startup.
    path(temp,sizeof(temp),"Mii.tmp");FILE* f=std::fopen(temp,"wb");bool ok=f!=nullptr;
    if(f){uint8_t header[54]{};header[0]='B';header[1]='M';write32(header+2,1078+MII_PHOTO_PIXELS);write32(header+10,1078);write32(header+14,40);write32(header+18,96);write32(header+22,160);write16(header+26,1);write16(header+28,8);write32(header+34,MII_PHOTO_PIXELS);write32(header+46,256);
        ok=std::fwrite(header,1,54,f)==54;uint16_t pal[256];palette(pal);
        for(auto c:pal){uint8_t rgb[]={uint8_t(((c>>10)&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t((c&31)*255/31),0};ok=(std::fwrite(rgb,1,4,f)==4)&&ok;}
        for(int y=159;y>=0;--y)ok=(std::fwrite(photo.pixels+y*96,1,96,f)==96)&&ok;
        ok=(std::fclose(f)==0)&&ok;
    }
    path(p,sizeof(p),"Mii.bmp");if(ok)ok=commit(temp,p);
    std::strcpy(message_,ok?"Mii and photo saved to your SD card.":"Mii saved; the BMP photo could not be exported.");return true;
}
bool MiiStorage::captureWii(const uint8_t* data,size_t size,const MiiImportReport& report,const char* transfer){
    uint8_t normalized[74];
    if(!normalizeWiiMiiWireless(data,size,normalized))return false;
    std::strcpy(captureMessage_,"Could not save received Mii data to SD.");
    if(!mounted_ || !ensureDirectories()){std::strcpy(captureMessage_,"SD unavailable. Received data could not be saved.");return false;}
    char folder[400];path(folder,sizeof(folder),"received");if(!makeDir(folder))return false;
    unsigned index=1;char prefix[448],file[480];struct stat st{};
    for(;index<=999;++index){
        std::snprintf(prefix,sizeof(prefix),"%s/Mii-%03u",folder,index);bool used=false;
        for(const char* ext:{"mii","wireless.bin","txt"}){std::snprintf(file,sizeof(file),"%s.%s",prefix,ext);if(!stat(file,&st))used=true;}
        if(!used)break;
    }
    if(index>999){std::strcpy(captureMessage_,"Received Mii folder is full (999 captures).");return false;}
    std::snprintf(file,sizeof(file),"%s.mii",prefix);if(!writeFile(file,normalized,74))return false;
    std::snprintf(file,sizeof(file),"%s.wireless.bin",prefix);if(!writeFile(file,data,74))return false;
    std::snprintf(file,sizeof(file),"%s.txt",prefix);FILE* f=std::fopen(file,"wb");if(!f)return false;
    char result[96];miiImportMessage(report,result,sizeof(result));
    bool ok=std::fprintf(f,"Gartic Phone DS 0.7.12 Wii import capture\nBytes: 74\nValidation: %s\nTransfer: %s\n\nDecoded appearance (names and IDs remain in the binary exports):\n",result,transfer?transfer:"")>0;
    size_t count;auto* fields=miiFields(count);
    for(size_t i=0;i<count;++i){const auto& field=fields[i];ok=(std::fprintf(f,"%s: %u (range %u-%u)\n",field.name,unsigned(report.decoded.*(field.member)),unsigned(field.minimum),unsigned(field.maximum))>0)&&ok;}
    ok=(std::fclose(f)==0)&&ok;
    if(ok)std::snprintf(captureMessage_,sizeof(captureMessage_),"Saved received/Mii-%03u.mii and diagnostic files.",index);
    return ok;
}
int MiiStorage::scanImports(){
    count_=0;if(!mounted_ || !ensureDirectories()){std::strcpy(message_,"SD card unavailable. Use an installed copy on a flashcart.");return 0;}
    char p[400];path(p,sizeof(p),"import");DIR* d=opendir(p);if(!d){std::strcpy(message_,"Could not open the Mii import folder.");return 0;}
    while(auto* e=readdir(d)){
        const char* n=e->d_name;size_t len=std::strlen(n);if(!len || len>=sizeof(files_[0]) || !extension(n) || std::strchr(n,'/') || std::strchr(n,'\\'))continue;
        if(count_<MAX_IMPORTS)std::strcpy(files_[count_++],n);
    }closedir(d);
    for(int i=0;i<count_;++i)for(int j=i+1;j<count_;++j)if(std::strcmp(files_[i],files_[j])>0){char swap[128];std::strcpy(swap,files_[i]);std::strcpy(files_[i],files_[j]);std::strcpy(files_[j],swap);}
    std::strcpy(message_,count_?"Choose a Wii Mii file to preview.":"Put exported Wii Mii files in /data/gartic-phone-ds-public/import.");return count_;
}
bool MiiStorage::importFile(int index,Avatar& avatar){
    if(!mounted_ || index<0 || index>=count_)return false;
    char p[512];std::snprintf(p,sizeof(p),"%s/import/%s",root_,files_[index]);size_t n=0;
    MiiImportReport report;
    if(!readFile(p,buffer,77,n)){std::strcpy(message_,"Could not read a complete Wii Mii file.");return false;}
    if(!importWiiMii(buffer,n,avatar,&report)){miiImportMessage(report,message_,sizeof(message_));return false;}
    std::strcpy(message_,"Wii Mii imported. Check it, then tap Save.");return true;
}
}
#endif

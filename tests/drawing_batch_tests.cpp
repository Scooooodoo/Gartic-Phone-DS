#include "full_disk.hpp"
#include "drawing_storage.hpp"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
using namespace gp;namespace fs=std::filesystem;
namespace {
void picture(uint8_t* out,unsigned chain,unsigned frame){
    uint32_t seed=0x381329u+chain*571+frame*67;
    for(int i=0;i<IMAGE_BYTES;++i){seed=seed*1664525u+1013904223u;out[i]=(chain+frame)%2?uint8_t(seed>>24):uint8_t((chain*3+frame)*17);}
}
Archive* images(unsigned players,unsigned rounds){
    auto* archive=new Archive;EntryKind kinds[MAX_ROUNDS];for(auto& k:kinds)k=EntryKind::Image;archive->reset(players,rounds,kinds);
    auto packed=std::make_unique<uint8_t[]>(IMAGE_BYTES);
    for(unsigned f=0;f<rounds;++f)for(unsigned c=players;c-->0;){picture(packed.get(),c,f);assert(archive->storeImage(c,f,contributor(c,f,players),packed.get(),IMAGE_BYTES));}
    return archive;
}
void correct(const fs::path& path,unsigned chain,unsigned frame){
    std::ifstream file(path,std::ios::binary);std::vector<uint8_t> data{std::istreambuf_iterator<char>(file),{}};assert(data.size()==118+IMAGE_BYTES);
    auto packed=std::make_unique<uint8_t[]>(IMAGE_BYTES);picture(packed.get(),chain,frame);
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH/2;++x){const auto pixel=packed[y*(WIDTH/2)+x];assert(data[118+(HEIGHT-1-y)*(WIDTH/2)+x]==uint8_t((pixel<<4)|(pixel>>4)));}
}
unsigned files(const fs::path& root,const char* extension){unsigned count=0;for(const auto& e:fs::directory_iterator(root))if(e.path().extension()==extension)++count;return count;}
void maximumAndLifetime(){
    const fs::path root="build/batch-64-files";fs::remove_all(root);fs::create_directories(root);DrawingStorage save;save.setRoot(root.c_str());
    Archive* archive=images(8,8);assert(save.beginRound(archive,8,8) && save.drawingCount()==64 && archive->references_==2);
    assert(!save.beginRound(archive,8,8) && !save.begin());archive->release();assert(archive->references_==1);
    auto view=std::make_unique<View>();unsigned updates=0,last=0;
    while(save.busy()){
        assert(archive->view((updates/7)%8,(updates/11)%8,*view));save.advance(nullptr);
        assert(save.progress()>=last && save.progress()<=100);last=save.progress();++updates;
    }
    assert(updates==64*20 && save.savedCount()==64 && save.progress()==100 && !save.roundArchive_);
    assert(std::string(save.message())=="Saved all 64 drawings." && files(root,".bmp")==64 && !files(root,".tmp"));
    for(unsigned c=0;c<8;++c)for(unsigned f=0;f<8;++f){char name[32];std::snprintf(name,sizeof(name),"Drawing-%04u.bmp",c*8+f+1);correct(root/name,c,f);}
    std::puts("PASS full-round export: all 64 images, every pixel, chain/frame order independent of arrival order, raw/compressed images, changing decode scratch, bounded updates, monotonic progress, duplicate-request blocking and completion after Session archive release");
}
void errorsAndCancellation(){
    const fs::path root="build/batch-error-files";fs::remove_all(root);fs::create_directories(root);DrawingStorage save;auto* archive=images(2,2);
    assert(!save.beginRound(archive,2,2) && !save.busy() && archive->references_==1 && std::strstr(save.message(),"0/4"));
    save.setRoot(root.c_str());assert(save.beginRound(archive,2,2));for(unsigned i=0;i<20;++i)save.advance(nullptr);
    assert(save.savedCount()==1 && save.busy());fullDisk(save.file_);while(save.busy())save.advance(nullptr);
    assert(save.savedCount()==1 && std::strstr(save.message(),"Saved 1/4") && std::strstr(save.message(),"SD write") && archive->references_==1);
    correct(root/"Drawing-0001.bmp",0,0);assert(files(root,".bmp")==1 && !files(root,".tmp"));
    std::ofstream(root/"Drawing-0002.tmp")<<"old interrupted file";
    assert(save.beginRound(archive,2,2) && std::string(save.filename())=="Drawing-0003.bmp");save.advance(nullptr);save.cancel();
    assert(!save.busy() && archive->references_==1 && std::strstr(save.message(),"0/4") && !fs::exists(root/"Drawing-0003.tmp"));
    assert(files(root,".bmp")==1 && files(root,".tmp")==1);archive->entries_[0][1].imageIndex=255;
    assert(save.beginRound(archive,2,2));while(save.busy())save.advance(nullptr);
    assert(save.savedCount()==1 && std::strstr(save.message(),"Saved 1/4") && std::strstr(save.message(),"could not be read") && archive->references_==1);
    assert(!fs::exists(root/"Drawing-0004.tmp"));archive->release();
    std::puts("PASS batch export errors: unavailable SD, mid-round full disk and missing image report the exact saved count, completed files survive, temporary files are removed, existing files stay intact and cancellation releases archive ownership");
}
void mixedEntries(){
    const fs::path root="build/batch-mixed-files";fs::remove_all(root);fs::create_directories(root);DrawingStorage save;save.setRoot(root.c_str());
    auto* archive=new Archive;archive->reset(3);auto packed=std::make_unique<uint8_t[]>(IMAGE_BYTES);
    for(int c=0;c<3;++c)for(int f=0;f<3;++f){int author=contributor(c,f,3);if(f==1){picture(packed.get(),c,f);assert(archive->storeImage(c,f,author,packed.get(),IMAGE_BYTES));}else assert(archive->storeText(c,f,author,"Caption",7));}
    assert(save.beginRound(archive,3,3));while(save.busy())save.advance(nullptr);
    assert(save.savedCount()==3 && files(root,".bmp")==3);for(unsigned c=0;c<3;++c){char name[32];std::snprintf(name,sizeof(name),"Drawing-%04u.bmp",c+1);correct(root/name,c,1);}
    archive->release();auto* text=new Archive;EntryKind kinds[MAX_ROUNDS];for(auto& k:kinds)k=EntryKind::Text;text->reset(2,2,kinds);
    for(int c=0;c<2;++c)for(int f=0;f<2;++f)assert(text->storeText(c,f,contributor(c,f,2),"Text",4));
    assert(!save.beginRound(text,2,2) && !save.busy() && !save.drawingCount() && std::strstr(save.message(),"No drawings"));text->release();assert(files(root,".bmp")==3);
    std::puts("PASS normal-round export: every chain's image is saved once, captions are skipped and text-only rounds create no files");
}
}
int main(){maximumAndLifetime();errorsAndCancellation();mixedEntries();}

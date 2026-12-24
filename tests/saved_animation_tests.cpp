#include "drawing_storage.hpp"
#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
using namespace gp;namespace fs=std::filesystem;
namespace {
std::vector<uint8_t> read(const fs::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
void write(const fs::path& p,const std::vector<uint8_t>& data){std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),data.size());}
void pixels(uint8_t* out,unsigned chain,unsigned frame){
    uint32_t seed=0x183715u+chain*733+frame*29;
    for(int i=0;i<IMAGE_BYTES;++i){seed=seed*1664525u+1013904223u;out[i]=uint8_t(seed>>24);}
}
Archive* archive(unsigned players,unsigned frames){
    auto* a=new Archive;EntryKind kinds[MAX_ROUNDS];for(auto& k:kinds)k=EntryKind::Image;a->reset(players,frames,kinds);
    auto image=std::make_unique<uint8_t[]>(IMAGE_BYTES);
    for(unsigned f=frames;f-->0;)for(unsigned c=players;c-->0;){pixels(image.get(),c,f);assert(a->storeImage(c,f,contributor(c,f,players),image.get(),IMAGE_BYTES));}
    return a;
}
unsigned files(const fs::path& root,const char* extension){unsigned n=0;for(const auto& e:fs::directory_iterator(root))n+=e.path().extension()==extension;return n;}
void maximumAndReopen(){
    const fs::path root="build/saved-animation-maximum";fs::remove_all(root);fs::create_directories(root);
    DrawingStorage save;save.setRoot(root.c_str());auto* a=archive(8,8);
    assert(save.beginRound(a,8,8,400));a->release();unsigned updates=0;
    while(save.busy()){save.advance(nullptr);++updates;}
    assert(updates==64*20 && save.savedCount()==64 && save.progress()==100);
    assert(std::string(save.message())=="Saved 8 animations (64 frames)." && files(root,".bmp")==64 && files(root,".gpa")==8 && !files(root,".tmp"));
    auto expected=std::make_unique<uint8_t[]>(IMAGE_BYTES),loaded=std::make_unique<uint8_t[]>(IMAGE_BYTES);
    DrawingStorage fresh;fresh.setRoot(root.c_str());assert(fresh.browse(0,loaded.get()) && fresh.galleryCount()==8);
    for(unsigned chain=8;chain-->0;){
        assert(fresh.galleryAnimation() && fresh.galleryFrameCount()==8 && fresh.galleryFrameMs()==400 && fresh.galleryPosition()==8-chain);
        char name[32];std::snprintf(name,sizeof(name),"Animation-%04u.gpa",chain*8+1);assert(std::string(fresh.filename())==name);
        const auto record=read(root/name);assert(record.size()==32 && !std::memcmp(record.data(),"GPDSAN01",8) && record[10]==8);
        assert(read16(record.data()+8)==400 && read32(record.data()+28)==crc32(record.data(),28));
        for(unsigned frame=0;frame<8;++frame){
            assert(read16(record.data()+12+2*frame)==chain*8+frame+1);
            assert(fresh.showGalleryFrame(frame,loaded.get()));pixels(expected.get(),chain,frame);
            assert(!std::memcmp(expected.get(),loaded.get(),IMAGE_BYTES));
        }
        assert(!fresh.showGalleryFrame(8,loaded.get()));
        if(chain)assert(fresh.browse(1,loaded.get()));
    }
    assert(fresh.browse(1,loaded.get()) && fresh.galleryPosition()==8);
    assert(fresh.browse(-1,loaded.get()) && fresh.galleryPosition()==7);
    assert(fresh.browse(0,loaded.get()) && fresh.galleryPosition()==1);
    // Old BMPs still open normally alongside the grouped animations.
    write(root/"Drawing-0090.bmp",read(root/"Drawing-0001.bmp"));
    assert(fresh.browse(0,loaded.get()) && fresh.galleryCount()==9 && !fresh.galleryAnimation());
    assert(std::string(fresh.filename())=="Drawing-0090.bmp");assert(fresh.browse(1,loaded.get()) && fresh.galleryAnimation());
    std::puts("PASS saved animations: eight independent eight-frame sequences, exact pixels and frame order after a fresh reader, preserved 400 ms timing, all 64 standard BMPs retained, grouped gallery ordering, boundaries and old still compatibility");
}
void missingAndDamaged(){
    const fs::path root="build/saved-animation-errors";fs::remove_all(root);fs::create_directories(root);
    std::ofstream(root/"Drawing-0002.tmp")<<"older interrupted write";
    DrawingStorage save;save.setRoot(root.c_str());auto* a=archive(2,2);assert(save.beginRound(a,2,2,400));while(save.busy())save.advance(nullptr);a->release();
    auto record=read(root/"Animation-0001.gpa");assert(read16(record.data()+12)==1 && read16(record.data()+14)==3);
    auto loaded=std::make_unique<uint8_t[]>(IMAGE_BYTES);DrawingStorage fresh;fresh.setRoot(root.c_str());
    fs::remove(root/"Drawing-0003.bmp");assert(fresh.browse(0,loaded.get()) && fresh.galleryCount()==3);
    assert(fresh.browse(1,loaded.get()) && fresh.galleryAnimation() && fresh.galleryFrameCount()==2);
    assert(!fresh.showGalleryFrame(1,loaded.get()) && !fresh.galleryReady());
    assert(std::all_of(loaded.get(),loaded.get()+IMAGE_BYTES,[](uint8_t b){return !b;}));
    assert(fresh.showGalleryFrame(0,loaded.get()));
    // A missing old frame stays reserved; new saves cannot change that
    // sequence by recycling its old filename.
    assert(save.begin() && std::string(save.filename())=="Drawing-0006.bmp");save.cancel();
    for(unsigned variant=0;variant<7;++variant){
        auto bad=record;
        switch(variant){
        case 0:bad[0]^=1;break;
        case 1:bad[10]=MAX_ROUNDS+1;break;
        case 2:write16(bad.data()+8,0);break;
        case 3:write16(bad.data()+14,1);break;
        case 4:write16(bad.data()+16,7);break;
        case 5:write16(bad.data()+12,7);break;
        default:bad[11]=1;break;
        }
        write32(bad.data()+28,crc32(bad.data(),28));write(root/"Animation-0001.gpa",bad);
        assert(fresh.browse(0,loaded.get()) && fresh.galleryCount()==3);
        assert(!fresh.browse(1,loaded.get()) && fresh.galleryAnimation() && !fresh.galleryReady() && fresh.galleryFrameCount()==0);
        assert(std::all_of(loaded.get(),loaded.get()+IMAGE_BYTES,[](uint8_t b){return !b;}));
        assert(fresh.browse(1,loaded.get()) && !fresh.galleryAnimation());
    }
    for(unsigned n:{16u,33u}){auto bad=record;bad.resize(n);write(root/"Animation-0001.gpa",bad);assert(fresh.browse(0,loaded.get()));assert(!fresh.browse(1,loaded.get()));}
    write(root/"Animation-0001.gpa",record);record[28]^=1;write(root/"Animation-0001.gpa",record);
    assert(fresh.browse(0,loaded.get()));assert(!fresh.browse(1,loaded.get()));
    std::puts("PASS damaged saved animations: gaps and missing frames, no stale pixels, surviving stills remain browsable, missing IDs stay reserved, CRC/version/count/timing/duplicate/trailing-data validation and recovery to other saves");
}
void partialAndCollision(){
    const fs::path root="build/saved-animation-partial";fs::remove_all(root);fs::create_directories(root);
    DrawingStorage save;save.setRoot(root.c_str());auto* a=archive(2,2);
    assert(save.beginRound(a,2,2,400));for(unsigned i=0;i<41;++i)save.advance(nullptr);
    assert(save.savedCount()==2);save.cancel();assert(files(root,".bmp")==2 && files(root,".gpa")==1 && !files(root,".tmp") && a->references_==1);
    auto loaded=std::make_unique<uint8_t[]>(IMAGE_BYTES);DrawingStorage fresh;fresh.setRoot(root.c_str());assert(fresh.browse(0,loaded.get()) && fresh.galleryAnimation() && fresh.galleryCount()==1);
    assert(save.beginRound(a,2,2,400));std::vector<uint8_t> keep={'k','e','e','p'};write(root/"Animation-0003.gpa",keep);
    while(save.busy())save.advance(nullptr);
    assert(save.savedCount()==2 && std::strstr(save.message(),"animation") && a->references_==1);
    assert(read(root/"Animation-0003.gpa")==keep && !files(root,".tmp"));
    assert(files(root,".bmp")==4 && files(root,".gpa")==2);
    assert(!save.beginRound(a,2,2,1) && !save.busy());a->release();
    std::puts("PASS animation save lifecycle: cancellation keeps completed sequences and frames, releases the archive, removes partial temporary files, refuses invalid timing and preserves a conflicting existing sequence");
}
}
int main(){maximumAndReopen();missingAndDamaged();partialAndCollision();}

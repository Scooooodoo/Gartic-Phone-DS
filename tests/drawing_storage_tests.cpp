#include "drawing_storage.hpp"
#include "ui.hpp"
#include "full_disk.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
using namespace gp;
namespace fs=std::filesystem;
std::vector<uint8_t> bytes(const fs::path& path){std::ifstream f(path,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
void checkDrawing(const fs::path& path,const uint8_t* packed){
    auto data=bytes(path);assert(data.size()==118+IMAGE_BYTES && data[0]=='B' && data[1]=='M');
    assert(read32(data.data()+2)==data.size() && read32(data.data()+10)==118 && read32(data.data()+14)==40);
    assert(read32(data.data()+18)==WIDTH && read32(data.data()+22)==HEIGHT && read16(data.data()+26)==1 && read16(data.data()+28)==4 && read32(data.data()+30)==0);
    uint16_t colors[256];palette(colors);for(unsigned i=0;i<16;++i){auto c=colors[i+1];const auto* rgb=data.data()+54+4*i;assert(rgb[0]==((c>>10)&31)*255/31 && rgb[1]==((c>>5)&31)*255/31 && rgb[2]==(c&31)*255/31 && !rgb[3]);}
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x){uint8_t actual=data[118+(HEIGHT-1-y)*(WIDTH/2)+x/2];actual=uint8_t((actual>>(x%2?0:4))&15);uint8_t expected=uint8_t((packed[(y*WIDTH+x)/2]>>((x%2)*4))&15);assert(actual==expected);}
}
int main(){
    fs::path root="build/drawing-storage-tests";fs::remove_all(root);fs::create_directories(root);DrawingStorage store;
    assert(!store.begin() && std::strstr(store.message(),"unavailable"));store.setRoot(root.c_str());
    auto image=std::make_unique<uint8_t[]>(IMAGE_BYTES);for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;x+=2)image[y*(WIDTH/2)+x/2]=uint8_t(((x/7+y/5)%16)|(((x/11+y/3+1)%16)<<4));
    assert(store.begin() && store.busy() && !store.begin());unsigned ticks=0;while(store.busy()){unsigned before=store.progress();store.advance(image.get());assert(store.progress()-before<=5);++ticks;}assert(ticks==20 && store.progress()==100);
    auto first=bytes(root/"Drawing-0001.bmp");checkDrawing(root/"Drawing-0001.bmp",image.get());
    std::ofstream(root/"Drawing-0002.tmp")<<"older unfinished file";
    assert(store.begin() && std::string(store.filename())=="Drawing-0003.bmp");store.advance(image.get());store.cancel();assert(!fs::exists(root/"Drawing-0003.tmp") && !fs::exists(root/"Drawing-0003.bmp") && fs::exists(root/"Drawing-0002.tmp"));assert(bytes(root/"Drawing-0001.bmp")==first);
    assert(store.begin());std::ofstream(root/"Drawing-0003.bmp")<<"another existing drawing";while(store.busy())store.advance(image.get());assert(bytes(root/"Drawing-0003.bmp").size()==24 && std::strstr(store.message(),"Could not"));assert(!fs::exists(root/"Drawing-0003.tmp"));
    assert(store.begin());fullDisk(store.file_);while(store.busy())store.advance(image.get());assert(!fs::exists(root/"Drawing-0004.bmp") && !fs::exists(root/"Drawing-0004.tmp"));
    fs::path bad=root/"not-a-directory";std::ofstream(bad)<<"keep";store.setRoot(bad.c_str());assert(!store.begin() && bytes(bad).size()==4);
    store.setRoot(root.c_str());assert(store.begin());store.advance(nullptr);assert(!store.busy() && !fs::exists(root/"Drawing-0004.tmp"));
    std::puts("PASS drawing export: standard 256x160 BMP, all 40960 pixels and 16 palette colors, correct row/nibble order, bounded frame writes, numbered non-overwriting files, cancellation, existing-file conflict, full disk, invalid directory and missing SD");
}

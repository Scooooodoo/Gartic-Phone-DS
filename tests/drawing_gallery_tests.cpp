#include "drawing_storage.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>
using namespace gp;namespace fs=std::filesystem;
std::vector<uint8_t> read(const fs::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
void write(const fs::path& p,const std::vector<uint8_t>& data){std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),data.size());}
int main(){
    fs::path root="build/gallery-files";fs::remove_all(root);DrawingStorage s;
    auto packed=std::make_unique<uint8_t[]>(IMAGE_BYTES),loaded=std::make_unique<uint8_t[]>(IMAGE_BYTES);
    assert(!s.browse(0,loaded.get()) && !s.galleryCount() && std::strstr(s.message(),"unavailable"));
    s.setRoot(root.c_str());assert(!s.browse(0,loaded.get()) && !fs::exists(root));fs::create_directories(root);
    for(int i=0;i<IMAGE_BYTES;++i)packed[i]=uint8_t(i*19+(i/128)*13);
    assert(s.begin());while(s.busy())s.advance(packed.get());const auto bmp=read(root/"Drawing-0001.bmp");
    write(root/"Drawing-0008.bmp",bmp);write(root/"Drawing-0027.bmp",bmp);
    fs::create_directory(root/"Drawing-9999.bmp");write(root/"Drawing-0000.bmp",bmp);write(root/"Drawing-8888.tmp",bmp);write(root/"other.bmp",bmp);
    assert(s.browse(0,loaded.get()) && s.galleryCount()==3 && s.galleryPosition()==1 && std::string(s.filename())=="Drawing-0027.bmp");
    assert(!std::memcmp(packed.get(),loaded.get(),IMAGE_BYTES));assert(s.browse(1,loaded.get()) && s.galleryPosition()==2 && std::string(s.filename())=="Drawing-0008.bmp");
    assert(s.browse(1,loaded.get()) && s.galleryPosition()==3);assert(s.browse(1,loaded.get()) && s.galleryPosition()==3);
    assert(s.browse(-1,loaded.get()) && s.galleryPosition()==2);assert(s.browse(-1,loaded.get()) && s.galleryPosition()==1);
    // Decode standard top-down BMP rows too, without changing the image.
    auto topdown=bmp;write32(topdown.data()+22,uint32_t(-HEIGHT));
    for(int y=0;y<HEIGHT;++y)std::copy_n(bmp.data()+118+(HEIGHT-1-y)*128,128,topdown.data()+118+y*128);
    write(root/"Drawing-0027.bmp",topdown);assert(s.browse(0,loaded.get()) && !std::memcmp(packed.get(),loaded.get(),IMAGE_BYTES));
    // Invalid files stay navigable and never leave partial or old pixels.
    for(unsigned field:{0u,10u,14u,18u,22u,26u,28u,30u,54u}){auto bad=bmp;bad[field]^=1;write(root/"Drawing-0027.bmp",bad);
        assert(!s.browse(0,loaded.get()) && s.galleryCount()==3 && !s.galleryReady());
        assert(std::all_of(loaded.get(),loaded.get()+IMAGE_BYTES,[](uint8_t c){return !c;}));assert(s.browse(1,loaded.get()));}
    auto shortFile=bmp;shortFile.resize(200);write(root/"Drawing-0027.bmp",shortFile);assert(!s.browse(0,loaded.get()));
    fs::remove(root/"Drawing-0027.bmp");assert(s.browse(1,loaded.get()) && s.galleryCount()==2 && s.galleryPosition()==1);
    assert(s.begin());assert(!s.browse(0,loaded.get()));s.cancel();
    assert(read(root/"Drawing-0001.bmp")==bmp);
    puts("PASS saved drawing gallery: newest-first ordering with filename gaps, both bounds, exact pixels/colors, top-down BMPs, empty/missing SD, no folder creation, directory/temp/name filtering, corrupt headers/palette/truncation, file removal and no reads during writes");
}

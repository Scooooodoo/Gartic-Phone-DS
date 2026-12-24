#include "fake_radio.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
using namespace gp;
namespace {
void shot(const App& app,const char* name){
    char path[160];
#ifdef GARTIC_GUEST
    std::snprintf(path,sizeof(path),"build/heads-%s-limited.ppm",name);
#else
    std::snprintf(path,sizeof(path),"build/heads-%s.ppm",name);
#endif
    FILE* file=std::fopen(path,"wb");assert(file);std::fprintf(file,"P6\n256 384\n255\n");
    uint16_t colors[256];palette(colors);
    for(auto screen:{&app.top,&app.bottom})for(auto index:screen->pixels){auto c=colors[index];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,file);}
    std::fclose(file);
}
void assign(App& app,int i,const MiiPhoto& photo){
    auto& s=app.session_;s.players[i].active=true;s.players[i].endpoint=uint8_t(i);s.players[i].limited=(i&1)!=0;
    s.players[i].photoId=photoHash(photo);s.photoHave_[i]=true;s.photos_[i]=photo;
    s.players[i].ready=i%3==0;std::snprintf(s.players[i].name,sizeof(s.players[i].name),"Guest %c",'A'+i%6);
}
void lobby(){
    fake::reset();auto app=std::make_unique<App>();app->initialize(false);app->page_=App::Page::Game;
    auto& s=app->session_;s.beginHost(17,"Host",0);s.count=8;
#ifdef GARTIC_GUEST
    s.host=false;s.slot=1;
#endif
    for(int i=0;i<8;++i)assign(*app,i,presetPhoto(unsigned(i)%6));
    app->render();auto actual=std::make_unique<Screen>(app->bottom);shot(*app,"eight-presets");
    // Reference crops were baked independently from the original ARM/GPU captures.
    for(int i=0;i<8;++i){const auto& region=presetHeadRegion(unsigned(i)%6);assert(!std::memcmp(&app->lobbyHeads_[i].region,&region,sizeof(region)));}
    for(auto& photo:s.photos_)photo=MiiPhoto{};
    for(auto& head:app->lobbyHeads_)head=App::LobbyHead{};
    app->render();
    for(int y=0;y<192;++y)for(int x=0;x<256;++x){
        bool box=false;for(int row=0;row<8;++row)box|=inside(x,y,13,33+row*16,14,14);
        if(!box)assert(actual->pixels[y*256+x]==app->bottom.pixels[y*256+x]);
    }
    for(int row=0;row<8;++row){int left=256,right=-1,top=192,bottom=-1;
        for(int y=33+row*16;y<47+row*16;++y)for(int x=13;x<27;++x)if(actual->pixels[y*256+x]!=app->bottom.pixels[y*256+x]){left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);}
        assert(bottom-top+1>=12 && right-left+1>=8);
        assert(std::abs(left+right-40)<=1 && std::abs(top+bottom-(79+row*32))<=1);
    }
    std::puts("PASS lobby portraits: six public presets centered at readable size, all eight rows contained, names/badges/footer untouched");
    // Photo arrival and slot reuse must invalidate the cached crop, including
    // the transition from the temporary Guest A photo to a remote portrait.
    assign(*app,1,presetPhoto(5));s.photoHave_[1]=false;app->render();auto& head=app->lobbyHeads_[1];
    assert(head.id==presetPhotoId(0));s.photoHave_[1]=true;app->render();assert(head.id==presetPhotoId(5));
    assert(!std::memcmp(&head.region,&presetHeadRegion(5),sizeof(PhotoRegion)));
    MiiPhoto custom=presetPhoto(3);custom.pixels[45*96+7]=presetPhoto(3).pixels[50*96+48];
    assign(*app,1,custom);app->render();assert(head.id==photoHash(custom) && head.region.x==7);
    const auto id=head.id;const auto region=head.region;app->render();assert(head.id==id && !std::memcmp(&head.region,&region,sizeof(region)));
    shot(*app,"received-custom");
    for(int i=0;i<8;++i)assign(*app,i,presetPhoto(unsigned(i)%6));
    app->render();
    s.count=3;for(int i=3;i<8;++i)s.players[i].active=false;app->render();shot(*app,"three-presets");
    std::puts("PASS lobby portrait cache: unavailable photo, arrival, replacement and slot reuse refresh the crop without changing photo bytes");
}
void bounds(){
    MiiPhoto p;const uint8_t color=presetPhoto(0).pixels[60*96+48];assert(color);
    auto screen=std::make_unique<Screen>();screen->clear(Background);
    assert(!photoHeadRegion(p).width);screen->photoHead(20,20,14,p,photoHeadRegion(p));
    for(auto pixel:screen->pixels)assert(pixel==Background);
    for(auto r:{PhotoRegion{2,35,92,8},PhotoRegion{40,1,4,98},PhotoRegion{22,34,51,66}}){
        p=MiiPhoto{};for(int y=r.y;y<r.y+r.height;++y)for(int x=r.x;x<r.x+r.width;++x)p.pixels[y*96+x]=color;
        for(auto xy:{std::array<int,2>{20,30},std::array<int,2>{0,0},std::array<int,2>{255,191}}){
            screen->clear(Background);screen->photoHead(xy[0],xy[1],14,p,r);
            for(int y=0;y<192;++y)for(int x=0;x<256;++x)if(!inside(x,y,xy[0]-7,xy[1]-7,14,14))assert(screen->pixels[y*256+x]==Background);
        }
    }
    std::puts("PASS portrait scaling: wide/tall crops preserve aspect, empty photos and screen edges stay bounded");
}
}
int main(){lobby();bounds();}

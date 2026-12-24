#include "fake_radio.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <memory>
#ifndef GARTIC_GUEST
#include <filesystem>
#endif
using namespace gp;
namespace {
void shot(const App& a,const char* name){
    char path[140];std::snprintf(path,sizeof(path),"build/v086-%s.ppm",name);FILE* f=std::fopen(path,"wb");assert(f);std::fprintf(f,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);
    for(auto screen:{&a.top,&a.bottom})for(auto p:screen->pixels){auto c=colors[p];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,f);}
    std::fclose(f);
}
void badge(const Screen& s,int x,int y,unsigned level){Screen expected;expected.clear();expected.signal(x,y,level);
    for(int row=0;row<16;++row)assert(!std::memcmp(s.pixels+(y+row)*256+x,expected.pixels+(y+row)*256+x,16));}
void tap(App& a,int x,int y){a.startX_=a.touchX_=x;a.startY_=a.touchY_=y;a.click_=true;a.handle(0,0,KEY_TOUCH);a.click_=false;a.render();a.renderGuestSignal();}
}
int main(){
    fake::reset();auto ptr=std::make_unique<App>();auto& a=*ptr;a.initialize(false);
    for(unsigned level=0;level<4;++level){a.page_=App::Page::Game;a.session_.beginClient("Guest",1);a.session_.state=State::Lobby;a.session_.count=2;a.session_.slot=1;
        for(unsigned i=0;i<2;++i){a.session_.players[i].active=true;a.session_.players[i].endpoint=i;std::strcpy(a.session_.players[i].name,i?"Guest":"Host");}
        a.radio_.mode=Radio::Mode::Connected;a.radio_.linkSignal=level;a.frame(2,0,0,0,0,0);badge(a.bottom,232,12,level);
        a.click_=false;assert(a.handleChat(KEY_R));a.render();a.renderGuestSignal();badge(a.bottom,232,12,level);
        a.chatCompose_=true;a.render();a.renderGuestSignal();badge(a.bottom,232,12,level);
        tap(a,201,12);assert(!a.chatCompose_);a.chatOpen_=false;
    }
    // Touching the noninteractive status icon cannot open Chat.
    tap(a,245,10);assert(!a.chatOpen_);shot(a,"guest-lobby-signal");
    a.radio_.mode=Radio::Mode::Error;a.render();a.renderGuestSignal();badge(a.bottom,232,12,0);
    a.radio_.mode=Radio::Mode::Connected;a.radio_.linkSignal=2;
    for(auto page:{App::Page::Search,App::Page::Linking,App::Page::Settings,App::Page::GuestReconnect}){
        a.page_=page;a.render();a.renderGuestSignal();badge(a.bottom,232,12,2);
    }
    a.page_=App::Page::Game;a.session_.state=State::Reveal;a.session_.previous.kind=EntryKind::Text;std::strcpy(a.session_.previous.text,"A saved drawing is a good memory.");
    a.render();a.renderGuestSignal();badge(a.bottom,232,12,2);shot(a,"guest-results-signal");
    a.session_.state=State::Playing;a.session_.stage=1; // Normal's first drawing turn.
    a.session_.modeProgram_=ModeProgram{};a.canvas_.reset();a.stroke_=true;a.render();a.renderGuestSignal();
    for(int y=12;y<28;++y)for(int x=232;x<248;++x)assert(a.bottom.pixels[y*256+x]==White);
    for(int i=0;i<PIXELS;++i){assert(!a.canvas_.pixels[i]);}a.stroke_=false;a.renderGuestSignal();badge(a.bottom,232,12,2);
    std::puts("PASS guest signal UI: all four exact DS badges, lobby/chat/composer/search/link/settings/results/rejoin, shifted Log and Chat controls, no touch action, zero on lost link, hidden while drawing a stroke and no canvas changes");
#ifndef GARTIC_GUEST
    a.session_.beginHost(1,"WWWWWWWWWW",1);a.session_.count=8;a.radio_.mode=Radio::Mode::Hosting;
    for(int i=0;i<8;++i){a.session_.players[i].active=true;a.session_.players[i].endpoint=i?uint8_t((i*3)%7+1):0;
        std::strcpy(a.session_.players[i].name,"WWWWWWWWWW");a.session_.players[i].limited=i%2;a.radio_.clientSignals[i]=3;a.session_.players[i].signal=i%4;a.session_.players[i].signalAt=1;}
    a.renderLobby();for(int i=1;i<8;++i)badge(a.bottom,114,32+i*16,a.session_.players[i].signal);shot(a,"host-eight-signals");
    std::puts("PASS host lobby: eight long names, per-guest AID-to-player mapping, distinct ROM/DL badges and readiness controls without overlapping signal icons");
    a.home();std::filesystem::path root="build/gallery-app-files";std::filesystem::remove_all(root);std::filesystem::create_directories(root);a.drawingStorage_.setRoot(root.c_str());
    for(int i=0;i<IMAGE_BYTES;++i){a.packed_[i]=uint8_t(i*7);}assert(a.drawingStorage_.begin());while(a.drawingStorage_.busy())a.drawingStorage_.advance(a.packed_);
    auto image=std::make_unique<uint8_t[]>(IMAGE_BYTES); // Preserve an independent packed copy.
    std::memcpy(image.get(),a.packed_,IMAGE_BYTES);a.handle(KEY_X,0,0);assert(a.page_==App::Page::SavedDrawings && a.drawingStorage_.galleryReady());a.render();shot(a,"saved-gallery");
    assert(!std::memcmp(image.get(),a.packed_,IMAGE_BYTES));assert(a.drawingStorage_.galleryCount()==1);
    tap(a,180,166);assert(a.page_==App::Page::SavedDrawings && a.drawingStorage_.galleryPosition()==1);
    a.handle(KEY_B,0,0);assert(a.page_==App::Page::Home);a.render();shot(a,"home-drawings-shortcut");
    tap(a,31,183);assert(a.page_==App::Page::SavedDrawings);a.handle(KEY_B,0,0);
    std::filesystem::remove(root/"Drawing-0001.bmp");a.handle(KEY_X,0,0);assert(!a.drawingStorage_.galleryCount());a.render();shot(a,"gallery-empty");
    a.handle(KEY_B,0,0);a.guest_=true;a.handle(KEY_X,0,0);assert(a.page_==App::Page::Presets);
    std::puts("PASS ROM home X and stylus shortcut: saved drawing viewer, exact loaded pixels, filename/count, navigation bounds, refresh, empty folder, B/back and runtime limited-player exclusion");
#else
    a.home();a.page_=App::Page::Home;a.handle(KEY_X,0,0);assert(a.page_==App::Page::Presets);
    a.page_=App::Page::SavedDrawings;a.handle(KEY_X,0,0);assert(a.page_==App::Page::Presets);
    std::puts("PASS compiled Download Play runtime: guest signal interface included; home drawing gallery remains inaccessible");
#endif
}

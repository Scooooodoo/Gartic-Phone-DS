#include "fake_radio.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
using namespace gp;
namespace {
struct Group {
    std::array<std::unique_ptr<App>,3> apps;
    uint32_t now=1;
    Group(){fake::reset();fake::enableDownloads();for(auto& app:apps){app=std::make_unique<App>();app->initialize(false);}}
    void step(int who=-1,uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0){now+=17;fake::deliver(now);for(int i=0;i<3;++i)apps[i]->frame(now,i==who?down:0,i==who?held:0,i==who?up:0,x,y);}
    void key(int who,uint32_t value){step(who,value);}
    void tap(int who,int x,int y){step(who,KEY_TOUCH,KEY_TOUCH,0,x,y);step(who,0,0,KEY_TOUCH,x,y);}
    template<class P>void until(P done,int limit=12000){while(limit--){if(done())return;step();}for(int i=0;i<3;++i)std::fprintf(stderr,"console%d page%d state%d error=%s\n",i,int(apps[i]->page_),int(apps[i]->session_.state),apps[i]->session_.error);assert(false);}
    void joinROM(){tap(2,128,40);tap(2,128,64);tap(2,128,118);tap(2,128,32);}
    bool lobby(){for(auto& app:apps)if(app->session_.state!=State::Lobby)return false;return apps[0]->session_.count==3;}
    void ready(){for(int i=1;i<3;++i)if(!apps[i]->session_.players[apps[i]->session_.slot].ready)tap(i,i==1?128:189,175);until([&]{return apps[0]->session_.canStart();});}
    void shot(int who,const char* name){char path[140];std::snprintf(path,sizeof(path),"build/reconnect-%s.ppm",name);FILE* file=std::fopen(path,"wb");assert(file);std::fprintf(file,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);for(auto screen:{&apps[who]->top,&apps[who]->bottom})for(auto p:screen->pixels){auto c=colors[p];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,file);}std::fclose(file);}
};
void lifecycle(){
    Group game;game.tap(0,128,40);game.tap(0,128,130);game.tap(0,128,116);
    uint32_t nonce=fake::downloadNonce();assert(nonce);
    GuestBoot boot;boot.valid=true;boot.build=DOWNLOAD_BUILD;boot.nonce=nonce;boot.channel=1;boot.mac[0]=2;boot.mac[5]=1;
    game.apps[1]->initialize(true,&boot);game.key(1,KEY_START);game.tap(1,200,175);
    fake::completeDownload(1);game.until([&]{return game.apps[0]->session_.count==2 && game.apps[1]->session_.state==State::Lobby;});
    game.joinROM();game.until([&]{return game.lobby();});game.ready();
    auto& host=*game.apps[0];auto& guest=*game.apps[1];auto& rom=*game.apps[2];
    assert(host.session_.players[guest.session_.slot].limited && !host.session_.players[rom.session_.slot].limited);
    game.shot(0,"mixed-lobby");
    auto original=guest.photo_;auto name=std::string(guest.name_);
    game.key(1,KEY_B);game.until([&]{return guest.page_==App::Page::GuestReconnect && host.session_.count==2;});game.shot(1,"guest-rejoin");
    assert(!std::memcmp(original.pixels,guest.photo_.pixels,MII_PHOTO_PIXELS) && name==guest.name_);
    fake::failScans(1);game.key(1,KEY_A);game.until([&]{return game.lobby();});game.ready();
    for(unsigned cycle=0;cycle<4;++cycle){
        game.key(0,KEY_B);game.until([&]{return host.page_==App::Page::Home && guest.page_==App::Page::GuestReconnect && rom.session_.state==State::Error;});
        assert(host.downloadNonce_==nonce && host.downloadRoomAvailable_);game.key(2,KEY_A);
        game.tap(0,128,40);game.tap(0,128,130);assert(host.page_==App::Page::DownloadSetup);game.shot(0,"host-reopen");
        game.tap(0,128,141);game.key(1,KEY_A);game.joinROM();game.until([&]{return game.lobby();});game.ready();
        assert(host.downloadNonce_==nonce && !host.waitingForDownloadedGuests() && fake::downloadAttempts()==1);
        assert(host.session_.players[guest.session_.slot].limited && !host.session_.players[rom.session_.slot].limited);
    }
    game.shot(0,"mixed-after-four-rehosts");
    std::puts("PASS actual App: downloaded guest leaves/rejoins with saved name/photo, a scan retry, ROM joins the Download Play room, four host close/reopen cycles and no extra download");
}
}
int main(){lifecycle();}

#include "fake_radio.hpp"
#include <array>
#include <memory>
#include <cassert>
#include <cstdio>
using namespace gp;
struct Room {
    std::array<std::unique_ptr<App>,3> a;uint32_t now=1;
    Room(){fake::reset();for(unsigned i=0;i<3;++i){a[i]=std::make_unique<App>();a[i]->initialize(i==2);std::snprintf(a[i]->name_,11,"%s",i==0?"Host":i==1?"ROM guest":"DL guest");}
        a[0]->startHost(true);step();
        for(int i=1;i<3;++i){a[i]->guestProfileReady_=true;a[i]->startScan(true);assert(a[i]->radio_.connect(0,now));a[i]->page_=App::Page::Linking;if(i==2){a[i]->guestBoot_.valid=true;a[i]->guestBoot_.nonce=0x591ac127;}}
    }
    void step(){now+=17;fake::deliver(now);for(auto& p:a)p->frame(now,0,0,0,0,0);}
    template<class P>void until(P done){for(int i=0;i<5000;++i){if(done())return;step();}assert(false && "Signal App scenario timed out");}
};
void badge(const Screen& s,int x,int y,unsigned level){Screen expected;expected.clear();expected.signal(x,y,level);for(int row=0;row<16;++row)assert(!std::memcmp(s.pixels+(y+row)*256+x,expected.pixels+(y+row)*256+x,16));}
void shot(const App& a,const char* name){char path[120];std::snprintf(path,sizeof(path),"build/v088-%s.ppm",name);auto* f=std::fopen(path,"wb");assert(f);std::fprintf(f,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);
 for(auto screen:{&a.top,&a.bottom}){for(auto p:screen->pixels){auto c=colors[p];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,f);}}
 std::fclose(f);}
int main(){
 Room r;auto& h=*r.a[0];
 for(unsigned i=1;i<3;++i){h.radio_.clientSignals[i]=3;r.a[i]->radio_.linkSignal=i;}
 r.until([&]{return h.session_.count==3 && h.session_.playerSignalLevel(1)==1 && h.session_.playerSignalLevel(2)==2;});
 assert(!h.session_.players[1].limited && h.session_.players[2].limited);
 for(int i=1;i<3;++i){badge(h.bottom,114,32+i*16,i);badge(r.a[i]->bottom,232,12,i);}
 shot(h,"host-matched");shot(*r.a[1],"rom-guest-matched");shot(*r.a[2],"dl-guest-matched");
 std::puts("PASS actual App signal source: host receives ROM guest one bar and Download Play guest two bars despite its own three-bar receive readings; both rendered icons match each guest pixel for pixel");
 for(unsigned value=0;value<4;++value){r.a[1]->radio_.linkSignal=value;r.a[2]->radio_.linkSignal=3-value;
  r.until([&]{return h.session_.players[1].signal==value && h.session_.players[2].signal==3-value;});
  for(int i=1;i<3;++i){badge(h.bottom,114,32+i*16,i==1?value:3-value);badge(r.a[i]->bottom,232,12,i==1?value:3-value);}
 }
 assert(r.a[1]->handleChat(KEY_R));r.a[1]->chatCompose_=true;r.a[1]->radio_.linkSignal=1;
 r.until([&]{return h.session_.playerSignalLevel(1)==1;});badge(r.a[1]->bottom,232,12,1);badge(h.bottom,114,48,1);
 r.a[2]->home();r.step();assert(!h.session_.playerSignalLevel(2));badge(h.bottom,114,64,0);
 std::puts("PASS actual App live updates: all levels in both directions, idle refresh, chat/composer remain live and disconnect clears the host's icon immediately");
}

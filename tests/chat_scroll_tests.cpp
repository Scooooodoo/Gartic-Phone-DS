#include "fake_radio.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
using namespace gp;
namespace {
void shot(const App& a,const char* name){
    char path[140];std::snprintf(path,sizeof(path),"build/scroll-%s.ppm",name);FILE* f=std::fopen(path,"wb");assert(f);std::fprintf(f,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);
    for(auto screen:{&a.top,&a.bottom})for(auto p:screen->pixels){auto c=colors[p];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,f);}
    std::fclose(f);
}
void touch(App& a,uint32_t down,uint32_t held,uint32_t up,int x,int y){
    a.touchX_=x;a.touchY_=y;if(down&KEY_TOUCH){a.startX_=x;a.startY_=y;}a.click_=up&KEY_TOUCH;
    assert(a.handleChat(down,held,up));a.renderChat();a.click_=false;
}
}
int main(){
    fake::reset();auto app=std::make_unique<App>();auto& a=*app;a.initialize(false);auto& s=a.session_;
    s.beginClient("You",1);s.state=State::Lobby;s.slot=1;s.count=2;a.page_=App::Page::Game;a.now_=2;
    for(unsigned i=0;i<16;++i){char text[97];std::snprintf(text,sizeof(text),i%3?"Message %u: the log follows the stylus as you drag.":"Message %u",i);
        assert(s.appendChat(i+1,i%2?s.chatIdentity_:0,presetPhotoId(i%2),uint16_t(i+1),i%2?"You":"Guest",text));}
    a.updateChat();assert(a.handleChat(KEY_R));a.renderChat();assert(a.chatMaxScroll()>300 && !a.chatScroll_);
    unsigned sent=0,received=0;for(auto c:a.bottom.pixels){sent+=c==ChatSent;received+=c==ChatReceived;}assert(sent>100 && received>100);
    uint16_t pal[256];palette(pal);auto blue=pal[ChatSent],gray=pal[ChatReceived];assert(((blue>>10)&31)>(blue&31)+12);
    assert(std::abs(int(gray&31)-int((gray>>5)&31))<=1 && std::abs(int(gray&31)-int((gray>>10)&31))<=1);
    auto before=std::make_unique<Screen>(a.bottom);shot(a,"latest");
    touch(a,KEY_TOUCH,KEY_TOUCH,0,120,65);touch(a,0,KEY_TOUCH,0,120,94);assert(a.chatScroll_==29);
    touch(a,0,0,KEY_TOUCH,120,94);assert(!a.chatDragging_ && !a.chatCompose_);assert(!std::memcmp(before->pixels,a.bottom.pixels,36*256));
    for(int y=152;y<158;++y)assert(!std::memcmp(before->pixels+y*256,a.bottom.pixels+y*256,256));
    shot(a,"dragged");
    const int viewport=115,thumb=std::max(18,viewport*viewport/a.chatHeight_),maximum=a.chatMaxScroll();
    int thumbY=36+(maximum-a.chatScroll_)*(viewport-thumb)/maximum;
    touch(a,KEY_TOUCH,KEY_TOUCH,0,248,thumbY+2);touch(a,0,KEY_TOUCH,0,248,-30);touch(a,0,0,KEY_TOUCH,248,-30);assert(a.chatScroll_==a.chatMaxScroll());shot(a,"oldest");
    touch(a,KEY_TOUCH,KEY_TOUCH,0,248,38);touch(a,0,KEY_TOUCH,0,248,210);touch(a,0,0,KEY_TOUCH,248,210);assert(a.chatScroll_==0 && !a.chatCompose_);
    touch(a,KEY_TOUCH,KEY_TOUCH,0,248,38);touch(a,0,0,KEY_TOUCH,248,38);assert(a.chatScroll_>0);a.chatScroll_=35;a.renderChat();*before=a.bottom;
    assert(s.appendChat(17,0,presetPhotoId(0),17,"Guest","A new message arrived."));a.updateChat();a.renderChat();
    for(int y=36;y<151;++y)assert(!std::memcmp(before->pixels+y*256,a.bottom.pixels+y*256,240));
    a.chatScroll_=a.chatMaxScroll();assert(s.appendChat(18,0,presetPhotoId(0),18,"Guest","Oldest history replacement remains bounded."));a.updateChat();assert(a.chatScroll_==a.chatMaxScroll());
    touch(a,KEY_TOUCH,KEY_TOUCH,0,120,45);touch(a,0,KEY_TOUCH,0,180,175);touch(a,0,0,KEY_TOUCH,180,175);assert(!a.chatCompose_);
    a.handleChat(KEY_R);s.beginClient("You",20);s.state=State::Lobby;a.updateChat();a.handleChat(KEY_R);a.renderChat();assert(a.chatHeight_==0 && a.chatMaxScroll()==0 && a.chatScroll_==0);
    touch(a,KEY_TOUCH,KEY_TOUCH,0,248,60);touch(a,0,KEY_TOUCH,0,248,140);touch(a,0,0,KEY_TOUCH,248,140);assert(!a.chatScroll_);
    std::puts("PASS chat pixel scrolling: stylus drag, scrollbar thumb/track, both bounds, partial bubble clipping, new-message anchoring, history eviction, empty history, release over controls and actual blue/gray palette");
    for(unsigned words=0;words<2;++words){
        s.beginClient("You",30);s.state=State::Lobby;s.slot=1;s.count=2;
        a.chatOpen_=false;a.chatSeen_=a.chatLayoutSerial_=0;a.chatLayoutCount_=0;a.chatHeight_=a.chatScroll_=0;
        std::string message;if(words){for(int i=0;i<10;++i)message+="WWWWWWWW ";message+="WWWWWW";}else message.assign(CHAT_LIMIT,'W');
        assert(message.size()==CHAT_LIMIT && Screen::measure("W")==11);
        assert(s.appendChat(1,0,presetPhotoId(0),1,"Guest",message.c_str()));a.updateChat();a.handleChat(KEY_R);a.renderChat();
        assert(a.chatHeight_==20+(words?10:7)*14);
        auto expected=std::make_unique<Screen>();expected->clear(Panel);expected->label(36,135,words?"WWWWWWWW WWWWWW":"WWWWWW",TextStyle::Small);
        for(int y=135;y<147;++y)for(int x=36;x<(words?194:102);++x)assert((a.bottom.pixels[y*256+x]==Ink)==(expected->pixels[y*256+x]==Ink));
        if(words){a.chatScroll_=a.chatMaxScroll();a.renderChat();expected->clear(Panel);expected->label(36,54,"WWWWWWWW",TextStyle::Small);
            for(int y=54;y<66;++y)for(int x=36;x<124;++x)assert((a.bottom.pixels[y*256+x]==Ink)==(expected->pixels[y*256+x]==Ink));
            shot(a,"maximum-message");}
    }
    std::puts("PASS maximum chat text: all 96 wide characters retained, ten word-wrapped lines, first/last lines readable at both scroll bounds with the larger font");
}

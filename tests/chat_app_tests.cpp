#include "fake_radio.hpp"
#include "keyboard.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
using namespace gp;
namespace {
struct Group {
    std::array<std::unique_ptr<App>,3> apps;uint32_t now=1;
    Group(){fake::reset();fake::enableDownloads();for(auto& a:apps){a=std::make_unique<App>();a->initialize(false);}}
    void step(int who=-1,uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0){now+=17;fake::deliver(now);for(int i=0;i<3;++i)apps[i]->frame(now,i==who?down:0,i==who?held:0,i==who?up:0,x,y);}
    void key(int who,uint32_t key){step(who,key);}
    void tap(int who,int x,int y){step(who,KEY_TOUCH,KEY_TOUCH,0,x,y);step(who,0,0,KEY_TOUCH,x,y);}
    void react(int who,uint32_t message,unsigned reaction){
        auto& a=*apps[who];if(!a.chatOpen_)key(who,KEY_R);
        const int y=std::max(40,a.chatMessageTop(message)+(hasReactions(*a.session_.chatById(message))?22:0)+8);
        step(who,KEY_TOUCH,KEY_TOUCH,0,100,y);
        for(unsigned i=0;i<32;++i)step(who,0,KEY_TOUCH,0,100,y);
        assert(a.chatReactionId_==message && !a.chatDragging_);
        step(who,0,0,KEY_TOUCH,100,y);assert(a.chatReactionId_==message);
        tap(who,48+int(reaction)*40,a.chatReactionY_+18);assert(!a.chatReactionId_ && !a.chatCompose_);
    }
    template<class P>void until(P done,int limit=15000){while(limit--){if(done())return;step();}for(auto& a:apps)std::fprintf(stderr,"page=%u state=%u chat=%u open=%d unread=%u ready=%d\n",unsigned(a->page_),unsigned(a->session_.state),a->session_.chatSerial(),a->chatOpen_,a->chatUnread_,a->session_.canStart());assert(false && "Chat App scenario timed out");}
    void character(int who,char c){auto& a=*apps[who];bool upper=c>='A'&&c<='Z';char value=upper?char(c-'A'+'a'):c;Key keys[KEYBOARD_MAX_KEYS];int found=-1,count=keyboardKeys(keys,a.symbols_);
        for(int i=0;i<count;++i)if(keys[i].action==KeyAction::Character && keys[i].value==value)found=i;
        if(found<0){key(who,KEY_X);count=keyboardKeys(keys,a.symbols_);for(int i=0;i<count;++i)if(keys[i].action==KeyAction::Character && keys[i].value==value)found=i;}
        assert(found>=0);if(a.shifted_!=upper)key(who,KEY_L);auto k=keys[found];tap(who,k.x+k.w/2,k.y+k.h/2);
    }
    void say(int who,const char* text){if(!apps[who]->chatOpen_)key(who,KEY_R);tap(who,175,172);for(auto c=text;*c;++c)character(who,*c);assert(!std::strcmp(apps[who]->chatDraft_,text));key(who,KEY_START);assert(!apps[who]->chatCompose_);}
    void shot(int who,const char* name){char path[160];std::snprintf(path,sizeof(path),"build/chat-%s.ppm",name);FILE* file=std::fopen(path,"wb");assert(file);std::fprintf(file,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);for(auto screen:{&apps[who]->top,&apps[who]->bottom})for(auto pixel:screen->pixels){auto c=colors[pixel];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,file);}std::fclose(file);}
};
void room(){
    Group game;game.tap(0,128,40);game.tap(0,128,130);game.tap(0,128,116);
    GuestBoot boot;boot.valid=true;boot.build=DOWNLOAD_BUILD;boot.nonce=fake::downloadNonce();boot.channel=1;boot.mac[0]=2;boot.mac[5]=1;
    game.apps[1]->initialize(true,&boot);game.key(1,KEY_START);game.tap(1,200,175);fake::completeDownload(1);
    game.until([&]{return game.apps[0]->session_.count==2 && game.apps[1]->session_.state==State::Lobby;});
    game.tap(2,128,40);game.tap(2,128,64);game.tap(2,128,118);game.tap(2,128,32);
    game.until([&]{return game.apps[0]->session_.count==3 && game.apps[2]->session_.state==State::Lobby;});
    auto& host=*game.apps[0];auto& guest=*game.apps[1];
    game.say(1,"Hi! Ready for round #1?");game.until([&]{return host.chatUnread_==1 && host.chatToast_;});game.shot(0,"lobby-toast");
    auto toast=host.chatToast_;game.tap(0,100,40);assert(host.chatOpen_ && !host.chatUnread_ && !host.chatToast_);assert(host.session_.chatMessage(0)->id==toast);
    game.say(0,"Yes! Let's draw :)");game.until([&]{return guest.session_.chatCount()==2;});game.shot(0,"lobby-log");game.shot(1,"guest-log");
    assert(host.session_.ownChat(*host.session_.chatMessage(1)) && guest.session_.ownChat(*guest.session_.chatMessage(0)));
    game.until([&]{for(auto& a:game.apps)if(a->session_.chatCount()!=2)return false;return true;});
    game.react(1,2,1);game.until([&]{for(auto& a:game.apps)if(a->session_.reactionSending() || reactionCount(*a->session_.chatById(2),ChatReaction::ThumbsUp)!=1)return false;return true;});
    game.react(0,2,0);game.react(2,2,3);
    game.until([&]{for(auto& a:game.apps){const auto& m=*a->session_.chatById(2);if(a->session_.reactionSending() || reactionCount(m,ChatReaction::Heart)!=1 || reactionCount(m,ChatReaction::Haha)!=1)return false;}return true;});
    game.shot(0,"reactions");game.shot(1,"guest-reactions");
    game.react(1,2,4);game.until([&]{for(auto& a:game.apps)if(a->session_.reactionSending() || reactionCount(*a->session_.chatById(2),ChatReaction::MiddleFinger)!=1)return false;return true;});
    assert(guest.session_.ownReaction(*guest.session_.chatById(2))==ChatReaction::MiddleFinger);
    game.shot(0,"middle-finger");game.shot(1,"guest-middle-finger");
    game.react(1,2,4);game.until([&]{return !guest.session_.reactionSending() && !reactionCount(*host.session_.chatById(2),ChatReaction::MiddleFinger);});
    game.react(1,2,1);game.until([&]{return !guest.session_.reactionSending() && reactionCount(*host.session_.chatById(2),ChatReaction::ThumbsUp)==1;});
    game.react(1,2,1);game.until([&]{return !guest.session_.reactionSending() && !reactionCount(*host.session_.chatById(2),ChatReaction::ThumbsUp);});
    assert(!host.chatUnread_ && host.session_.chatSerial()==2);
    game.tap(0,175,172);for(auto c="Draft 123!";*c;++c)game.character(0,*c);game.shot(0,"composer");
    game.key(0,KEY_SELECT);assert(!host.chatCompose_ && host.chatOpen_);game.tap(0,175,172);assert(!std::strcmp(host.chatDraft_,"Draft 123!"));
    game.key(0,KEY_START);game.key(0,KEY_R);assert(!host.chatOpen_);
    for(unsigned i=0;i<20;++i){char text[30];std::snprintf(text,sizeof(text),"Message number %u",i);assert(host.session_.sendChat(text));}
    game.until([&]{return guest.session_.chatSerial()==23;});game.key(1,KEY_UP);assert(guest.chatScroll_==35);
    auto viewport=[&]{std::vector<uint8_t> view;for(int y=36;y<151;++y)for(int x=0;x<240;++x)view.push_back(guest.bottom.pixels[y*256+x]);return view;};
    const auto beforeMessage=viewport();
    assert(host.session_.sendChat("Scroll position stays put."));game.until([&]{return guest.session_.chatSerial()==24;});
    const int anchored=guest.chatScroll_;assert(anchored>35 && viewport()==beforeMessage);
    game.key(1,KEY_DOWN);assert(guest.chatScroll_==anchored-35);game.tap(1,30,172);assert(guest.chatScroll_==anchored);game.tap(1,81,172);assert(guest.chatScroll_==anchored-35);
    game.key(1,KEY_R);game.say(2,"A long preview: WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW");game.until([&]{return host.chatUnread_==1;});game.shot(0,"long-toast");
    for(unsigned i=0;i<210;++i)game.step();
    assert(game.now-host.chatToastAt_>=3500);game.shot(0,"toast-expired");
    game.tap(1,128,175);game.key(2,KEY_R);game.tap(2,189,175);game.until([&]{return host.session_.canStart();});
    game.tap(0,189,175);game.tap(0,128,91);game.until([&]{return host.session_.state==State::SelectingMode;});assert(host.session_.chooseMode(GameMode::Masterpiece));
    game.until([&]{for(auto& a:game.apps)if(a->session_.state!=State::Playing)return false;return true;});
    for(auto& a:game.apps)assert(!a->chatOpen_ && !a->chatCompose_);
    bool sent[3]{};game.until([&]{bool done=true;for(unsigned i=0;i<3;++i)if(!sent[i]){PackedImage image{};image[0]=uint8_t(i);sent[i]=game.apps[i]->session_.submitImage(image);done&=sent[i];}return done;});
    game.until([&]{for(auto& a:game.apps)if(a->session_.state!=State::Reveal)return false;return host.session_.canNavigate();});
    game.say(1,"That drawing is great!");game.until([&]{return host.chatUnread_==2;});game.shot(0,"results-toast");
    game.tap(0,218,12);assert(host.chatOpen_);game.say(0,"Thanks! Next picture?");game.until([&]{return guest.session_.chatSerial()==27;});game.shot(0,"results-log");
    game.key(0,KEY_B);assert(!host.chatOpen_);game.key(0,KEY_RIGHT);game.until([&]{return host.session_.canNavigate() && guest.session_.chain==host.session_.chain;});assert(guest.chatOpen_);
    game.key(0,KEY_START);game.until([&]{return host.session_.state==State::Lobby && guest.session_.state==State::Lobby;});assert(host.session_.chatCount()==16);
    std::puts("PASS actual App mixed room: touch keyboard/digits/symbols, incoming Mii notification, tap-to-open, unread count/expiry, bubble ownership, scroll preservation, draft back/cancel, phase closing and chat during results navigation");
}
}
int main(){room();}

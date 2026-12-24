#include "fake_radio.hpp"
#include <array>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>
using namespace gp;
namespace fs=std::filesystem;
namespace {
struct Room {
    std::array<std::unique_ptr<App>,3> apps;uint32_t now=1;
    Room(){
        fake::reset();fake::enableDownloads();for(auto& a:apps){a=std::make_unique<App>();a->initialize(false);}
        tap(0,128,40);tap(0,128,130);tap(0,128,116);fake::completeDownload(1);
        until([&]{return fake::hasSession(0);});tap(1,128,40);tap(1,128,64);tap(1,128,118);tap(1,128,32);
        GuestBoot boot;boot.valid=true;boot.build=DOWNLOAD_BUILD;boot.nonce=fake::downloadNonce();boot.mac[0]=2;boot.mac[5]=1;boot.channel=1;
        apps[2]->initialize(true,&boot);key(2,KEY_START);tap(2,200,175);until([&]{return all(State::Lobby) && apps[0]->session_.count==3;});
        tap(1,189,175);tap(2,128,175);until([&]{return apps[0]->session_.canStart();});
    }
    void step(int who=-1,uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0){now+=17;fake::deliver(now);for(int i=0;i<3;++i)apps[i]->frame(now,i==who?down:0,i==who?held:0,i==who?up:0,x,y);}
    void key(int who,uint32_t key){step(who,key);}
    void tap(int who,int x,int y){step(who,KEY_TOUCH,KEY_TOUCH,0,x,y);step(who,0,0,KEY_TOUCH,x,y);}
    template<class P>void until(P done,int limit=15000){while(limit--){if(done())return;step();}assert(false && "Export App scenario timed out");}
    bool all(State state){for(auto& a:apps)if(a->session_.state!=state)return false;return true;}
    void choose(GameMode mode){key(0,KEY_START);tap(0,128,92);until([&]{return all(State::SelectingMode);});auto& s=apps[0]->session_;assert(s.chooseMode(mode));until([&]{return all(State::Playing);});}
    void finishImages(){
        const unsigned rounds=apps[0]->session_.rounds();
        for(unsigned turn=0;turn<rounds;++turn){bool sent[3]{};until([&]{bool done=true;for(unsigned i=0;i<3;++i)if(!sent[i]){PackedImage image;for(unsigned j=0;j<IMAGE_BYTES;++j)image[j]=uint8_t(((j/67+turn+i)%16)|(((j/31+turn*3+i)%16)<<4));sent[i]=apps[i]->session_.taskKind()==EntryKind::Image?apps[i]->session_.submitImage(image):apps[i]->session_.submitText("A round caption");done&=sent[i];}return done;});if(turn+1<rounds)until([&]{return all(State::Playing) && apps[0]->session_.stage==turn+1;});}
        until([&]{return all(State::Reveal) && apps[0]->session_.canNavigate();});step();
    }
    void shot(int who,const char* name){char path[140];std::snprintf(path,sizeof(path),"build/export-%s.ppm",name);FILE* f=std::fopen(path,"wb");assert(f);std::fprintf(f,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);
        for(auto screen:{&apps[who]->top,&apps[who]->bottom})for(auto pixel:screen->pixels){auto c=colors[pixel];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,f);}
        std::fclose(f);
    }
};
void correct(const fs::path& path,const uint8_t* expected){
    std::ifstream f(path,std::ios::binary);std::vector<uint8_t> data{std::istreambuf_iterator<char>(f),{}};assert(data.size()==118+IMAGE_BYTES);
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH/2;++x){uint8_t b=expected[y*(WIDTH/2)+x];assert(data[118+(HEIGHT-1-y)*(WIDTH/2)+x]==uint8_t((b<<4)|(b>>4)));}
}
std::vector<std::vector<uint8_t>> pictures(const Session& session){
    std::vector<std::vector<uint8_t>> expected;
    for(unsigned c=0;c<session.count;++c)for(unsigned f=0;f<session.rounds();++f){const auto& e=session.archive()->entry(c,f);if(e.kind!=EntryKind::Image)continue;
        const uint8_t* pixels=session.archive()->imageData(e.imageIndex);assert(pixels);expected.emplace_back(pixels,pixels+IMAGE_BYTES);}
    return expected;
}
void complete(const fs::path& path,const std::vector<std::vector<uint8_t>>& expected,unsigned animations=0){
    unsigned count=0,sequences=0;for(const auto& e:fs::directory_iterator(path)){
        if(e.path().extension()==".gpa"){++sequences;continue;}
        assert(e.path().extension()==".bmp");++count;
    }assert(count==expected.size() && sequences==animations);
    for(unsigned i=0;i<count;++i){char name[32];std::snprintf(name,sizeof(name),"Drawing-%04u.bmp",i+1);correct(path/name,expected[i].data());}
}
void mixedSave(){
    Room game;game.choose(GameMode::Complement);game.finishImages();auto& host=*game.apps[0];auto& rom=*game.apps[1];auto& guest=*game.apps[2];
    fs::path root="build/export-app-files";fs::remove_all(root);fs::create_directories(root/"host");fs::create_directories(root/"rom");host.drawingStorage_.setRoot((root/"host").c_str());rom.drawingStorage_.setRoot((root/"rom").c_str());
    const auto expected=pictures(host.session_);assert(expected.size()==9);
    game.tap(0,38,12);assert(host.resultsMenu_);game.shot(0,"menu");game.key(0,KEY_B);assert(!host.resultsMenu_);
    game.key(0,KEY_Y);game.tap(0,128,68);assert(host.drawingStorage_.busy() && !host.resultsMenu_);game.shot(0,"saving");
    game.tap(1,38,12);game.tap(1,128,68);assert(rom.drawingStorage_.busy());
    game.tap(2,38,12);game.key(2,KEY_Y);guest.saveResultDrawings();assert(!guest.resultsMenu_ && !guest.drawingStorage_.busy());
    host.saveResultDrawings();assert(host.drawingStorage_.drawingCount()==9 && host.drawingStorage_.savedCount()==0);
    game.key(0,KEY_RIGHT);game.until([&]{return host.session_.canNavigate() && rom.session_.chain==host.session_.chain;});
    game.key(0,KEY_R);assert(host.chatOpen_ && host.session_.sendChat("Saving all drawings!"));game.until([&]{return guest.session_.chatCount()==1;});game.key(0,KEY_R);
    assert(host.drawingStorage_.busy() && rom.drawingStorage_.busy());
    game.key(0,KEY_START);game.until([&]{return game.all(State::Lobby);});assert(!host.session_.archive() && !rom.session_.archive());
    game.until([&]{return !host.drawingStorage_.busy() && !rom.drawingStorage_.busy();});
    complete(root/"host",expected);complete(root/"rom",expected);assert(host.drawingStorage_.savedCount()==9 && rom.drawingStorage_.savedCount()==9);
    assert(std::string(host.drawingStorage_.message())=="Saved all 9 drawings.");
    std::puts("PASS mixed-room round export: ROM host and ROM guest save all nine images once, Download Play cannot save, navigation/chat stay live and both complete after the host returns the room to the lobby");
}
void animationAndErrors(){
    Room game;game.choose(GameMode::Animation);game.finishImages();auto& host=*game.apps[0];auto& s=host.session_;assert(s.animationPlaying());
    const auto expected=pictures(s);assert(expected.size()==9);
    fs::path root="build/export-animation-files";fs::remove_all(root);fs::create_directories(root);host.drawingStorage_.setRoot(root.c_str());
    game.tap(0,38,12);game.tap(0,128,68);assert(host.drawingStorage_.busy());
    const auto first=s.displayedFrame();bool changed=false;for(int i=0;i<150;++i){game.step();assert(s.animationPlaying());changed|=s.displayedFrame()!=first;}assert(changed);
    std::array<uint8_t,34*256> header{};std::memcpy(header.data(),host.bottom.pixels,header.size());host.renderGame();host.renderChat();host.bottom.button(12,10,60,20,"Menu");assert(!std::memcmp(header.data(),host.bottom.pixels,header.size()));host.renderResultsMenu();game.shot(0,"animation-saving");game.until([&]{return !host.drawingStorage_.busy();});complete(root,expected,3);assert(s.animationPlaying());game.shot(0,"animation-saved");
    assert(std::string(host.drawingStorage_.message())=="Saved 3 animations (9 frames).");
    host.drawingStorage_.mounted_=false;game.tap(0,38,12);game.tap(0,128,68);assert(!host.drawingStorage_.busy() && std::strstr(host.drawingStorage_.message(),"Saved 0/9") && std::strstr(host.drawingStorage_.message(),"unavailable"));game.shot(0,"no-sd");complete(root,expected,3);
    std::puts("PASS Animation round export: every frame of all three chains is saved in order while playback continues; missing SD reports 0/9 and leaves all earlier files intact");
    // Leave the result archive behind: replay must use the card's persistent
    // sequence, not the current Session or its result-playback clock.
    host.home();assert(!host.session_.archive());host.drawingStorage_.setRoot(root.c_str());game.key(0,KEY_X);
    assert(host.page_==App::Page::SavedDrawings && host.galleryPlaying_);
    auto& store=host.drawingStorage_;assert(store.galleryCount()==3 && store.galleryFrameCount()==3 && store.galleryFrameMs()==400);
    const uint32_t start=game.now;
    auto at=[&](uint32_t time,uint32_t key=0){host.frame(time,key,0,0,0,0);};
    auto frame=[&](unsigned n){
        if(store.galleryFrame()!=n || std::memcmp(host.packed_,expected[6+n].data(),IMAGE_BYTES))
            std::fprintf(stderr,"Gallery expected frame %u, actual %u, now %u, epoch %u, playing %d, file %s\n",n,store.galleryFrame(),host.now_,host.galleryFrameAt_,host.galleryPlaying_,store.filename());
        assert(store.galleryFrame()==n && !std::memcmp(host.packed_,expected[6+n].data(),IMAGE_BYTES));
    };
    frame(0);at(start+399);frame(0);at(start+400);frame(1);at(start+800);frame(2);at(start+1200);frame(0);
    game.shot(0,"saved-animation-playing");
    at(start+1300,KEY_A);assert(!host.galleryPlaying_);at(start+8000);frame(0);
    at(start+8001,KEY_R);frame(1);assert(!host.galleryPlaying_);at(start+8002,KEY_L);frame(0);at(start+8003,KEY_L);frame(2);
    at(start+8004,KEY_X);assert(host.galleryPlaying_);at(start+8404);frame(0);
    // Skipped UI frames advance the animation clock without reading every
    // intervening image, and uint32 clock wrap preserves the 400 ms cadence.
    at(start+10404);frame(2);host.galleryFrameAt_=0xffffff00u;at(0x90);frame(0);
    at(0x91,KEY_X);assert(!host.galleryPlaying_);game.shot(0,"saved-animation-paused");
    game.tap(0,70,100);assert(store.galleryFrame()==2 && !host.galleryPlaying_);game.tap(0,185,100);assert(store.galleryFrame()==0);
    game.tap(0,65,135);assert(host.galleryPlaying_);game.tap(0,190,135);assert(host.galleryPlaying_ && store.galleryPosition()==1 && store.galleryFrame()==0);
    at(host.now_+1,KEY_RIGHT);assert(store.galleryPosition()==2 && host.galleryPlaying_ && std::string(store.filename())=="Animation-0004.gpa");
    host.home();App reopened;reopened.initialize(false);reopened.drawingStorage_.setRoot(root.c_str());reopened.frame(100,KEY_X,0,0,0,0);
    assert(reopened.galleryPlaying_ && reopened.drawingStorage_.galleryCount()==3 && reopened.drawingStorage_.galleryFrameCount()==3);
    assert(!std::memcmp(reopened.packed_,expected[6].data(),IMAGE_BYTES));
    std::puts("PASS saved animation replay after leaving/reopening: exact persisted chain/frame order, 400 ms timing, looping, keyboard/stylus play-pause and frame stepping, navigation, refresh, skipped frames, clock wrap and a fresh App without the old archive");
}
void normalAndTextMenu(){
    Room game;game.choose(GameMode::Normal);game.finishImages();auto& host=*game.apps[0];assert(!host.resultShownImage_);const auto expected=pictures(host.session_);assert(expected.size()==3);
    const fs::path root="build/export-normal-files";fs::remove_all(root);fs::create_directories(root);host.drawingStorage_.setRoot(root.c_str());
    game.tap(0,38,12);assert(host.resultsMenuFocus_==0);game.shot(0,"normal-menu");game.tap(0,128,68);assert(host.drawingStorage_.busy());
    game.until([&]{return !host.drawingStorage_.busy();});complete(root,expected);
    std::puts("PASS Normal round export: Save all drawings works while a caption is displayed and includes the image from every chain, skipping all text entries");
}
void textMenu(){
    Room game;game.choose(GameMode::Story);game.finishImages();auto& host=*game.apps[0];game.tap(0,38,12);assert(host.resultsMenu_ && host.resultsMenuFocus_==1 && !host.resultShownImage_);
    game.tap(0,128,68);assert(host.resultsMenu_ && !host.drawingStorage_.busy());game.key(0,KEY_UP);assert(host.resultsMenuFocus_==2);game.shot(0,"text-disabled");game.key(0,KEY_SELECT);assert(!host.resultsMenu_ && host.session_.state==State::Reveal);
    std::puts("PASS text-only results disable round export and skip its keyboard focus; menu cancellation consumes Select without aborting the room");
}
void cancelOnNewGame(){
    Room game;game.choose(GameMode::Animation);game.finishImages();auto& host=*game.apps[0];const fs::path root="build/export-cancel-files";fs::remove_all(root);fs::create_directories(root);host.drawingStorage_.setRoot(root.c_str());
    game.tap(0,38,12);game.tap(0,128,68);game.until([&]{return host.drawingStorage_.savedCount()>=1;});
    game.key(0,KEY_START);game.until([&]{return game.all(State::Lobby);});
    for(int i=1;i<3;++i){game.apps[i]->session_.setReady(true);}game.until([&]{return host.session_.canStart();});
    assert(host.session_.beginModeSelection(ModeChoice::HostChooses));game.step();assert(!host.drawingStorage_.busy() && !host.drawingStorage_.roundArchive_ && std::strstr(host.drawingStorage_.message(),"canceled"));
    for(const auto& e:fs::directory_iterator(root))assert(e.path().extension()==".bmp");
    std::puts("PASS starting a new game cancels an unfinished export with its saved count and releases the old round before another image collection is created");
}
}
int main(){mixedSave();animationAndErrors();normalAndTextMenu();textMenu();cancelOnNewGame();}

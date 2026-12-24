#include "fake_radio.hpp"
#include "mii_renderer.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace gp;
struct Apps {
    std::array<std::unique_ptr<App>,2> apps;
    uint32_t now=1;
    uint32_t steps=0;
    Apps(){fake::reset();fake::setClockOffset(1,75000);for(auto& app:apps){app=std::make_unique<App>();app->initialize(false);}}
    void step(int target=-1,uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0,bool pauseGuest=false) {
        now+=17;++steps;fake::deliver(now);
        for(int i=0;i<2;++i)if((i!=1 || !pauseGuest) && (i==0 || steps%2==0 || i==target))apps[i]->frame(now+(i?75000:0),i==target?down:0,i==target?held:0,i==target?up:0,x,y);
        if(fake::largestObject() && fake::session(0).state==State::Playing && fake::session(1).state==State::Playing)
            assert(std::abs(int32_t(fake::session(0).timeLeftMs())-int32_t(fake::session(1).timeLeftMs()))<=150);
    }
    void tap(int i,int x,int y,bool pauseGuest=false){step(i,KEY_TOUCH,KEY_TOUCH,0,x,y,pauseGuest);step(i,0,0,KEY_TOUCH,x,y,pauseGuest);}
    template<class P>void until(P done,int limit=2500){while(limit--){if(done())return;step();}assert(false && "App integration timed out");}
    bool all(State s){return fake::session(0).state==s && fake::session(1).state==s;}
};
void screenshot(const App& app,const char* name) {
    char path[160];std::snprintf(path,sizeof(path),"build/%s.ppm",name);FILE* f=std::fopen(path,"wb");assert(f);
    std::fprintf(f,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);
    for(const Screen* screen:{&app.top,&app.bottom})for(auto p:screen->pixels){uint16_t color=colors[p];unsigned char rgb[]={uint8_t((color&31)*255/31),uint8_t(((color>>5)&31)*255/31),uint8_t(((color>>10)&31)*255/31)};std::fwrite(rgb,1,3,f);}
    std::fclose(f);
}
void downloadRoomHandoff(bool matchingNonce){
    Apps game;fake::enableDownloads();game.tap(0,128,40);game.tap(0,128,130);game.tap(0,128,116);
    assert(fake::downloadAttempts()==1 && fake::downloadRadio().mode==Radio::Mode::Downloading);
    uint32_t nonce=fake::downloadNonce();assert(nonce);
    GuestBoot boot;boot.nonce=matchingNonce?nonce:nonce+1;boot.build=DOWNLOAD_BUILD;
    boot.mac[0]=2;boot.mac[5]=1;boot.channel=1;boot.valid=true;
    game.apps[1]->initialize(true,&boot);screenshot(*game.apps[1],"ui_guest_name");game.step(1,KEY_START);screenshot(*game.apps[1],"ui_guest_presets");game.tap(1,200,175);game.step();
    assert(!fake::hasSession(0) && !fake::hasSession(1)); // No gameplay AP exists while downloading.
    // Sender completion is injected only at this App/radio boundary. Separate
    // production sender tests reproduce the station's real boot disconnect.
    fake::completeDownload(1);game.step();
    assert(fake::downloadFinishAttempts()==1 && fake::downloadRadio().mode==Radio::Mode::DownloadStopping);
    for(int i=0;i<2;++i){game.step();assert(fake::downloadRadio().mode==Radio::Mode::DownloadStopping && !fake::hasSession(0));}
    game.step();assert(fake::hostUsesGuestRoom() && fake::hasSession(0));
    assert(fake::session(0).state==State::Lobby && fake::session(0).count==1);
    game.until([&]{return fake::hasSession(1);});
    if(matchingNonce){
        game.until([&]{return game.all(State::Lobby) && fake::session(0).count==2;});
        game.tap(1,189,175);game.until([&]{return fake::session(0).canStart();});
        screenshot(*game.apps[0],"ui_download_host_room");screenshot(*game.apps[1],"ui_download_guest_room");
        std::puts("PASS actual App automatically tears down download radio, advertises bound room, joins launched guest and synchronizes clocks");
    }else{
        for(int i=0;i<100;++i)game.step();
        assert(fake::session(0).count==1 && !fake::session(0).canStart() && fake::session(1).state!=State::Lobby);
        std::puts("PASS automatic App handoff preserves room token and rejects a guest bound to a different download");
    }
    assert(fake::downloadFinishAttempts()==1); // Mode changes and repeated frames do not reopen the room.
}
struct BatchApps {
    std::array<std::unique_ptr<App>,MAX_PLAYERS> apps;
    std::array<bool,MAX_PLAYERS> initialized{};
    uint32_t now=1;
    bool renderFrames=true;
    BatchApps(){fake::reset();fake::enableDownloads();for(int i=0;i<MAX_PLAYERS;++i){
        fake::setClockOffset(i,uint32_t(i)*75000);apps[i]=std::make_unique<App>();}
        apps[0]->initialize(false);initialized[0]=true;
    }
    void step(int target=-1,uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0,uint32_t delta=17){
        now+=delta;fake::deliver(now);
        for(int i=0;i<MAX_PLAYERS;++i)if(initialized[i])apps[i]->frame(now+uint32_t(i)*75000,i==target?down:0,i==target?held:0,i==target?up:0,x,y,renderFrames);
    }
    void tap(int who,int x,int y){step(who,KEY_TOUCH,KEY_TOUCH,0,x,y);step(who,0,0,KEY_TOUCH,x,y);}
    template<class P>void until(P done,int limit=5000){while(limit--){if(done())return;step();}
        std::fprintf(stderr,"Batch timeout now=%u mode=%d completed=%u target=%u\n",now,int(fake::downloadRadio().mode),fake::downloadRadio().downloader.completed(),fake::downloadRadio().downloader.target());
        for(int i=0;i<8;++i)if(initialized[i])std::fprintf(stderr,"app%d page%d hasSession%d\n",i,int(apps[i]->page_),fake::hasSession(i));
        for(int i=0;i<8;++i)if(fake::hasSession(i))std::fprintf(stderr,"peer%d page%d state%d count%d sync%d slot%d ready%d photos%d error=%s\n",i,int(apps[i]->page_),int(fake::session(i).state),fake::session(i).count,fake::session(i).clockSynchronized(),fake::session(i).slot,fake::session(i).players[fake::session(i).slot].ready,fake::session(i).photosReady(),fake::session(i).error);
        assert(false && "Batch App timed out");}
    void guest(int who,uint32_t nonce){GuestBoot boot;boot.nonce=nonce;boot.build=DOWNLOAD_BUILD;boot.mac[0]=2;boot.mac[5]=1;boot.channel=1;boot.valid=true;apps[who]->initialize(true,&boot);initialized[who]=true;step(who,KEY_START);tap(who,200,175);}
    void setup(unsigned players){tap(0,128,40);tap(0,128,130);for(unsigned i=2;i<players;++i)tap(0,222,68);tap(0,128,116);}
};
void eightPlayerBatch(){
    BatchApps game;game.setup(8);assert(fake::downloadRadio().downloader.target()==7);
    const uint32_t nonce=fake::downloadNonce();assert(nonce);
    for(unsigned receiver=1;receiver<=7;++receiver){
        if(receiver==3){
            fake::failDownload(3);game.step();
            assert(!fake::downloadRadio().canFinishDownload() || fake::downloadRadio().downloader.completed()==2);
            game.tap(0,64,136);game.until([&]{return fake::downloadRadio().mode==Radio::Mode::Downloading;});
            assert(fake::downloadRadio().downloader.completed()==2 && fake::downloadNonce()==nonce);
        }
        fake::completeDownload(uint8_t(receiver));
        if(receiver<7){if(receiver==1)fake::failScans(1);game.guest(int(receiver),nonce);}
        game.step();
        if(receiver<7){
            assert(fake::downloadRadio().mode==Radio::Mode::Downloading);
            assert(fake::downloadRadio().downloader.completed()==receiver);
            if(receiver==1)screenshot(*game.apps[0],"ui_broadcast_progress");
            // Earlier guests wait for twelve simulated minutes across the batch.
            for(unsigned second=0;second<120;++second)game.step(-1,0,0,0,0,0,1000);
            assert(!fake::hasSession(0));for(unsigned i=1;i<=receiver;++i)assert(!fake::hasSession(int(i)));
            assert(fake::downloadNonce()==nonce);
        }
    }
    game.until([&]{if(!fake::hasSession(0) || fake::session(0).count!=7)return false;for(int i=1;i<7;++i)if(!fake::hasSession(i)||fake::session(i).state!=State::Lobby)return false;return true;});
    for(int i=1;i<7;++i)game.tap(i,189,175);
    game.until([&]{return fake::session(0).canStart();});game.step(0,KEY_START);
    assert(fake::session(0).state==State::Lobby); // Still waiting for downloaded guest seven.
    fake::failConnections(1);game.guest(7,nonce);
    game.until([&]{if(fake::session(0).count!=8)return false;for(int i=1;i<8;++i)if(!fake::hasSession(i)||fake::session(i).state!=State::Lobby)return false;return true;});
    game.tap(7,189,175);game.until([&]{return fake::session(0).canStart();});
    screenshot(*game.apps[0],"ui_batch_eight_host");screenshot(*game.apps[7],"ui_batch_eight_guest");
    game.step(0,KEY_START);game.step(0,KEY_A);game.step(0,KEY_A);game.until([&]{for(int i=0;i<8;++i)if(fake::session(i).state!=State::Playing)return false;return true;});
    for(int i=1;i<8;++i)assert(fake::session(i).count==8 && fake::session(i).clockSynchronized());
    assert(fake::downloadAttempts()==1 && fake::downloadFinishAttempts()==1);
    std::puts("PASS actual App: one broadcast session, seven completions, isolated retry, guest waiting/recovery and eight-player synchronized lobby");
}
void smallerBatchAndMissingGuest(){
    BatchApps game;game.setup(4);const uint32_t nonce=fake::downloadNonce();
    fake::completeDownload(1);game.guest(1,nonce);game.step();assert(fake::downloadRadio().mode==Radio::Mode::Downloading);
    fake::completeDownload(2);game.step();assert(fake::downloadRadio().mode==Radio::Mode::Downloading);
    game.step(0,KEY_START);game.until([&]{return fake::hasSession(0)&&fake::hasSession(1)&&fake::session(0).count==2&&fake::session(1).state==State::Lobby;});
    game.tap(1,189,175);game.until([&]{return fake::session(0).canStart();});
    game.step(0,KEY_START);assert(fake::session(0).state==State::Lobby);
    game.step(0,KEY_Y);game.step(0,KEY_START);game.step(0,KEY_A);game.step(0,KEY_A);game.until([&]{return fake::session(0).state==State::Playing && fake::session(1).state==State::Playing;});
    assert(fake::downloadAttempts()==1 && fake::downloadFinishAttempts()==1);
    std::puts("PASS actual App opens a smaller room early; missing downloaded guests block Start until the host explicitly uses joined players");
}
void fullDownloadRoomRomReplacement(){
    BatchApps game;game.renderFrames=false;game.setup(8);const uint32_t nonce=fake::downloadNonce();
    for(unsigned i=1;i<8;++i){fake::completeDownload(uint8_t(i));game.guest(int(i),nonce);}
    game.until([&]{if(!fake::hasSession(0)||fake::session(0).count!=8)return false;for(int i=0;i<8;++i)if(game.apps[i]->page_!=App::Page::Game || fake::session(i).state!=State::Lobby)return false;return true;});
    game.step(7,KEY_B);
    game.until([&]{return fake::session(0).count==7 && !fake::hasSession(7);});
    // A separately booted installed ROM is a fresh App, not a downloaded
    // App with its surviving boot binding accidentally reused by the fixture.
    game.apps[7]=std::make_unique<App>();game.apps[7]->initialize(false);
    game.tap(7,128,40);game.tap(7,128,64);game.tap(7,128,118);game.tap(7,128,32);
    game.until([&]{return fake::hasSession(7) && fake::session(0).count==8 && fake::session(7).state==State::Lobby && game.apps[7]->page_==App::Page::Game;});
    assert(!fake::session(0).players[7].limited);
    for(int i=1;i<8;++i)game.tap(i,189,175);
    game.until([&]{return fake::session(0).canStart();});
    assert(!game.apps[0]->waitingForDownloadedGuests());
    game.step(0,KEY_START);assert(game.apps[0]->modeChoicePopup_);
    game.step(0,KEY_A);game.step(0,KEY_A);
    game.until([&]{for(int i=0;i<8;++i)if(fake::session(i).state!=State::Playing)return false;return true;});
    std::puts("PASS full eight-player Download Play room: a fresh installed ROM replaces a departed guest and Start is not blocked by the obsolete download quota");
}
void continuousDownloadBatches(){
    BatchApps game;game.renderFrames=false;game.setup(4);const uint32_t nonce=fake::downloadNonce();
    for(unsigned i=1;i<=3;++i){fake::completeDownload(uint8_t(i));game.guest(int(i),nonce);}
    game.until([&]{if(!fake::hasSession(0)||fake::session(0).count!=4)return false;for(int i=0;i<4;++i)if(game.apps[i]->page_!=App::Page::Game||fake::session(i).state!=State::Lobby)return false;return true;});
    game.step(0,KEY_B);
    std::fprintf(stderr,"AUDIT continuous wait host exit\n");
    game.until([&]{return game.apps[0]->page_==App::Page::Home && game.apps[1]->page_==App::Page::GuestReconnect;});
    game.tap(0,128,40);game.tap(0,128,130);game.tap(0,222,68);game.tap(0,128,110);
    assert(fake::downloadNonce()==nonce && fake::downloadAttempts()==2 && fake::downloadRadio().downloader.target()==4);
    for(unsigned i=4;i<8;++i){fake::completeDownload(uint8_t(i));game.guest(int(i),nonce);}
    std::fprintf(stderr,"AUDIT continuous wait second batch lobby\n");
    game.until([&]{return fake::hasSession(0) && fake::session(0).count==5;});
    for(int i=1;i<=3;++i)game.tap(i,128,72);
    game.until([&]{for(int i=0;i<8;++i)if(!fake::hasSession(i)||fake::session(i).state!=State::Lobby||fake::session(i).count!=8||game.apps[i]->page_!=App::Page::Game)return false;return true;});
    for(int i=1;i<8;++i)game.tap(i,189,175);
    game.until([&]{return fake::session(0).canStart();});
    game.step(0,KEY_START);assert(game.apps[0]->modeChoicePopup_);game.step(0,KEY_A);game.step(0,KEY_A);
    game.until([&]{for(int i=0;i<8;++i)if(fake::session(i).state!=State::Playing)return false;return true;});
    std::puts("PASS continuous Download Play: three existing guests, a second batch of four, retained room binding, all eight rejoin and start");
}
void mintProfileFlows(){
    {
        Apps game;screenshot(*game.apps[0],"mint_home");
        game.tap(0,128,40);screenshot(*game.apps[0],"mint_modes");game.step(0,KEY_B);
        game.tap(0,128,146);game.tap(0,128,42); // Edit active Mii.
        game.tap(0,178,95); // Female base.
        game.tap(0,84,182); // Face workflow step.
        screenshot(*game.apps[0],"mint_editor_face");
        game.tap(0,17,32); // Hair category, starting from the active guest style.
        unsigned position=0;while(MiiEditor::style(4,position)!=presetAvatar(0).hair)++position;
        for(unsigned page=position/12;page!=5;page=(page+1)%6)game.step(0,KEY_X);
        game.tap(0,145,151); // Hair 71, final numbered page.
        game.tap(0,179,66); // Independent hair color 2, beside the parts.
        screenshot(*game.apps[0],"mint_editor_hair");
        game.step(0,KEY_START);
        game.tap(0,128,74); // Exit dialog -> Save.
        // Reopening and cancelling must retain the saved portrait.
        game.tap(0,128,146);game.tap(0,128,42);game.tap(0,78,95);game.step(0,KEY_B);game.tap(0,128,108);game.step(0,KEY_B);
        game.tap(0,128,94);for(int i=0;i<15;++i)game.step(0,KEY_B);
        game.step(0,KEY_START);assert(!fake::hasSession(0)); // Empty name cannot finish.
        game.tap(0,20,93);game.step(0,KEY_START);
        game.tap(0,128,40);game.tap(0,128,64);game.tap(0,128,64);
        game.step();assert(fake::hasSession(0));auto& host=fake::session(0);
        assert(!std::strcmp(host.players[0].name,"q"));
        Avatar expected=presetAvatar(0);expected.body=1;expected.hair=71;expected.hairColor=2;MiiPhoto expectedPhoto;assert(renderMiiPhoto(expected,expectedPhoto));assert(host.players[0].photoId==photoHash(expectedPhoto));
        game.tap(1,128,146);game.tap(1,128,84);game.tap(1,206,125);game.tap(1,200,175);
        game.tap(1,128,40);game.tap(1,128,64);game.tap(1,128,118);game.tap(1,128,32);
        game.until([&]{return fake::hasSession(1) && game.all(State::Lobby) && host.count==2;});
        game.until([&]{return fake::session(1).photosReady();});
        assert(photoHash(fake::session(1).playerPhoto(0))==host.players[0].photoId);assert(host.players[1].photoId==presetPhotoId(5));
        screenshot(*game.apps[0],"mint_profile_lobby");
    }
    {
        Apps game;fake::enableDownloads();game.tap(0,128,40);game.tap(0,128,130);game.tap(0,128,116);
        GuestBoot boot;boot.nonce=fake::downloadNonce();boot.build=DOWNLOAD_BUILD;boot.channel=1;boot.mac[0]=2;boot.mac[5]=1;boot.valid=true;
        game.apps[1]->initialize(true,&boot);
        for(int i=0;i<4;++i)game.step(1,KEY_Y|KEY_SELECT);
        assert(!fake::hasSession(1) && fake::downloadAttempts()==1);
        fake::completeDownload(1);game.until([&]{return fake::hasSession(0);});
        assert(fake::session(0).count==1); // Host waits while guest chooses its profile.
        game.step(1,KEY_START);game.step(1,KEY_B); // Preset Back returns to name entry.
        assert(!fake::hasSession(1));game.step(1,KEY_START);
        game.tap(1,206,125);game.tap(1,200,175);
        game.until([&]{return fake::hasSession(1) && game.all(State::Lobby)&&fake::session(0).count==2;});
        assert(fake::session(0).players[1].photoId==presetPhotoId(5));
        screenshot(*game.apps[1],"mint_limited_guest_lobby");
        game.step(1,KEY_B);game.until([&]{return fake::session(0).count==1 && !fake::hasSession(1);});
        game.step(1,KEY_Y|KEY_SELECT);game.step(1,KEY_B);game.step(1,KEY_Y);
        assert(fake::downloadAttempts()==1 && !fake::hasSession(1));
        screenshot(*game.apps[1],"mint_limited_after_leave");
    }
    std::puts("PASS Mint Plaza profile flow: editor saves/cancels, blank names blocked, appearance shared, guest setup gates joining, and guest departure reaches host");
}
int main(int argc,char** argv) {
    if(argc==2 && !std::strcmp(argv[1],"--eight-audit")){fullDownloadRoomRomReplacement();continuousDownloadBatches();return 0;}
    if(argc==2 && !std::strcmp(argv[1],"--batch")){eightPlayerBatch();smallerBatchAndMissingGuest();return 0;}
    if(argc==2 && !std::strcmp(argv[1],"--download-handoff")){downloadRoomHandoff(true);downloadRoomHandoff(false);return 0;}
    fullDownloadRoomRomReplacement();continuousDownloadBatches();mintProfileFlows();
    {Apps missing;missing.tap(0,128,40);missing.tap(0,128,130);screenshot(*missing.apps[0],"ui_download_setup");
        missing.tap(0,128,116);assert(fake::downloadAttempts()==1);
        screenshot(*missing.apps[0],"ui_download_missing");missing.tap(0,128,160);
        missing.tap(0,128,32);missing.tap(0,128,64);missing.tap(0,128,64);missing.step();
        assert(fake::session(0).state==State::Lobby);
        std::puts("PASS Download Play menu handles missing assets, cancellation and return to ordinary hosting (radio stub)");}
    downloadRoomHandoff(true);downloadRoomHandoff(false);
    eightPlayerBatch();smallerBatchAndMissingGuest();
    Apps game;game.tap(0,128,32);game.tap(0,128,64);game.tap(0,128,64);
    game.tap(1,128,32);game.tap(1,128,64);game.tap(1,128,118);game.tap(1,128,32);game.step(1);
    game.until([&]{return fake::hasSession(1) && game.all(State::Lobby)&&fake::session(0).count==2;});
    game.tap(0,64,175); // Host edits room settings through the actual UI.
    game.tap(0,32,58);game.tap(0,32,58);
    for(int i=0;i<4;++i)game.tap(0,32,116);
    game.tap(0,128,166);
    game.until([&]{return fake::session(1).settings.textSeconds==15 && fake::session(1).settings.drawingSeconds==15;});
    assert(fake::session(0).settings.textSeconds==15 && fake::session(0).settings.drawingSeconds==15);
    game.tap(1,189,175);game.tap(1,64,175);game.tap(1,222,58);
    assert(fake::session(1).settings.textSeconds==15); // Guests cannot change room timers.
    game.until([&]{return fake::session(0).canStart();});game.tap(0,189,175);
    game.step(0,KEY_A);game.step(0,KEY_A); // Host Chooses -> Normal.
    game.until([&]{return game.all(State::Playing);});
    game.tap(0,153,119);game.tap(0,187,93);game.tap(0,130,174);
    game.tap(0,91,67);game.tap(0,43,67);game.tap(0,72,174);game.tap(0,19,93);game.tap(0,197,145); // Leave "hi 42!?" unfinished for the timer.
    screenshot(*game.apps[0],"ui_timer");
    game.until([&]{return game.all(State::Playing)&&fake::session(0).stage==1;});
    const auto* archive=fake::session(0).archive();assert(std::strcmp(archive->entry(0,0).text,"hi 42!?")==0);
    assert(std::strcmp(archive->entry(1,0).text,"(No response)")==0);
    for(int i=0;i<2;++i) {
        if(i){game.tap(i,25,176);game.tap(i,83,67);} // Blue from the expanded palette.
        game.step(i,KEY_TOUCH,KEY_TOUCH,0,30,40);
        game.step(i,0,KEY_TOUCH,0,90,100);game.step(i,0,0,KEY_TOUCH,90,100);
    }
    PackedImage expected[2]{};
    for(int i=0;i<2;++i) {
        // The guest's status badge is a display overlay, not drawing data.
        packImage(game.apps[i]->canvas_.pixels,expected[i]);
    }
    game.tap(0,159,176); // A clear-confirmation dialog must not block expiry.
    game.until([&]{return fake::session(0).state==State::CachingResults;});screenshot(*game.apps[0],"ui_cache");
    game.until([&]{return game.all(State::Reveal)&&fake::session(0).canNavigate();});
    for(int i=0;i<2;++i) {
        int chain=chainFor(i,1,2),index=fake::session(0).archive()->entry(chain,1).imageIndex;
        assert(std::memcmp(fake::session(0).archive()->imageData(index),expected[i],IMAGE_BYTES)==0);
    }
    screenshot(*game.apps[0],"ui_reveal_ready");
    fake::resetObjectMetric();game.tap(0,189,143,true);
    assert(fake::session(0).stage==1 && !fake::session(0).canNavigate());
    game.tap(0,189,143,true);assert(fake::session(0).stage==1);
    screenshot(*game.apps[0],"ui_reveal_waiting");
    game.until([&]{return fake::session(0).canNavigate() && fake::session(1).stage==1;});
    assert(fake::largestObject()<=10);
    screenshot(*game.apps[1],"ui_cached_picture");
    assert(std::memcmp(fake::session(1).previous.image,expected[1],IMAGE_BYTES)==0);
    std::puts("PASS actual App at unequal 60/30 FPS and boot times: settings, synchronized expiry, automatic text/drawings, clear dialog expiry, cached screens and navigation lock (radio stub)");
}

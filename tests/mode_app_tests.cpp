#include "fake_radio.hpp"
#include "keyboard.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <memory>

using namespace gp;
namespace {
struct Room {
    std::array<std::unique_ptr<App>,3> apps;
    uint32_t now=1;
    Room(){
        fake::reset();for(auto& app:apps){app=std::make_unique<App>();app->initialize(false);}
        fake::enableDownloads();tap(0,128,40);tap(0,128,130);tap(0,128,116);fake::completeDownload(1);
        until([&]{return fake::hasSession(0);});
        tap(1,128,40);tap(1,128,64);tap(1,128,118);tap(1,128,32);
        GuestBoot boot;boot.valid=true;boot.build=DOWNLOAD_BUILD;boot.nonce=fake::downloadNonce();boot.mac[0]=2;boot.mac[5]=1;boot.channel=1;
        apps[2]->initialize(true,&boot);key(2,KEY_START);tap(2,200,175);
        until([&]{return all(State::Lobby) && fake::session(0).count==3;});
        tap(1,189,175);tap(2,128,175);until([&]{return fake::session(0).canStart();});
        assert(fake::session(0).players[2].limited && !fake::session(0).players[1].limited);
    }
    void step(int who=-1,uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0){now+=17;fake::deliver(now);for(int i=0;i<3;++i)apps[i]->frame(now,i==who?down:0,i==who?held:0,i==who?up:0,x,y);}
    void key(int who,uint32_t key){step(who,key);}
    void tap(int who,int x,int y){step(who,KEY_TOUCH,KEY_TOUCH,0,x,y);step(who,0,0,KEY_TOUCH,x,y);}
    template<class P>void until(P done,int limit=12000){while(limit--){if(done())return;step();}for(int i=0;i<3;++i)std::fprintf(stderr,"peer%d page%d state%d error=%s\n",i,int(apps[i]->page_),int(fake::session(i).state),fake::session(i).error);assert(false && "Mode UI timed out");}
    bool all(State state){for(int i=0;i<3;++i)if(fake::session(i).state!=state)return false;return true;}
    void popup(){key(0,KEY_START);assert(apps[0]->modeChoicePopup_ && all(State::Lobby));}
    void choose(GameMode mode){popup();tap(0,128,92);until([&]{return all(State::SelectingMode);});select(0,mode);until([&]{return all(State::Playing);});}
    void select(int who,GameMode mode){unsigned id=unsigned(mode);tap(who,46+int(id%3)*80,32+int(id/3)*48);tap(who,164,176);}
    void character(int who,char value){Key keys[KEYBOARD_MAX_KEYS];int n=keyboardKeys(keys,false);for(int i=0;i<n;++i)if(keys[i].value==value && keys[i].action==KeyAction::Character){tap(who,keys[i].x+keys[i].w/2,keys[i].y+keys[i].h/2);return;}assert(false);}
    void textTurn(){for(int i=0;i<3;++i){character(i,'q');key(i,KEY_START);}}
    void shot(int who,const char* name){char path[150];std::snprintf(path,sizeof(path),"build/modes-%s.ppm",name);FILE* file=std::fopen(path,"wb");assert(file);std::fprintf(file,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);for(const auto* s:{&apps[who]->top,&apps[who]->bottom})for(uint8_t p:s->pixels){auto c=colors[p];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,file);}std::fclose(file);}
};
void assertFooter(const App& app,const char* text){
    auto expected=std::make_unique<Screen>();expected->backdrop(true,true);
    expected->centerLabel(178,text,TextStyle::Small,Muted);
    // Compare the complete footer against one clean line. This also catches
    // old text left underneath a modal, even where the two labels intersect.
    assert(!std::memcmp(app.top.pixels+178*256,expected->pixels+178*256,14*256));
    const char* name=text[0]=='A'?"build/mode-footer-choice.raw":"build/mode-footer-lobby.raw";
    FILE* file=std::fopen(name,"wb");assert(file);
    assert(std::fwrite(expected->pixels+178*256,1,14*256,file)==14*256);std::fclose(file);
}
void lobbyModalFooter(){
    Room room;
    assertFooter(*room.apps[0],"X: timers    B: leave room");
    room.popup();
    assertFooter(*room.apps[0],"A: choose    B: cancel");
    assertFooter(*room.apps[1],"X: timers    B: leave room");
    room.key(0,KEY_DOWN);assertFooter(*room.apps[0],"A: choose    B: cancel");
    room.key(0,KEY_B);assertFooter(*room.apps[0],"X: timers    B: leave room");
    room.popup();assertFooter(*room.apps[0],"A: choose    B: cancel");
    room.shot(0,"choice-footer-fixed");
    room.tap(1,189,175);room.until([&]{return !room.apps[0]->modeChoicePopup_;});
    assertFooter(*room.apps[0],"X: timers    B: leave room");
    assert(room.all(State::Lobby) && !fake::session(0).canStart());
    std::puts("PASS lobby and popup have one clean footer through focus, cancel/reopen and a guest withdrawing Ready");
}
void eightPlayerLayouts(){
    Room room;auto& host=fake::session(0);auto& app=*room.apps[0];
    // A renderer fixture for the maximum row count and widest allowed names.
    // Multiplayer itself is exercised separately with real Session instances.
    for(int i=0;i<MAX_PLAYERS;++i){host.players[i].active=true;host.players[i].ready=true;
        std::strcpy(host.players[i].name,"WWWWWWWWWW");
        host.photos_[i]=presetPhoto(unsigned(i));host.photoHave_[i]=true;
    }
    host.count=MAX_PLAYERS;app.render();assertFooter(app,"X: timers    B: leave room");room.shot(0,"eight-lobby");
    app.modeChoicePopup_=true;app.render();assertFooter(app,"A: choose    B: cancel");room.shot(0,"eight-choice");app.modeChoicePopup_=false;
    assert(buildModeProgram(GameMode::Animation,MAX_PLAYERS,host.settings,host.modeProgram_));host.gameMode_=GameMode::Animation;
    host.state=State::LoadingMode;host.modeReadyMask_=0x0f;app.render();room.shot(0,"eight-loading");
    host.state=State::Reveal;host.phase_=Session::Phase::Reveal;host.playback_=true;host.stage=0;host.chain=0;
    host.previous.kind=EntryKind::Image;std::memset(host.previous.image,0,IMAGE_BYTES);
    app.render();room.shot(0,"eight-animation-results");
    auto rows=std::make_unique<Screen>();rows->backdrop();
    for(int i=1;i<MAX_PLAYERS;++i){char label[64];int percent=host.revealProgress(i);
        if(percent==100)std::snprintf(label,sizeof(label),"%-10s DISPLAYED",host.players[i].name);
        else std::snprintf(label,sizeof(label),"%-10s SEND %3d%%",host.players[i].name,percent);
        rows->text(16,34+(i-1)*14,label,Muted);
    }
    // Seven complete 10-pixel lines plus gaps must fit above Play/Pause.
    assert(!std::memcmp(app.bottom.pixels+34*256,rows->pixels+34*256,98*256));
    host.state=State::CachingResults;host.phase_=Session::Phase::Cache;app.render();room.shot(0,"eight-cache");
    std::puts("PASS maximum-row UI fixtures: eight long names in lobby, popup, mode loading, animation results and result caching");
}
void animationResultControls(){
    Room room;room.choose(GameMode::Animation);
    for(unsigned turn=0;turn<3;++turn){
        for(int i=0;i<3;++i){room.tap(i,40+int(turn)*10,40);room.key(i,KEY_START);}
        if(turn<2)room.until([&]{return room.all(State::Playing) && fake::session(0).stage==turn+1;});
    }
    auto& host=fake::session(0);
    auto displayed=[&]{return room.all(State::Reveal) && host.canNavigate() && host.idleAll();};
    room.until(displayed);assert(host.animationPlaying());
    room.tap(0,128,85);assert(host.animationPlaying()); // The former button is now outside every control.
    room.tap(0,66,173);room.until(displayed);
    for(int i=0;i<3;++i)assert(!fake::session(i).animationPlaying());
    unsigned before=unsigned(host.chain)*host.rounds()+host.stage;
    room.tap(0,188,149);room.until(displayed);assert(unsigned(host.chain)*host.rounds()+host.stage==before+1);
    room.tap(0,66,149);room.until(displayed);assert(unsigned(host.chain)*host.rounds()+host.stage==before);
    room.tap(0,66,183);room.until(displayed);assert(host.animationPlaying());
    room.tap(0,188,183);room.until([&]{return room.all(State::Lobby);});
    std::puts("PASS Animation results: updated Play/Pause, Previous/Next and lobby touch targets, including their outer edges");
}
void selectionAndStory(){
    Room room;room.popup();room.shot(0,"choice");room.tap(0,64,175);assert(room.apps[0]->modeChoicePopup_);room.key(0,KEY_B);assert(!room.apps[0]->modeChoicePopup_ && room.all(State::Lobby));
    room.popup();room.tap(0,128,92);room.until([&]{return room.all(State::SelectingMode);});room.shot(0,"grid");
    room.select(1,GameMode::Masterpiece);assert(room.all(State::SelectingMode));
    for(unsigned id=0;id<MODE_COUNT;++id){room.tap(0,46+int(id%3)*80,32+int(id/3)*48);assert(room.apps[0]->modeFocus_==id && room.all(State::SelectingMode));}
    room.select(0,GameMode::Story);room.until([&]{return room.all(State::Playing);});
    assert(fake::session(0).modeBytesSent()==MODE_PROGRAM_BYTES && fake::session(1).modeBytesReceived()==0 && fake::session(2).modeBytesReceived()==MODE_PROGRAM_BYTES);
    for(unsigned stage=0;stage<3;++stage){for(int i=0;i<3;++i)assert(fake::session(i).taskKind()==EntryKind::Text);room.textTurn();if(stage<2)room.until([&]{return room.all(State::Playing) && fake::session(0).stage==stage+1;});}
    room.until([&]{return room.all(State::Reveal) && fake::session(0).canNavigate();});room.shot(0,"story-results");
    for(int i=0;i<3;++i)assert(fake::session(i).resultsReceived()==9);
    std::puts("PASS actual mode popup/grid, cancel, all nine touch targets, host authority, selective guest delivery and complete Story match");
}
void votingAndSecret(){
    Room room;room.popup();room.key(0,KEY_DOWN);room.key(0,KEY_A);room.until([&]{return room.all(State::SelectingMode);});
    room.select(1,GameMode::Secret);room.select(2,GameMode::Animation);room.until([&]{return fake::session(0).votesCast()==2;});room.shot(1,"voting");room.select(0,GameMode::Secret);
    room.until([&]{return room.all(State::Playing);});for(int i=0;i<3;++i)assert(fake::session(i).gameMode()==GameMode::Secret);
    room.character(0,'q');auto first=std::make_unique<Screen>(room.apps[0]->bottom);room.key(0,KEY_B);room.character(0,'w');
    assert(!std::strcmp(room.apps[0]->input_,"w"));
    for(int y=5;y<43;++y)for(int x=8;x<248;++x)assert(first->pixels[y*256+x]==room.apps[0]->bottom.pixels[y*256+x]);
    room.key(0,KEY_START);for(int i=1;i<3;++i){room.character(i,'q');room.key(i,KEY_START);}
    room.until([&]{return room.all(State::Playing) && fake::session(0).stage==1;});
    for(int i=0;i<3;++i){room.tap(i,10,10);assert(room.apps[i]->canvas_.pixels[10*256+10]==1 && room.apps[i]->bottom.pixels[10*256+10]==White);}
    room.shot(0,"secret-drawing");for(int i=0;i<3;++i)room.key(i,KEY_START);
    room.until([&]{return room.all(State::Playing) && fake::session(0).stage==2;});room.textTurn();room.until([&]{return room.all(State::Reveal);});
    for(int chain=0;chain<3;++chain){View view;assert(fake::session(0).archive()->view(chain,1,view));assert(((view.image[(10*256+10)/2]>>((10%2)*4))&15)==1);}
    std::puts("PASS actual voting majority and Secret: hidden words/ink remain present in uploaded results");
}
void layeredDrawings(GameMode mode){
    Room room;room.choose(mode);for(int i=0;i<3;++i){room.tap(i,40,40);room.key(i,KEY_START);}room.until([&]{return room.all(State::Playing) && fake::session(0).stage==1;});
    auto& app=*room.apps[0];bool locked=mode==GameMode::Complement;
    assert(app.canvas_.pixels[40*256+40]==0 && app.bottom.pixels[40*256+40]==(locked?2:Edge));
    if(locked){room.key(0,KEY_Y);room.tap(0,40,40);assert(app.bottom.pixels[40*256+40]==2);
        room.tap(0,159,176);room.tap(0,180,122);assert(app.bottom.pixels[40*256+40]==2);room.key(0,KEY_L);assert(app.bottom.pixels[40*256+40]==2);room.key(0,KEY_Y);}
    room.tap(0,60,60);assert(app.canvas_.pixels[60*256+60]==1);room.shot(0,locked?"complement":"animation-onion");
    room.key(0,KEY_START);room.until([&]{return fake::session(0).state==State::Waiting;});View submitted;assert(fake::session(0).archive()->view(chainFor(0,1,3),1,submitted));
    unsigned at=40*256+40;assert(((submitted.image[at/2]>>((at%2)*4))&15)==(locked?1:0));
    at=60*256+60;assert(((submitted.image[at/2]>>((at%2)*4))&15)==1);
    std::printf("PASS actual %s layer: eraser/clear/undo and submitted pixels\n",modeName(mode));
}
}
int main(){lobbyModalFooter();eightPlayerLayouts();animationResultControls();selectionAndStory();votingAndSecret();layeredDrawings(GameMode::Complement);layeredDrawings(GameMode::Animation);}

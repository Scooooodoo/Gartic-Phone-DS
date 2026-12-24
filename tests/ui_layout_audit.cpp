// Render the real UI at maximum row/text counts and audit its visible labels.
// Instrumentation lives only in this desktop executable, never in either ROM.
#include "fake_radio.hpp"
#include "drawing_ui.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>
using namespace gp;
namespace {
struct Box {int x,y,w,h;};
struct Label {std::string text;Box requested;int top,bottom;};
struct Trace {std::array<int,256*192> owner{};std::vector<Label> labels;std::vector<Box> controls;};
std::map<const Screen*,Trace> traces;
int current=-1;
bool overlaps(Box a,Box b){return a.x<b.x+b.w && b.x<a.x+a.w && a.y<b.y+b.h && b.y<a.y+a.h;}
std::string prefix;
std::ofstream issues;
unsigned failures=0,captures=0;
void issue(const std::string& name,const std::string& detail){issues<<name<<'\t'<<detail<<'\n';++failures;}
void inspect(const Screen& screen,const std::string& name,bool signal){
    const auto& t=traces[&screen];std::vector<Box> visible(t.labels.size(),{256,192,0,0});
    std::vector<int> right(t.labels.size(),-1),bottom(t.labels.size(),-1),counts(t.labels.size());
    for(int y=0;y<192;++y)for(int x=0;x<256;++x){int id=t.owner[y*256+x];if(id<0)continue;
        auto& b=visible[id];b.x=std::min(b.x,x);b.y=std::min(b.y,y);right[id]=std::max(right[id],x);bottom[id]=std::max(bottom[id],y);++counts[id];}
    for(size_t i=0;i<t.labels.size();++i){if(!counts[i])continue;
        auto& b=visible[i];b.w=right[i]-b.x+1;b.h=bottom[i]-b.y+1;
        const auto& l=t.labels[i];
        if(l.requested.x<0 || l.requested.x+l.requested.w>256)issue(name,"horizontal text clipping: "+l.text);
        if(l.top==0 && l.bottom==192 && (l.requested.y<0 || l.requested.y+l.requested.h>192))issue(name,"vertical text clipping: "+l.text);
        if(signal && overlaps(b,{232,12,16,16}))issue(name,"text under signal: "+l.text);
        for(size_t j=0;j<i;++j)if(counts[j] && overlaps(b,visible[j]))issue(name,"text overlap: "+t.labels[j].text+" / "+l.text);
    }
    for(const auto& b:t.controls){
        if(b.x<0 || b.y<0 || b.x+b.w>256 || b.y+b.h>190)issue(name,"control outside screen/card");
        if(signal && overlaps(b,{232,12,16,16}))issue(name,"control under signal");
    }
}
void shot(App& a,const std::string& name){
    traces.clear();current=-1;auditReset(&a.top);auditReset(&a.bottom);
#ifndef GARTIC_GUEST
    a.miiEditor_.invalidate();
#endif
    a.render();a.renderGuestSignal();
    inspect(a.top,name+"/top",false);inspect(a.bottom,name+"/bottom",a.guestSignalHeader() && !a.stroke_);
    std::string path="build/layout-audit/"+prefix+"-"+name+".ppm";FILE* f=std::fopen(path.c_str(),"wb");assert(f);
    std::fprintf(f,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);
    for(const auto* s:{&a.top,&a.bottom})for(uint8_t pixel:s->pixels){auto c=colors[pixel];
        const uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};assert(std::fwrite(rgb,1,3,f)==3);}
    std::fclose(f);++captures;
}
void room(App& a,bool host){
    auto& s=a.session_;s.host=host;s.slot=host?0:1;s.count=8;s.state=State::Lobby;s.phase_=Session::Phase::Lobby;
    a.page_=App::Page::Game;a.now_=2000;a.notice_[0]=0;a.chatOpen_=a.chatCompose_=a.modeChoicePopup_=false;a.chatToast_=0;
    for(int i=0;i<8;++i){auto& p=s.players[i];p.active=true;p.ready=i%2;p.limited=i%2;p.signal=uint8_t(i%4);
        std::snprintf(p.name,sizeof(p.name),"WWWWWWWWWW");s.photos_[i]=presetPhoto(i%6);s.photoHave_[i]=true;p.photoId=presetPhotoId(i%6);}
}
}
namespace gp {
void auditReset(const Screen* s){auto& t=traces[s];t.labels.clear();t.controls.clear();t.owner.fill(-1);current=-1;}
void auditPaint(const Screen* s,int x,int y,int w,int h){auto& t=traces[s];for(int row=y;row<y+h;++row)for(int col=x;col<x+w;++col)t.owner[row*256+col]=current;}
void auditLabel(const Screen* s,int x,int y,const char* text,TextStyle style,int height,int clipTop,int clipBottom){
    auto& t=traces[s];current=int(t.labels.size());t.labels.push_back({text,{x,y,Screen::measure(text,style),height},clipTop,clipBottom});
}
void auditLabelEnd(){current=-1;}
void auditControl(const Screen* s,int x,int y,int w,int h){traces[s].controls.push_back({x,y,w,h});}
}
int main(){
    std::filesystem::create_directories("build/layout-audit");fake::reset();auto ptr=std::make_unique<App>();auto& a=*ptr;
#ifdef GARTIC_GUEST
    prefix="guest";a.initialize(true);
#else
    prefix="host";a.miiStorage_.setRoot("build/layout-audit/profile");a.initialize(false);
#endif
    issues.open("build/layout-audit/"+prefix+"-issues.tsv");
    std::strcpy(a.name_,"WWWWWWWWWW");std::memset(a.input_,'W',TEXT_LIMIT);a.input_[TEXT_LIMIT]=0;
    a.page_=App::Page::Name;std::strcpy(a.input_,"WWWWWWWWWW");shot(a,"name");a.symbols_=true;shot(a,"name-symbols");a.symbols_=false;
    a.page_=App::Page::Presets;for(int i=0;i<6;++i){a.selected_=i;shot(a,"presets-"+std::to_string(i));}
    a.page_=App::Page::GuestReconnect;shot(a,"rejoin");
    for(int host=0;host<2;++host){
        room(a,host);shot(a,host?"lobby-host":"lobby-client");
        for(int r=0;r<4;++r){a.radio_.roomCount=r+1;for(int i=0;i<=r;++i){std::strcpy(a.radio_.rooms[i].name,"WWWWWWWWWW");a.radio_.rooms[i].ap.nintendo.players_current=8;a.radio_.rooms[i].ap.nintendo.players_max=8;}a.page_=App::Page::Search;shot(a,"search-"+std::to_string(host)+"-"+std::to_string(r));}
        a.page_=App::Page::Linking;shot(a,"linking-"+std::to_string(host));a.page_=App::Page::Settings;shot(a,"settings-"+std::to_string(host));
        a.page_=App::Page::Game;a.session_.state=State::Lobby;
        for(unsigned i=0;i<16;++i){std::string message=i%3?"A message from the room. Let's draw something!":std::string(CHAT_LIMIT,'W');assert(a.session_.appendChat(i+1,i%2?a.session_.chatIdentity_:0,presetPhotoId(i%6),i+1,i%2?"You":"WWWWWWWWWW",message.c_str()));}
        a.updateChat();a.chatOpen_=true;a.chatScroll_=0;shot(a,"chat-latest-"+std::to_string(host));a.chatScroll_=a.chatMaxScroll();shot(a,"chat-oldest-"+std::to_string(host));
        const uint32_t reacted=a.session_.chatMessage(a.session_.chatCount()-1)->id;
        std::strcpy(const_cast<ChatMessage*>(a.session_.chatById(reacted))->text,"That drawing looks great!");
        ++a.session_.chat_->revision;
        for(unsigned i=0;i<8;++i)assert(a.session_.applyChatReaction(reacted,i?100+i:(host?0:a.session_.chatIdentity_),ChatReaction(i%CHAT_REACTIONS+1)));
        a.chatScroll_=0;shot(a,"chat-reactions-"+std::to_string(host));
        a.chatReactionId_=reacted;a.chatReactionY_=40;shot(a,"chat-reaction-picker-"+std::to_string(host));a.chatReactionId_=0;
        a.chatCompose_=true;std::memset(a.chatDraft_,'W',CHAT_LIMIT);a.chatDraft_[CHAT_LIMIT]=0;shot(a,"chat-compose-"+std::to_string(host));a.chatCompose_=a.chatOpen_=false;
        a.chatToast_=a.session_.chatSerial();a.chatToastAt_=a.now_;shot(a,"chat-toast-"+std::to_string(host));a.chatToast_=0;
        for(unsigned m=0;m<MODE_COUNT;++m){auto& s=a.session_;s.gameMode_=GameMode(m);
            const auto modePath="build/layout-audit/mode-"+std::to_string(m)+".bin";
#ifdef GARTIC_GUEST
            std::array<uint8_t,MODE_PROGRAM_BYTES> program{};std::ifstream input(modePath,std::ios::binary);assert(input.read(reinterpret_cast<char*>(program.data()),program.size()));assert(s.modeProgram_.load(program.data(),program.size()));
#else
            assert(buildModeProgram(GameMode(m),8,s.settings,s.modeProgram_));std::ofstream output(modePath,std::ios::binary);output.write(reinterpret_cast<const char*>(s.modeProgram_.bytes()),MODE_PROGRAM_BYTES);output.close();
#endif
            a.modeFocus_=uint8_t(m);
            s.modeChoice_=ModeChoice::HostChooses;s.state=State::SelectingMode;shot(a,"mode-grid-"+std::to_string(host)+"-"+std::to_string(m));
            s.modeChoice_=ModeChoice::Vote;shot(a,"mode-vote-"+std::to_string(host)+"-"+std::to_string(m));s.state=State::LoadingMode;shot(a,"mode-load-"+std::to_string(host)+"-"+std::to_string(m));
            for(unsigned stage=0;stage<s.rounds();++stage){s.stage=uint8_t(stage);s.previous.kind=stage?EntryKind::Image:EntryKind::Text;std::strcpy(s.previous.text,"A cat flying a kite above the town");s.state=State::Playing;a.pendingSubmit_=false;a.drawingTools_=false;
                std::memset(a.input_,'W',TEXT_LIMIT);a.input_[TEXT_LIMIT]=0;shot(a,"play-"+std::to_string(host)+"-"+std::to_string(m)+"-"+std::to_string(stage));}
            for(State state:{State::Preparing,State::Sending,State::Waiting,State::CachingResults,State::Reveal,State::LoadingReveal}){s.state=state;s.previous.kind=EntryKind::Image;s.stage=0;s.phase_=Session::Phase::Reveal;
                shot(a,"state-"+std::to_string(host)+"-"+std::to_string(m)+"-"+std::to_string(unsigned(state)));}
        }
        a.session_.state=State::Error;std::strcpy(a.session_.error,"The host has left the room. Please join again.");shot(a,"error-"+std::to_string(host));
    }
#ifndef GARTIC_GUEST
    a.session_.state=State::Offline;a.session_.count=0;a.session_.host=false;a.radio_.roomCount=0;
    for(auto page:{App::Page::Home,App::Page::Modes,App::Page::Help,App::Page::Local,App::Page::DownloadSetup,App::Page::AvatarMenu}){
        a.page_=page;for(int focus=0;focus<3;++focus){a.selected_=focus;shot(a,"menu-"+std::to_string(unsigned(page))+"-"+std::to_string(focus));}}
    a.page_=App::Page::DownloadSetup;a.downloadRoomAvailable_=true;shot(a,"download-reopen");a.downloadRoomAvailable_=false;
    a.page_=App::Page::DownloadTransfer;a.radio_.downloader.target_=7;shot(a,"download-seven");
    a.page_=App::Page::SavedDrawings;shot(a,"gallery-empty");a.drawingStorage_.galleryCount_=3;a.drawingStorage_.galleryPosition_=1;a.drawingStorage_.galleryReady_=true;a.drawingStorage_.galleryAnimation_=true;a.drawingStorage_.galleryFrameCount_=8;a.drawingStorage_.galleryFrameMs_=400;std::strcpy(a.drawingStorage_.filename_,"Animation-0001.gpa");a.galleryPlaying_=true;shot(a,"gallery-animation");
    a.page_=App::Page::PracticeText;std::memset(a.input_,'W',TEXT_LIMIT);a.input_[TEXT_LIMIT]=0;shot(a,"practice-keyboard");
    a.page_=App::Page::PracticeDraw;std::strcpy(a.practicePrompt_,"A cat flying a kite");shot(a,"drawing");a.drawingTools_=true;shot(a,"drawing-tools");a.drawingTools_=false;a.clearDialog_=true;shot(a,"drawing-clear");a.clearDialog_=false;a.drawExitDialog_=true;shot(a,"drawing-exit");a.drawExitDialog_=false;
    a.page_=App::Page::PracticeResult;std::memset(a.practicePrompt_,'W',TEXT_LIMIT);a.practicePrompt_[TEXT_LIMIT]=0;shot(a,"practice-result");
    for(auto page:{App::Page::WiiScan,App::Page::WiiReceive,App::Page::WiiReceived}){a.page_=page;a.radio_.mode=Radio::Mode::WiiScanning;a.radio_.roomCount=0;shot(a,"wii-"+std::to_string(unsigned(page)));}
    a.page_=App::Page::AvatarEditor;a.miiEditor_.begin(a.avatarDraft_);
    for(int tab=0;tab<13;++tab){a.miiEditor_.tab_=tab;for(int controls=0;controls<2;++controls){a.miiEditor_.controls_=controls;shot(a,"mii-"+std::to_string(tab)+"-"+std::to_string(controls));}}
    a.miiExitDialog_=true;shot(a,"mii-exit");a.miiExitDialog_=false;a.page_=App::Page::AvatarGender;a.miiEditor_.stage_=MiiEditor::Stage::Gender;shot(a,"mii-gender");
    room(a,true);a.session_.state=State::Reveal;assert(buildModeProgram(GameMode::Animation,8,a.session_.settings,a.session_.modeProgram_));a.session_.previous.kind=EntryKind::Image;
    a.resultsMenu_=true;shot(a,"results-menu");a.resultsMenu_=false;a.resultNoticeAt_=a.now_;std::strcpy(a.drawingStorage_.message_,"Saved 8 animations (64 frames).");shot(a,"results-saved");
#endif
    issues.close();std::printf("%s layout audit: %u screen pairs, %u violations\n",prefix.c_str(),captures,failures);
    if(!failures)std::printf("PASS %s UI layout: full screen bounds, visible text separation, controls and signal clearance\n",prefix.c_str());
    return failures?1:0;
}

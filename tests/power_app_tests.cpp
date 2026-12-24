#include "fake_radio.hpp"
#include "session_messages.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <memory>
#ifndef GARTIC_GUEST
#include <filesystem>
#endif
using namespace gp;
namespace {
// Every retained frame must match a fresh pass through the real rasterizer.
// Comparing pixels also catches stale UI when no input caused a transition.
void reference(App& app){
    auto pixels=std::make_unique<std::array<uint8_t,256*192*2>>();
    std::memcpy(pixels->data(),app.top.pixels,256*192);
    std::memcpy(pixels->data()+256*192,app.bottom.pixels,256*192);
    app.render();app.renderGuestSignal();
    assert(!std::memcmp(pixels->data(),app.top.pixels,256*192));
    assert(!std::memcmp(pixels->data()+256*192,app.bottom.pixels,256*192));
}
void lobby(App& app){
    app.page_=App::Page::Game;app.session_.beginClient("Guest",1);
    auto& s=app.session_;s.state=State::Lobby;s.slot=1;s.count=2;
    app.radio_.mode=Radio::Mode::Connected;app.radio_.linkSignal=3;
    for(unsigned i=0;i<2;++i){s.players[i].active=true;s.players[i].endpoint=uint8_t(i);
        s.players[i].photoId=presetPhotoId(i);s.photos_[i]=presetPhoto(i);s.photoHave_[i]=true;
        std::strcpy(s.players[i].name,i?"Guest":"Host");}
}
void idleAndInput(){
    fake::reset();auto app=std::make_unique<App>();app->initialize(false);
    assert(app->frame(1,0,0,0,0,0));
    for(unsigned i=1;i<=120;++i){assert(!app->frame(1+i*17,0,0,0,0,0));reference(*app);}
    assert(!app->frame(2100,KEY_DOWN,0,0,0,0,false));
    assert(app->frame(2117,0,0,0,0,0));reference(*app);
    assert(!app->frame(2134,0,0,0,0,0));
    std::puts("PASS idle screen retained for 120 frames; deferred input reaches the next displayed frame with exact reference pixels");
}
void networkAndChat(){
    fake::reset();auto app=std::make_unique<App>();app->initialize(true);lobby(*app);
    auto& a=*app;auto& s=a.session_;
    assert(a.frame(10,0,0,0,0,0));assert(!a.frame(27,0,0,0,0,0));reference(a);
    // ARM7 signal and peer state can change while the player is idle.
    a.radio_.linkSignal=1;assert(a.frame(44,0,0,0,0,0));reference(a);
    s.players[0].ready=true;++s.revision;assert(a.frame(61,0,0,0,0,0));reference(a);
    assert(s.appendChat(1,0,presetPhotoId(0),0,"Host","A new message"));
    assert(a.frame(100,0,0,0,0,0));assert(a.chatToast_);reference(a);
    assert(!a.frame(3580,0,0,0,0,0));reference(a);
    assert(a.frame(3600,0,0,0,0,0));reference(a);
    assert(a.frame(3617,KEY_R,0,0,0,0));reference(a);
    assert(!a.frame(3634,0,0,0,0,0));
    assert(s.applyChatReaction(1,0,ChatReaction::MiddleFinger));assert(a.frame(3651,0,0,0,0,0));reference(a);
    // A stationary hold still opens the reaction picker after its deadline.
    const int y=std::max(40,a.chatMessageTop(1)+30);
    a.frame(3700,KEY_TOUCH,KEY_TOUCH,0,100,y);
    assert(a.frame(4210,0,KEY_TOUCH,0,100,y));assert(a.chatReactionId_==1);reference(a);
    std::puts("PASS idle wireless/chat pixels follow peer changes, signal updates, toast expiry, new reactions and a stationary stylus hold");
}
void clocksAndReveal(){
    fake::reset();auto app=std::make_unique<App>();app->initialize(true);lobby(*app);
    auto& a=*app;auto& s=a.session_;s.state=State::Playing;s.roundStarted_=s.roundTimed_=true;
    s.roundStart_=1;s.deadline_=5001;
    assert(a.frame(101,0,0,0,0,0));reference(a);
    assert(!a.frame(118,0,0,0,0,0));reference(a);
    assert(a.frame(1001,0,0,0,0,0));reference(a);
    // Display acknowledgments must follow a rendered reveal, even when an
    // earlier service-only frame already received it.
    s.state=State::Reveal;s.roundStarted_=s.roundTimed_=false;s.previous.kind=EntryKind::Text;
    std::strcpy(s.previous.text,"Reveal received");++s.revision;s.displayNeedsAck_=true;
    assert(!a.frame(1100,0,0,0,0,0,false));assert(s.displayNeedsAck_);
    assert(a.frame(1117,0,0,0,0,0));assert(!s.displayNeedsAck_ && s.revealReadyPending_);reference(a);
    assert(!a.frame(1134,0,0,0,0,0));reference(a);
    std::puts("PASS displayed countdown seconds update on time; service-only reveal waits for actual drawing before acknowledgment");
}
void submittedCountdown(){
    // Submitting an entry keeps the round's countdown visible while the
    // remaining players finish. It must tick without any input or revision.
    for(State state:{State::Sending,State::Waiting}){
        fake::reset();auto app=std::make_unique<App>();app->initialize(true);lobby(*app);
        auto& a=*app;auto& s=a.session_;s.state=state;s.roundStarted_=s.roundTimed_=true;
        s.roundStart_=1;s.deadline_=5001;
        assert(a.frame(101,0,0,0,0,0));reference(a);
        assert(!a.frame(118,0,0,0,0,0));reference(a);
        const auto revision=s.revision;
        assert(a.frame(1001,0,0,0,0,0));assert(s.revision==revision);reference(a);
        assert(!a.frame(1018,0,0,0,0,0));reference(a);
        assert(a.frame(5001,0,0,0,0,0));assert(s.revision==revision);reference(a);
        assert(!a.frame(5018,0,0,0,0,0));reference(a);
    }
    std::puts("PASS Sending and Waiting countdown seconds and expiry refresh without input or network revisions");
}
#ifndef GARTIC_GUEST
void eightPlayerView(){
    fake::reset();auto app=std::make_unique<App>();app->initialize(false);auto& a=*app;auto& s=a.session_;
    assert(a.radio_.hostMode("Host",false,1));s.beginHost(0x54321,"Host",1);a.page_=App::Page::Game;
    std::array<Radio,7> radios;
    for(auto& radio:radios){assert(radio.scan(false,1));assert(radio.connect(0,1));}
    s.count=8;
    for(unsigned i=0;i<8;++i){s.players[i].active=true;s.players[i].endpoint=uint8_t(i);s.players[i].ready=true;
        s.players[i].photoId=presetPhotoId(i%6);s.photos_[i]=presetPhoto(i%6);s.photoHave_[i]=true;
        s.players[i].signal=3;s.players[i].signalAt=1;std::strcpy(s.players[i].name,"WWWWWWWWWW");}
    assert(a.frame(10,0,0,0,0,0));reference(a);
    // Exercise the maximum snapshot size and the last roster row. Photo
    // readiness can finish independently from the lobby revision counter.
    s.photoHave_[7]=false;assert(a.frame(27,0,0,0,0,0));reference(a);
    s.photoHave_[7]=true;assert(a.frame(44,0,0,0,0,0));reference(a);
    const auto before=s.revision;s.players[7].signal=1;
    assert(a.frame(61,0,0,0,0,0));assert(s.revision==before);reference(a);
    assert(a.frame(sessionwire::SIGNAL_EXPIRY_MS+2,0,0,0,0,0));reference(a);
    std::puts("PASS eight-player maximum render snapshot: last-row photo readiness, independent peer signal changes and stale-signal expiry match fresh pixels");
}
void saveAndGallery(){
    namespace fs=std::filesystem;
    const fs::path root="build/power-app-dynamic";fs::remove_all(root);fs::create_directories(root);
    fake::reset();auto app=std::make_unique<App>();app->initialize(false);auto& a=*app;lobby(a);a.guest_=false;
    auto& s=a.session_;s.state=State::Reveal;s.archive_=new Archive;
    EntryKind kinds[MAX_ROUNDS]{};kinds[0]=kinds[1]=EntryKind::Image;s.archive_->reset(2,2,kinds);
    auto image=std::make_unique<uint8_t[]>(IMAGE_BYTES);
    for(unsigned c=0;c<2;++c)for(unsigned f=0;f<2;++f){std::memset(image.get(),uint8_t(0x11+c+f*0x22),IMAGE_BYTES);
        assert(s.archive_->storeImage(c,f,contributor(c,f,2),image.get(),IMAGE_BYTES));}
    assert(s.archive_->view(0,0,s.previous));a.drawingStorage_.setRoot(root.c_str());
    assert(a.drawingStorage_.beginRound(s.archive_,2,2,400));
    uint32_t now=100;
    for(unsigned i=0;i<100 && a.drawingStorage_.busy();++i){now+=17;a.frame(now,0,0,0,0,0);reference(a);}
    assert(!a.drawingStorage_.busy() && a.drawingStorage_.savedCount()==4);
    assert(!a.frame(now+17,0,0,0,0,0));reference(a);
    // The completion banner expires without any input or network revision.
    now=a.resultNoticeAt_+5000;assert(a.frame(now,0,0,0,0,0));reference(a);
    a.home();a.openDrawingGallery();assert(a.galleryPlaying_ && a.drawingStorage_.galleryFrameCount()==2);
    now+=17;a.galleryFrameAt_=now;assert(a.frame(now,0,0,0,0,0));reference(a);
    assert(!a.frame(now+399,0,0,0,0,0));reference(a);
    assert(a.frame(now+400,0,0,0,0,0));assert(a.drawingStorage_.galleryFrame()==1);reference(a);
    assert(a.frame(now+800,0,0,0,0,0));assert(a.drawingStorage_.galleryFrame()==0);reference(a);
    assert(a.frame(now+817,KEY_X,0,0,0,0));assert(!a.galleryPlaying_);reference(a);
    assert(!a.frame(now+6000,0,0,0,0,0));reference(a);
    assert(a.frame(now+6017,KEY_R,0,0,0,0));assert(a.drawingStorage_.galleryFrame()==1);reference(a);
    fs::remove_all(root);
    std::puts("PASS asynchronous save progress/completion/notice expiry and persisted gallery animation, looping, pause and manual stepping retain exact reference pixels");
}
#endif
}
int main(){idleAndInput();networkAndChat();clocksAndReveal();submittedCountdown();
#ifndef GARTIC_GUEST
eightPlayerView();saveAndGallery();
#endif
}

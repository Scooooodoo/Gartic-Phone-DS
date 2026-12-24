// The actual App must keep input and wireless service live while reusing an
// identical download screen. Changed phases, progress and controls repaint.
#include "fake_radio.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
#include <array>
using namespace gp;
int main(){
    fake::reset();fake::enableDownloads();auto app=std::make_unique<App>();app->initialize(false);
    uint32_t now=0;
    auto step=[&](uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0,bool draw=true){
        now+=17;fake::deliver(now);return app->frame(now,down,held,up,x,y,draw);
    };
    auto tap=[&](int x,int y){step(KEY_TOUCH,KEY_TOUCH,0,x,y);return step(0,0,KEY_TOUCH,x,y);};
    tap(128,40);tap(128,130);assert(tap(128,116));
    assert(fake::downloadAttempts()==1 && app->page_==App::Page::DownloadTransfer);
    std::array<uint8_t,256*192> top,bottom;
    std::memcpy(top.data(),app->top.pixels,top.size());std::memcpy(bottom.data(),app->bottom.pixels,bottom.size());
    for(int i=0;i<120;++i){assert(!step());assert(!std::memcmp(top.data(),app->top.pixels,top.size()));assert(!std::memcmp(bottom.data(),app->bottom.pixels,bottom.size()));}
    assert(app->radio_.changedAtNow_==now); // A cached screen still services wireless every frame.
    assert(app->servicingDownload());
    for(int i=0;i<8;++i){now+=2;app->serviceDownload(now);assert(app->radio_.changedAtNow_==now);}
    assert(!std::memcmp(top.data(),app->top.pixels,top.size()) && !std::memcmp(bottom.data(),app->bottom.pixels,bottom.size()));
    // A state change arriving during a non-drawing service pass must remain
    // pending until a real drawing pass, then reach VRAM through true.
    const uint8_t mac[]={2,0,0,0,0,1};assert(app->radio_.downloader.observe(1,mac));
    assert(!step(0,0,0,0,0,false));assert(step());assert(!step());
    assert(std::memcmp(top.data(),app->top.pixels,top.size()));
    std::puts("PASS download screen reuses identical pixels while wireless ticks continue; connection changes survive non-drawing service and repaint immediately");
    auto& sender=const_cast<DownloadBroadcast::Peer&>(app->radio_.downloader.peer(0)).sender;
    static uint8_t boot[1024]{};write32(boot+0x2c,490);write32(boot+0x3c,490);
    sender.package_.bootstrap=boot;sender.package_.guestSize=1260;
    sender.state=DownloadSender::State::GuestData;sender.position_=126;assert(step());assert(!step());
    std::memcpy(top.data(),app->top.pixels,top.size());sender.position_=630;assert(step());
    assert(std::memcmp(top.data(),app->top.pixels,top.size()));
    // Completing the bytes must also repaint the final-command phase label.
    sender.position_=1259;assert(step());std::memcpy(top.data(),app->top.pixels,top.size());
    sender.position_=1260;assert(step());assert(std::memcmp(top.data(),app->top.pixels,top.size()));
    sender.fail("Fixture failed receiver");app->radio_.downloader.tick(now);assert(step());assert(!step());
    assert(tap(60,136));assert(sender.state!=DownloadSender::State::Error);
    assert(!step());assert(step(KEY_B));assert(app->page_==App::Page::Home);
    assert(!app->servicingDownload());uint32_t stopped=app->radio_.changedAtNow_;
    app->serviceDownload(now+2);assert(app->radio_.changedAtNow_==stopped);
    assert(!step()); // The unchanged home screen is retained too.
    assert(step(KEY_DOWN));assert(app->selected_==1);assert(!step());
    assert(step(KEY_UP));assert(app->selected_==0);
    std::puts("PASS cached download progress, final-command label, failure, retry, cancel and home navigation remain responsive");
    tap(128,40);tap(128,130);tap(128,116);assert(!step());fake::completeDownload(1);
    assert(step());for(int i=0;i<6;++i)step();assert(app->page_==App::Page::Game);
    assert(fake::hasSession(0) && fake::session(0).state==State::Lobby);
    std::puts("PASS cached download automatically tears down and opens its bound game room on delivery");
}

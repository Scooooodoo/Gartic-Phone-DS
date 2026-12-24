// Real App/input, native Mii protocol, renderer and persistence; radio is fake.
#include "fake_radio.hpp"
#include "wii_fixture.hpp"
#include "mii_renderer.hpp"
#include "wireless_ui.hpp"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <fstream>
#include <iterator>
using namespace gp;
static void capture(const App& app,const char* path){
    FILE* f=std::fopen(path,"wb");assert(f);std::fprintf(f,"P6\n256 384\n255\n");uint16_t pal[256];palette(pal);
    for(auto* s:{&app.top,&app.bottom})for(auto p:s->pixels){uint16_t c=pal[p];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,f);}
    std::fclose(f);
}
int main(){
    namespace fs=std::filesystem;fs::path root="build/wii-ui-storage";fs::remove_all(root);fs::create_directories(root);
    fake::reset();fake::configureWii(0,false);
    auto app=std::make_unique<App>();app->miiStorage_.setRoot(root.c_str());app->initialize(false);uint32_t now=1;
    auto step=[&](uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0){now+=17;fake::deliver(now);app->frame(now,down,held,up,x,y);};
    auto tap=[&](int x,int y){step(KEY_TOUCH,KEY_TOUCH,0,x,y);step(0,0,KEY_TOUCH,x,y);};
    auto open=[&]{if(app->page_==App::Page::Home)tap(128,145);assert(app->page_==App::Page::AvatarMenu);tap(128,128);assert(app->page_==App::Page::WiiScan);};
    auto receive=[&](unsigned seq,unsigned cmd){auto p=testWiiPacket(uint8_t(seq),uint8_t(cmd));assert(fake::wiiRadio().wii.input(p.data(),p.size(),1,now));step();};
    auto join=[&]{tap(128,62);assert(app->page_==App::Page::WiiReceive);assert(fake::wiiRadio().mode==Radio::Mode::WiiConnecting);fake::associateWii(now);step();receive(2,0xd0);};
    auto complete=[&]{receive(4,0x10);receive(6,0x30);receive(8,0x50);receive(10,0xd0);assert(app->page_==App::Page::WiiReceived);};
    auto captured=[&](const char* name){std::ifstream f(root/"received"/name,std::ios::binary);return std::vector<uint8_t>(std::istreambuf_iterator<char>(f),{});};
    // Independently stated clockwise cell order; the center is never a chase step.
    constexpr unsigned expectedDot[]={0,1,2,5,8,7,6,3};
    for(unsigned lap=0;lap<3;++lap)for(unsigned phase=0;phase<8;++phase){
        for(unsigned i=0;i<9;++i){const unsigned age=connectionDotAge(i,(lap*8+phase)*100);
            assert((age==0)==(i==expectedDot[phase]));assert((age==8)==(i==4));}
    }
    // Import starts wireless directly. Empty discovery has no file-import route.
    open();assert(!app->radio_.roomCount);capture(*app,"build/wii_searching.ppm");
    // The reference has six individually centered lines, rather than a
    // seven-line paragraph sharing one left edge. Inspect the rendered ink.
    for(unsigned line=0;line<6;++line){
        int left=256,right=-1;unsigned ink=0;
        for(unsigned y=29+line*14;y<41+line*14;++y)for(int x=12;x<244;++x)
            if(app->bottom.pixels[y*256+x]==Ink){left=std::min(left,x);right=std::max(right,x);++ink;}
        assert(ink>120 && right-left>=165 && right-left<=192);
        assert(std::abs(left+right-255)<=4);
    }
    for(unsigned y=113;y<135;++y)for(unsigned x=12;x<244;++x)assert(app->bottom.pixels[y*256+x]!=Ink);
    std::vector<uint8_t> top(app->top.pixels,app->top.pixels+256*192),bottom(app->bottom.pixels,app->bottom.pixels+256*192);
    now+=100;step();assert(!std::memcmp(top.data(),app->top.pixels,top.size()));
    unsigned changed=0;for(int i=0;i<256*192;++i)if(bottom[i]!=app->bottom.pixels[i]){++changed;assert(i%256>=221 && i%256<232 && i/256>=143 && i/256<154);}assert(changed);
    tap(128,108);step(KEY_A);assert(app->page_==App::Page::WiiScan);
    tap(128,175);assert(app->page_==App::Page::AvatarMenu && fake::wiiRadio().mode==Radio::Mode::Off);open();
    fake::announceWii(1);step();capture(*app,"build/wii_choose.ppm");
    tap(128,62);assert(app->page_==App::Page::WiiReceive && app->radio_.mode==Radio::Mode::WiiConnecting);capture(*app,"build/wii_connecting.ppm");
    // Association alone is not the completed name exchange.
    fake::associateWii(now);step();assert(app->radio_.wii.stage==WiiMiiReceiver::Stage::Nickname);receive(2,0xd0);
    assert(app->radio_.wii.stage==WiiMiiReceiver::Stage::Waiting && !app->wiiLinkAcknowledged_);capture(*app,"build/wii_connected.ppm");
    for(unsigned level=0;level<4;++level){
        app->radio_.wiiInfo.signalLevel=uint8_t(level);step();
        for(unsigned bar=0;bar<3;++bar)assert(app->top.pixels[(14-int(bar)*3)*256+8+bar*3]==(bar<level?2:9));
    }
    for(int i=0;i<60;++i){step();}assert(app->radio_.mode==Radio::Mode::WiiConnected);
    tap(128,175);assert(app->page_==App::Page::WiiReceive); // no invisible Cancel below the connection OK
    tap(128,143);assert(app->wiiLinkAcknowledged_);capture(*app,"build/wii_waiting.ppm");
    receive(4,0x10);capture(*app,"build/wii_receiving.ppm");receive(6,0x30);receive(8,0x50);
    tap(128,175);step(KEY_B);assert(app->page_==App::Page::WiiReceive); // final acknowledgment stays protected
    // A touch started on the old page cannot dismiss the received confirmation.
    step(KEY_TOUCH,KEY_TOUCH,0,128,143);
    auto end=testWiiPacket(10,0xd0);assert(app->radio_.wii.input(end.data(),end.size(),1,now));step(KEY_A);
    assert(app->page_==App::Page::WiiReceived && app->radio_.mode==Radio::Mode::Off);
    step(0,0,KEY_TOUCH,128,143);assert(app->page_==App::Page::WiiReceived);capture(*app,"build/wii_received.ppm");
    auto raw=testWirelessMii();Avatar expected;assert(importWiiMiiWireless(raw.data(),raw.size(),expected));
    assert(!std::memcmp(&app->avatarDraft_,&expected,sizeof(expected)));assert(app->profilePreviewReady_ && app->draftHead_);
    assert(std::memcmp(&app->avatar_,&expected,sizeof(expected)) && !fs::exists(root/"profile.gpm"));
    assert(captured("Mii-001.wireless.bin")==raw);uint8_t standard[74];assert(normalizeWiiMiiWireless(raw.data(),raw.size(),standard));assert(captured("Mii-001.mii")==std::vector<uint8_t>(standard,standard+74));
    for(int i=0;i<10;++i){step();}assert(!fs::exists(root/"received/Mii-002.mii"));
    tap(128,143);assert(app->page_==App::Page::AvatarEditor);capture(*app,"build/wii_import_preview.ppm");
    tap(244,10);assert(app->page_==App::Page::AvatarEditor && !app->miiExitDialog_); // removed back button
    tap(221,182);assert(app->miiExitDialog_);capture(*app,"build/mii_exit_dialog.ppm");
    Avatar draft=app->avatarDraft_;const auto tab=app->miiEditor_.tab();
    tap(17,74);step(KEY_RIGHT|KEY_R|KEY_Y|KEY_START);assert(app->miiExitDialog_ && app->miiEditor_.tab()==tab && !std::memcmp(&draft,&app->avatarDraft_,sizeof(draft)));
    tap(128,142);assert(!app->miiExitDialog_ && app->page_==App::Page::AvatarEditor && !std::memcmp(&draft,&app->avatarDraft_,sizeof(draft))); // Cancel keeps edits
    step(KEY_B);assert(app->miiExitDialog_);step(KEY_B);assert(!app->miiExitDialog_ && app->page_==App::Page::AvatarEditor);
    step(KEY_START);assert(app->miiExitDialog_);tap(128,108);assert(app->page_==App::Page::AvatarMenu && !fs::exists(root/"profile.gpm"));
    assert(!std::memcmp(&app->avatarDraft_,&app->avatar_,sizeof(Avatar)));
    // Receive while the connection OK is untouched. Protocol must not pause.
    open();join();assert(!app->wiiLinkAcknowledged_);complete();assert(!app->wiiLinkAcknowledged_);
    assert(!fs::exists(root/"profile.gpm"));tap(128,143);tap(221,182);assert(app->miiExitDialog_ && !fs::exists(root/"profile.gpm"));tap(128,74);
    assert(app->page_==App::Page::Home && !std::memcmp(&app->avatar_,&expected,sizeof(expected)));
    Avatar loaded;MiiPhoto photo;assert(app->miiStorage_.load(loaded,photo) && !std::memcmp(&loaded,&expected,sizeof(expected)));
    assert(photoHash(photo)==photoHash(app->photo_) && fs::file_size(root/"Mii.bmp")==1078+MII_PHOTO_PIXELS);
    // Cancel does not overwrite the saved profile, and retry discards old radio state.
    open();join();tap(128,143);tap(128,175);assert(app->page_==App::Page::AvatarMenu && app->radio_.mode==Radio::Mode::Off);
    open();join();auto bad=testWiiPacket(4,0x10,2,true);assert(app->radio_.wii.input(bad.data(),bad.size(),1,now));step();receive(6,0x30);receive(8,0x50);receive(10,0xd0);
    assert(app->page_==App::Page::WiiReceive && app->radio_.mode==Radio::Mode::Error);capture(*app,"build/wii_import_rejected.ppm");
    assert(captured("Mii-003.wireless.bin")==std::vector<uint8_t>(bad.begin()+6,bad.begin()+80));
    auto bytes=captured("Mii-003.txt");std::string diagnostic(bytes.begin(),bytes.end());assert(diagnostic.find("Hair: 127")!=std::string::npos);
    for(int i=0;i<10;++i){step();}assert(!fs::exists(root/"received/Mii-004.mii"));
    tap(128,143);assert(app->page_==App::Page::WiiScan && app->radio_.wii.stage==WiiMiiReceiver::Stage::Off && !app->wiiLinkAcknowledged_);
    fake::announceWii(4);step();for(int i=0;i<3;++i)step(KEY_DOWN);assert(app->selected_==3);capture(*app,"build/wii_choose_page2.ppm");
    step(KEY_A);assert(app->page_==App::Page::WiiReceive && !std::strcmp(app->wiiPeerName_,"Wii 4"));step(KEY_B);assert(app->page_==App::Page::AvatarMenu);
    assert(app->miiStorage_.load(loaded,photo) && !std::memcmp(&loaded,&expected,sizeof(expected)));
    // All exit paths preserve the current saved portrait unless Save is chosen.
    tap(128,146);tap(128,42);tap(expected.body?78:178,95);assert(app->avatarDraft_.body==(expected.body^1));step(KEY_B);
    step(KEY_DOWN);assert(app->miiExitChoice_==1);step(KEY_A);assert(app->page_==App::Page::AvatarMenu && !app->miiExitDialog_);
    assert(!std::memcmp(&app->avatar_,&expected,sizeof(expected)));assert(app->miiStorage_.load(loaded,photo) && !std::memcmp(&loaded,&expected,sizeof(expected)));
    tap(128,42);step(KEY_B);step(KEY_UP);assert(app->miiExitChoice_==2);step(KEY_A);assert(app->page_==App::Page::AvatarEditor && !app->miiExitDialog_);
    step(KEY_B);step(KEY_DOWN);step(KEY_A);assert(app->page_==App::Page::AvatarMenu);
    fs::remove_all(root);fake::configureWii(1);
    std::puts("PASS Wii import flow: direct wireless search, animated search, user selection, association/name handshake, connected OK, waiting and received-Mii OK");
    std::puts("PASS Wii receipt remains active behind confirmation, no Wii-close wait, stale touch/A cannot skip received screen, final exchange protected");
    std::puts("PASS Wii capture/save: exact valid/rejected records exported once, field diagnostics, cancel/retry cleanup, four-Wii selection and profile/photo/BMP preserved");
    std::puts("PASS Mii exit dialog: single Exit button, B/START entry, Save, Continue without saving, Cancel, D-pad focus and blocked underlying controls");
    std::puts("PASS wireless UI: six independently centered reference lines, eight-cell clockwise chase, independent center and four visible bar levels");
}

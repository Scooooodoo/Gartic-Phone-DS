#include "fake_radio.hpp"
#include "drawing_ui.hpp"
#include "mii_selection.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
using namespace gp;
static void capture(const App& app,const char* name){
    std::string path=std::string("build/v0814-")+name+".ppm";FILE* f=std::fopen(path.c_str(),"wb");assert(f);
    std::fprintf(f,"P6\n256 384\n255\n");uint16_t colors[256];palette(colors);
    for(const Screen* s:{&app.top,&app.bottom})for(uint8_t pixel:s->pixels){const uint16_t c=colors[pixel];
        const uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};assert(std::fwrite(rgb,1,3,f)==3);}
    std::fclose(f);
}
static void common(){
    auto a=std::make_unique<Screen>(),b=std::make_unique<Screen>();
    const char* sample="Connected to Wii 123!";a->clear(Panel);b->clear(Panel);
    a->label(10,20,sample,TextStyle::Small);b->label(10,20,sample,TextStyle::Body);
    assert(Screen::measure(sample)==Screen::measure(sample,TextStyle::Body));assert(!std::memcmp(a->pixels,b->pixels,sizeof(a->pixels)));
    uint16_t colors[256];palette(colors);constexpr int expected[16][3]={{255,255,255},{20,24,36},{45,95,225},{242,135,36},{239,207,58},{142,75,202},{214,66,85},{50,155,110},{165,174,193},{100,66,44},{245,142,181},{60,190,208},{31,51,122},{138,185,248},{237,214,181},{88,91,111}};
    for(int i=0;i<16;++i)assert(colors[i+1]==((expected[i][0]>>3)|((expected[i][1]>>3)<<5)|((expected[i][2]>>3)<<10)));
    for(unsigned i=ConnectionBase;i<ConnectionBase+16;++i)assert(((colors[i]>>10)&31)>((colors[i]>>5)&31));
    for(const char* label:{"Back","BACK","Cancel","CANCEL"}){a->clear(Panel);a->button(10,10,200,28,label);assert(a->pixels[14*256+20]==ConnectionLight && a->pixels[33*256+20]==ConnectionMid);}
    a->backdrop(true,true);assert(a->pixels[0]==ConnectionBase);a->centerLabel(178,"Footer",TextStyle::Small,Muted);
    unsigned ink=0;for(int y=178;y<190;++y)for(int x=90;x<166;++x)ink+=a->pixels[y*256+x]==Muted;assert(ink>25);
    a->clear(Panel);std::string longText(116,'W');longText+=" xyz";a->textBox(10,8,longText.c_str(),216,39);
    for(int y=47;y<54;++y)for(int x=0;x<256;++x)assert(a->pixels[y*256+x]==Panel);
#ifndef GARTIC_GUEST
    a->clear(Panel);miiselection::button(*a,10,10,200,28,"Cancel",true);
    assert(a->pixels[14*256+20]==miiselection::Fill && a->pixels[33*256+20]==miiselection::Fill);
#endif
    std::puts("PASS blue UI: shared readable body font, contrasting Back/Cancel buttons, footer bounds, bounded long text fields and unchanged drawing palette");
}
int main(){
    common();fake::reset();auto app=std::make_unique<App>();uint32_t now=1;
    auto step=[&](uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0){now+=17;fake::deliver(now);app->frame(now,down,held,up,x,y);};
    auto tap=[&](int x,int y){step(KEY_TOUCH,KEY_TOUCH,0,x,y);step(0,0,KEY_TOUCH,x,y);};
#ifdef GARTIC_GUEST
    app->initialize(true);capture(*app,"guest-name");step(KEY_START);assert(app->page_==App::Page::Presets);capture(*app,"guest-presets");
    assert(app->bottom.pixels[170*256+20]==ConnectionLight);
    tap(48,175);assert(app->page_==App::Page::Name);step(KEY_START);assert(app->page_==App::Page::Presets);
    std::puts("PASS Download Play UI: refreshed name/preset screens, original keyboard and preset controls, blue Back button");
#else
    namespace fs=std::filesystem;fs::create_directories("build/ui-refresh-data");app->miiStorage_.setRoot("build/ui-refresh-data");app->initialize(false);
    std::strcpy(app->name_,"Player 123");app->notice_[0]=0;
    for(int selected=0;selected<3;++selected){
        app->selected_=selected;app->render();
        const auto first=app->bottom;
        app->render();
        assert(!std::memcmp(first.pixels,app->bottom.pixels,sizeof(first.pixels)));
    }
    capture(*app,"home");app->selected_=0;step(KEY_A);assert(app->page_==App::Page::Modes);capture(*app,"multiplayer");tap(215,179);assert(app->page_==App::Page::Help);capture(*app,"help");
    for(const char* line:{"Open Gartic Phone DS","on each console.","One player selects Host a game.","pick the host, then choose Ready.","Guests: open DS Download Play.","On a 3DS, select Nintendo DS.","Pick an avatar, then Ready."})assert(Screen::measure(line,TextStyle::Body)<=198);
    tap(128,170);assert(app->page_==App::Page::Modes);step(KEY_A);assert(app->page_==App::Page::Local);capture(*app,"local");step(KEY_B);step(KEY_DOWN);step(KEY_A);assert(app->page_==App::Page::DownloadSetup);capture(*app,"download-setup");
    app->home();app->selected_=2;step(KEY_A);assert(app->page_==App::Page::AvatarMenu);capture(*app,"mii-menu");tap(128,86);assert(app->page_==App::Page::Presets);capture(*app,"presets");step(KEY_B);fake::configureWii(0,false);tap(128,128);assert(app->page_==App::Page::WiiScan);capture(*app,"wii-import");step(KEY_B);
    auto footer=[&](const Screen& screen){unsigned ink=0;for(int y=174;y<190;++y)for(int x=8;x<248;++x)ink+=screen.pixels[y*256+x]==Muted;assert(ink>50);};
    app->home();app->drawingStorage_.setRoot("build/ui-refresh-data/drawings");app->openDrawingGallery();app->renderDrawingGallery();footer(app->bottom);capture(*app,"gallery");
    app->session_.host=true;app->session_.count=8;app->renderCache();footer(app->bottom);capture(*app,"result-cache");
    app->session_.previous.kind=EntryKind::None;app->drawDrawingHeader(false);footer(app->top);
    app->modeFocus_=0;app->renderModeSelection();capture(*app,"mode-grid");
    std::string prompt(120,'W');drawingui::heading(app->top,prompt.c_str(),true,1,8,false,0,120,0,2,0,false);app->drawKeyboard();capture(*app,"long-prompt");
    app->page_=App::Page::PracticeText;std::memset(app->input_,'W',TEXT_LIMIT);app->input_[TEXT_LIMIT]=0;app->drawKeyboard();
    for(int y=49;y<54;++y)for(int x=0;x<256;++x)assert(app->bottom.pixels[y*256+x]!=Ink);
    capture(*app,"long-keyboard");
    std::puts("PASS public home rendering is deterministic for each focus state");
    std::puts("PASS revised connection guide: all instructional lines fit, Local/Download Play navigation and Back input preserved; menu, Mii, preset, import, mode-grid and long-input render captures");
#endif
}

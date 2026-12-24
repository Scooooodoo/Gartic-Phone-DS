// Desktop workload comparison using the production controller and rasterizer.
// CPU time and requested framebuffer copies are proxies, not DS power readings.
#include "fake_radio.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>

using namespace gp;
namespace {
constexpr unsigned Frames=3600;
struct Group {
    std::array<std::unique_ptr<App>,2> apps;
    uint32_t now=1;
    Group(){fake::reset();std::srand(1);for(auto& a:apps){a=std::make_unique<App>();a->initialize(false);}}
    unsigned step(uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0){
        now+=17;fake::deliver(now);unsigned draws=0;
        for(unsigned i=0;i<apps.size();++i)draws+=apps[i]->frame(now,i?0:down,i?0:held,i?0:up,x,y);
        return draws;
    }
    template<class P>void until(P predicate){for(unsigned n=0;n<12000;++n){if(predicate())return;step();}assert(false && "benchmark setup timeout");}
    void room(){
        auto& h=*apps[0];h.page_=App::Page::Game;
        assert(h.radio_.hostMode("Host",false,now));h.session_.setPhoto(presetPhoto(0));h.session_.beginHost(0x285175,"Host",now);step();
        auto& g=*apps[1];g.guestProfileReady_=true;g.session_.setPhoto(presetPhoto(0));
        assert(g.radio_.scan(false,now));assert(g.radio_.connect(0,now));g.page_=App::Page::Linking;
        until([&]{return h.session_.count==2 && g.session_.state==State::Lobby && h.session_.photosReady() && g.session_.photosReady();});
        g.session_.setReady(true);until([&]{return h.session_.canStart();});
        // Let initial photo/clock messages settle before counting idle work.
        for(unsigned i=0;i<180;++i)step();
    }
};
uint32_t pixels(const App& app){
    uint32_t hash=2166136261u;
    for(const auto* s:{&app.top,&app.bottom})for(unsigned i=0;i<sizeof(s->pixels);++i){
        // The release label intentionally changes; compare all other pixels.
        if(app.page_==App::Page::Home && s==&app.bottom && i/256>=173 && i/256<185 && i%256>=199)continue;
        hash=(hash^s->pixels[i])*16777619u;
    }
    return hash;
}
void bench(const char* name,unsigned variant){
    Group g;auto& a=*g.apps[0];
#ifdef GARTIC_GUEST
    if(variant==0)for(auto& app:g.apps)app->selectPreset();
#endif
    if(variant==3 || variant==4){g.room();
        if(variant==4){assert(a.session_.setSettings(120,120));g.until([&]{return a.session_.canStart();});assert(a.session_.start());g.until([&]{return a.session_.state==State::Playing && g.apps[1]->session_.state==State::Playing;});}
    }else if(variant==1){for(auto& app:g.apps)app->editName();}
    else if(variant==2 || variant==5){
        for(auto& app:g.apps){
#ifdef GARTIC_GUEST
            app->page_=App::Page::Game;app->session_.state=State::Playing;app->session_.stage=1;app->session_.count=2;
            app->session_.previous.kind=EntryKind::Text;std::snprintf(app->session_.previous.text,TEXT_LIMIT+1,"Draw a cat");
#else
            app->page_=App::Page::PracticeDraw;
#endif
        }
    }
    unsigned draws=0;uint32_t trace=2166136261u;
    const std::clock_t start=std::clock();
    for(unsigned i=0;i<Frames;++i){
        if(variant==5){const bool begin=i%60==0,end=i%60==59;draws+=g.step(begin?KEY_TOUCH:0,end?0:KEY_TOUCH,end?KEY_TOUCH:0,8+int(i%240),30+int(i%90));}
        else draws+=g.step();
        // Sparse pixel samples also check the two versions display the same workload.
        if(i%60==0)for(const auto& app:g.apps)trace=(trace^pixels(*app))*16777619u;
    }
    const double ms=1000.0*double(std::clock()-start)/CLOCKS_PER_SEC;
    std::printf("{\"scenario\":\"%s\",\"frames\":%u,\"redraws\":%u,\"copy_bytes\":%llu,\"cpu_ms\":%.3f,\"pixel_trace\":%u}\n",name,Frames*2,draws,static_cast<unsigned long long>(draws)*sizeof(a.top.pixels)*2,ms,trace);
}
}
int main(){
#ifdef GARTIC_GUEST
    bench("preset_idle",0);
#else
    bench("home_idle",0);
#endif
    bench("name_idle",1);bench("canvas_idle",2);
    bench("lobby_idle",3);bench("timed_writing",4);bench("active_drawing",5);
}

// Functional touch/button coverage of the production drawing controller.
#include "fake_radio.hpp"
#include "drawing_ui.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <memory>

using namespace gp;
struct Drawing {
    std::unique_ptr<App> app;
    uint32_t now=1;
    Drawing(){
        fake::reset();app=std::make_unique<App>();app->initialize(false);
#ifdef GARTIC_GUEST
        // The limited runtime has no practice entry point. Supply the task
        // normally received from its host, then use the actual App frame loop.
        app->page_=App::Page::Game;app->session_.state=State::Playing;
        app->session_.stage=1;app->session_.count=2;
        app->session_.previous.kind=EntryKind::Text;
        std::strcpy(app->session_.previous.text,"A cat flying a kite");step();
#else
        key(KEY_Y);key(KEY_START);assert(app->page_==App::Page::PracticeDraw);
#endif
    }
    void step(uint32_t down=0,uint32_t held=0,uint32_t up=0,int x=0,int y=0){
        now+=17;fake::deliver(now);app->frame(now,down,held,up,x,y);
    }
    void key(uint32_t down){step(down);}
    void tap(int x,int y){step(KEY_TOUCH,KEY_TOUCH,0,x,y);step(0,0,KEY_TOUCH,x,y);}
    void tap(const drawingui::Rect& r){tap(r.x+r.w/2,r.y+r.h/2);}
    void stroke(int x,int y,int xx,int yy){step(KEY_TOUCH,KEY_TOUCH,0,x,y);step(0,KEY_TOUCH,0,xx,yy);step(0,0,KEY_TOUCH,xx,yy);}
    auto pixels(){std::array<uint8_t,PIXELS> result{};std::memcpy(result.data(),app->canvas_.pixels,PIXELS);return result;}
    void unchanged(const std::array<uint8_t,PIXELS>& before,int history){assert(pixels()==before);assert(app->canvas_.undoCount()==history);}
};
int main(){
    {
        Drawing d;
        for(int color=0;color<16;++color){
            const auto before=d.pixels();int history=d.app->canvas_.undoCount();
            d.tap(drawingui::Tools);assert(d.app->drawingTools_);
            d.tap(drawingui::swatch(color));assert(!d.app->drawingTools_ && d.app->color_==color && !d.app->erasing_);
            d.unchanged(before,history);
            for(int size=0;size<3;++size){
                d.key(KEY_X);d.tap(drawingui::brush(size));assert(d.app->widthIndex_==size && !d.app->drawingTools_);
                int x=10+color*15,y=20+size*30;d.stroke(x,y,x+4,y+5);
                assert(d.app->canvas_.pixels[y*WIDTH+x]==color);
                assert(d.app->canvas_.pixels[(y+5)*WIDTH+x+4]==color);
                assert(!d.app->stroke_ && !d.app->pointValid_);
            }
        }
        std::puts("PASS drawing: all 16 colors and three brush widths through actual touch input, with no palette marks or lost releases");
        auto before=d.pixels();int history=d.app->canvas_.undoCount();
        d.key(KEY_X);d.stroke(10,10,200,15);d.unchanged(before,history);assert(d.app->drawingTools_);
        d.tap(drawingui::Close);assert(!d.app->drawingTools_);d.unchanged(before,history);
        d.step(KEY_TOUCH,KEY_TOUCH,0,25,176);d.step(0,KEY_TOUCH,0,50,100);d.step(0,0,KEY_TOUCH,50,100);
        d.unchanged(before,history);assert(!d.app->drawingTools_);
        d.key(KEY_X);d.key(KEY_LEFT);assert(d.app->color_==14);d.key(KEY_DOWN);assert(d.app->color_==6);
        d.key(KEY_R);assert(d.app->widthIndex_==0);d.key(KEY_A);assert(!d.app->drawingTools_);
        d.unchanged(before,history);
        std::puts("PASS drawing: palette dismiss, D-pad color selection, brush shortcut, and toolbar-to-canvas drags preserve pixels and undo history");
    }
    {
        Drawing d;d.tap(drawingui::Tools);d.tap(drawingui::swatch(12));d.stroke(100,70,110,70);
        auto colored=d.pixels();d.tap(drawingui::Eraser);assert(d.app->erasing_ && d.app->color_==12);
        d.stroke(100,70,110,70);assert(d.app->canvas_.pixels[70*WIDTH+105]==0);
        d.tap(drawingui::Undo);assert(d.pixels()==colored);
        d.key(KEY_Y);assert(!d.app->erasing_ && d.app->color_==12);
        d.stroke(120,80,125,80);assert(d.app->canvas_.pixels[80*WIDTH+122]==12);
        colored=d.pixels();int history=d.app->canvas_.undoCount();
        d.tap(drawingui::Clear);assert(d.app->clearDialog_ && !d.app->drawingConfirm_);
        d.stroke(10,10,200,30);d.tap(drawingui::Eraser);d.unchanged(colored,history);
        assert(d.app->clearDialog_ && !d.app->erasing_);
        d.key(KEY_A);assert(!d.app->clearDialog_);d.unchanged(colored,history);
        d.tap(drawingui::Clear);d.tap(drawingui::Confirm);assert(!d.app->clearDialog_);
        for(auto color:d.pixels())assert(!color);
        d.key(KEY_L);assert(d.pixels()==colored);
        d.tap(drawingui::Clear);d.key(KEY_RIGHT);d.key(KEY_B);assert(d.pixels()==colored);
        std::puts("PASS drawing: eraser retains pen color; undo restores erased/cleared strokes; clear defaults to Cancel and blocks underlying tools");
    }
    {
        Drawing d;d.key(KEY_X);d.key(KEY_B);assert(!d.app->drawingTools_ && !d.app->drawExitDialog_);
        d.key(KEY_B);assert(d.app->drawExitDialog_ && !d.app->drawingConfirm_);
        d.tap(drawingui::Done);assert(d.app->drawExitDialog_ && !d.app->pendingSubmit_);
        d.key(KEY_A);assert(!d.app->drawExitDialog_);
        d.key(KEY_B);d.tap(drawingui::Cancel);assert(!d.app->drawExitDialog_);
        d.key(KEY_SELECT);assert(d.app->drawExitDialog_);d.tap(drawingui::Confirm);
#ifdef GARTIC_GUEST
        assert(d.app->session_.state==State::Error);
#else
        assert(d.app->page_==App::Page::Home);
#endif
        std::puts("PASS drawing: B/Select use a cancel-first exit dialog; hidden Done never submits, and explicit Leave closes the drawing");
    }
    {
        Drawing d;d.app->widthIndex_=0;d.stroke(0,0,255,159);
        assert(d.app->canvas_.pixels[0]==1 && d.app->canvas_.pixels[PIXELS-1]==1);
        d.step(KEY_TOUCH,KEY_TOUCH,0,20,20);d.step(0,KEY_TOUCH,0,40,180);d.step(0,KEY_TOUCH,0,80,20);d.step(0,0,KEY_TOUCH,80,20);
        assert(!d.app->canvas_.pixels[20*WIDTH+50]); // No bridge through the toolbar.
        // The entire canvas is visible while drawing; the guest status badge
        // returns after release without entering the stored image.
        d.step(KEY_TOUCH,KEY_TOUCH,0,0,0);
        for(int i=0;i<PIXELS;++i)assert(d.app->bottom.pixels[i]==d.app->canvas_.pixels[i]+1);
        d.step(0,0,KEY_TOUCH,0,0);
#ifndef GARTIC_GUEST
        auto before=d.pixels();d.tap(drawingui::Done);assert(d.app->page_==App::Page::PracticeResult);
        std::array<uint8_t,PIXELS> decoded{};unpackImage(d.app->packed_,decoded.data());assert(before==decoded);
        d.key(KEY_A);d.key(KEY_START);assert(d.app->page_==App::Page::PracticeDraw && !d.app->drawingTools_ && !d.app->erasing_);
        for(auto color:d.pixels())assert(!color);
#endif
        std::puts("PASS drawing: all 256x160 canvas pixels remain editable and display unchanged; toolbar crossings do not bridge strokes; packed image format stays intact");
    }
    {
        for(int overlay=0;overlay<3;++overlay){
            Drawing d;d.stroke(80,60,120,80);const auto before=d.pixels();
            // A host-synchronized client deadline is independent of the open
            // panel. Transport delivery is covered by the multiplayer suite.
            auto& s=d.app->session_;d.app->page_=App::Page::Game;s.state=State::Playing;
            s.host=false;s.stage=1;s.count=2;s.roundStarted_=s.roundTimed_=true;
            s.roundStart_=d.now;s.deadline_=d.now+1000;
            if(overlay==0)d.key(KEY_X);
            else if(overlay==1)d.tap(drawingui::Clear);
            else d.key(KEY_B);
            s.deadline_=d.now+10;d.step(KEY_A);
            assert(!d.app->drawingTools_ && !d.app->clearDialog_ && !d.app->drawExitDialog_);
            assert(d.pixels()==before && s.state!=State::Error);
            assert(d.app->pendingSubmit_ || s.state==State::Sending);
            std::array<uint8_t,PIXELS> decoded{};unpackImage(d.app->packed_,decoded.data());assert(decoded==before);
        }
        std::puts("PASS drawing: shared deadline closes tools, clear and leave dialogs and submits the original canvas even with a simultaneous confirm press");
    }
}

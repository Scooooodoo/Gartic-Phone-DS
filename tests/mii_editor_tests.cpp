#include "mii_editor.hpp"
#include "mii_renderer.hpp"
#include <nds.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <memory>
#include <set>
#include <utility>
#include <vector>
using namespace gp;
struct Editor {
    Avatar a; // Neutral editor fixture, independent of the six guest presets.
    MiiEditor ui;
    Editor(){ui.begin(a);}
    MiiEditor::Action key(uint32_t k){return ui.input(a,k,0,false,0,0,0,0);}
    MiiEditor::Action tap(int x,int y){ui.input(a,KEY_TOUCH,KEY_TOUCH,false,x,y,x,y);return ui.input(a,0,0,true,x,y,x,y);}
    void category(int n){tap(17,11+n*21);}
    uint8_t selected(int tab)const{switch(tab){case 2:return a.face;case 3:return a.feature;case 4:return a.hair;case 5:return a.brows;case 6:return a.eyes;case 7:return a.nose;case 8:return a.mouth;case 9:return a.glasses;case 10:return a.mustache;case 11:return a.beard;case 12:return a.mole;default:return a.shirt;}}
};
static void capture(Editor& e,const char* name){
    auto top=std::make_unique<Screen>(),bottom=std::make_unique<Screen>();MiiPhoto photo;assert(renderMiiPhoto(e.a,photo));auto head=std::make_unique<MiiHead>();assert(renderMiiHead(e.a,*head));e.ui.draw(*top,*bottom,e.a,photo,head.get());
    char path[160];std::snprintf(path,sizeof(path),"build/mii_menu_%s.ppm",name);FILE* f=std::fopen(path,"wb");assert(f);std::fprintf(f,"P6\n256 384\n255\n");uint16_t pal[256];palette(pal);
    for(auto* screen:{top.get(),bottom.get()})for(auto p:screen->pixels){uint16_t c=pal[p];uint8_t rgb[]={uint8_t((c&31)*255/31),uint8_t(((c>>5)&31)*255/31),uint8_t(((c>>10)&31)*255/31)};std::fwrite(rgb,1,3,f);}
    std::fclose(f);
}
static void openTab(Editor& e,int tab){
    if(tab==2||tab==3){e.category(0);if(tab==3)e.tap(127,10);}
    else if(tab>=4&&tab<=8)e.category(tab-3);
    else if(tab>=9&&tab<=12){e.category(6);if(tab==10)e.tap(127,10);if(tab==12)e.tap(77,30);if(tab==11)e.tap(127,30);}
    else{e.category(7);if(tab==13)e.tap(145,10);}
    assert(e.ui.tab()==tab);
}
static void allChoices(){
    Editor e;auto top=std::make_unique<Screen>(),bottom=std::make_unique<Screen>();
    for(int tab=2;tab<=13;++tab){openTab(e,tab);std::set<int> visited;
        for(unsigned pos=0;pos<MiiEditor::count(tab);++pos){
            int page=int(pos/12);while(e.ui.page()!=page)e.key(KEY_X);
            int cols=tab==2?2:3,slot=int(pos%12),row=tab>=9&&tab<=12?1:0;
            if(tab==10 || tab==11)e.tap(76+slot%2*60,78+slot/2*50);
            else if(tab==12)e.tap(72+slot*60,89);
            else e.tap((cols==2?80:59)+(slot%cols)*43,40+(slot/cols+row)*37);
            assert(e.selected(tab)==MiiEditor::style(tab,pos));assert(validAvatar(e.a));visited.insert(e.selected(tab));
            e.ui.draw(*top,*bottom,e.a,presetPhoto(0));
        }
        assert(visited.size()==MiiEditor::count(tab));
    }
    // Fixed checkpoints from the original overlay and the native UI captures.
    assert(MiiEditor::style(4,0)==0 && MiiEditor::style(4,71)==71);
    assert(MiiEditor::style(5,0)==0 && MiiEditor::style(6,0)==0);
    assert(MiiEditor::style(7,0)==0 && MiiEditor::style(8,0)==0);
    std::puts("PASS Public avatar menu: touch reaches all 231 choices in numbered order, including every page and extras subtab");
}
static void controls(){
    Editor e;openTab(e,6);e.a.eyes=0;e.a.eyeRotation=7;e.tap(59,40);assert(e.a.eyeRotation==7); // Same type retains a manual adjustment.
    e.tap(102,40);assert(e.a.eyes==1 && e.a.eyeRotation==neutralEyeRotation(1));
    e.tap(179,120);assert(e.a.eyeColor==5);
    struct Pair{int tab;uint8_t Avatar::*member;int row,low,high;bool reversed;};
    const Pair pairs[]={
        {5,&Avatar::browY,0,3,18,false},{5,&Avatar::browSize,1,0,8,true},{5,&Avatar::browRotation,2,0,11,true},{5,&Avatar::browSpacing,3,0,12,false},
        {6,&Avatar::eyeY,0,0,18,false},{6,&Avatar::eyeSize,1,0,7,true},{6,&Avatar::eyeRotation,2,0,7,true},{6,&Avatar::eyeSpacing,3,0,12,false},
        {7,&Avatar::noseY,0,0,18,false},{7,&Avatar::noseSize,1,0,8,true},
        {8,&Avatar::mouthY,0,0,18,false},{8,&Avatar::mouthSize,1,0,8,true},
        {9,&Avatar::glassesY,0,0,20,false},{9,&Avatar::glassesSize,1,0,7,true},
        {10,&Avatar::mustacheY,0,0,16,false},{10,&Avatar::mustacheSize,1,0,8,true},
        {12,&Avatar::moleY,0,0,30,false},{12,&Avatar::moleSize,1,0,8,true},{12,&Avatar::moleX,2,0,16,false}};
    for(auto p:pairs){openTab(e,p.tab);int y=(p.tab>=9?73:48)+26*p.row;
        for(int i=0;i<40;++i)e.tap(p.reversed?239:207,y);
        assert(e.a.*(p.member)==p.low);
        for(int i=0;i<40;++i)e.tap(p.reversed?207:239,y);
        assert(e.a.*(p.member)==p.high);
        assert(validAvatar(e.a));
        e.a.*p.member=uint8_t((p.low+p.high)/2);Avatar expected=e.a;
        e.key(KEY_Y);for(int row=0;row<p.row;++row)e.key(KEY_DOWN);
        e.key(KEY_LEFT);expected.*p.member=uint8_t(int(expected.*p.member)+(p.reversed?1:-1));assert(!std::memcmp(&e.a,&expected,sizeof(expected)));
        e.key(KEY_RIGHT);expected.*p.member=uint8_t((p.low+p.high)/2);assert(!std::memcmp(&e.a,&expected,sizeof(expected)));e.key(KEY_Y);
        for(int value=p.low;value<=p.high;++value){e.a.*p.member=uint8_t(value);expected=e.a;
            e.tap(207,y);expected.*p.member=uint8_t(std::clamp(value+(p.reversed?1:-1),p.low,p.high));assert(!std::memcmp(&e.a,&expected,sizeof(expected)));
            e.a.*p.member=uint8_t(value);expected=e.a;e.tap(239,y);expected.*p.member=uint8_t(std::clamp(value+(p.reversed?-1:1),p.low,p.high));assert(!std::memcmp(&e.a,&expected,sizeof(expected)));
        }
    }
    openTab(e,4);e.tap(223,74);assert(e.a.hairFlip==1);e.key(KEY_SELECT);assert(e.a.hairFlip==0);
    e.tap(223,74);e.tap(223,157);assert(e.a.hairFlip==0);
    openTab(e,6);e.key(KEY_Y);auto before=e.a.eyeY;e.key(KEY_LEFT);assert(e.a.eyeY==before-1);e.key(KEY_RIGHT);assert(e.a.eyeY==before);
    e.key(KEY_Y);e.key(KEY_DOWN);assert(validAvatar(e.a));
    // A release over a different control cannot accidentally change a part/color.
    Avatar old=e.a;e.ui.input(e.a,KEY_TOUCH,KEY_TOUCH,false,102,40,102,40);e.ui.input(e.a,0,0,true,179,30,102,40);assert(!std::memcmp(&old,&e.a,sizeof(old)));
    std::puts("PASS Public avatar menu: original adjustment directions, all limits, independent colors, neutral rotations, undo and button controls");
}
static void everyColorAndProfile(){
    Editor e;struct Color{int tab;uint8_t Avatar::*member;int count,properties;};
    for(auto c:{Color{2,&Avatar::skin,6,0},{4,&Avatar::hairColor,8,1},{5,&Avatar::browColor,8,4},{6,&Avatar::eyeColor,6,4},{8,&Avatar::mouthColor,3,2},{9,&Avatar::glassesColor,6,2},{10,&Avatar::beardColor,8,2},{11,&Avatar::beardColor,8,0}}){
        openTab(e,c.tab);for(int value=0;value<c.count;++value){Avatar expected=e.a;expected.*c.member=uint8_t(value);e.tap(179,30+value*18);assert(!std::memcmp(&e.a,&expected,sizeof(expected)));}
        e.key(KEY_Y);for(int row=0;row<c.properties;++row)e.key(KEY_DOWN);
        for(int value=0;value<c.count;++value){e.a.*c.member=uint8_t(value);Avatar expected=e.a;expected.*c.member=uint8_t((value+1)%c.count);e.key(KEY_RIGHT);assert(!std::memcmp(&e.a,&expected,sizeof(expected)));e.key(KEY_LEFT);expected.*c.member=uint8_t(value);assert(!std::memcmp(&e.a,&expected,sizeof(expected)));}e.key(KEY_Y);
    }
    openTab(e,1);for(int row=0;row<2;++row){if(row)e.key(KEY_DOWN);auto field=row?&Avatar::build:&Avatar::height;
        for(int value=0;value<=128;++value){e.a.*field=uint8_t(value);Avatar expected=e.a;expected.*field=uint8_t(std::min(128,value+1));e.key(KEY_RIGHT);assert(!std::memcmp(&e.a,&expected,sizeof(expected)));e.a.*field=uint8_t(value);expected.*field=uint8_t(std::max(0,value-1));e.key(KEY_LEFT);assert(!std::memcmp(&e.a,&expected,sizeof(expected)));}
    }
    e.a.favorite=1;e.a.mingle=0;e.a.birthMonth=2;e.a.birthDay=29;
    e.tap(140,182);assert(e.ui.stage()==MiiEditor::Stage::Face && e.ui.tab()==13);
    for(int value=0;value<12;++value){e.key(KEY_RIGHT);assert(e.a.favorite==1 && e.a.mingle==0 && e.a.birthMonth==2 && e.a.birthDay==29);}
    for(int tab=2;tab<=13;++tab){openTab(e,tab);e.key(KEY_RIGHT);assert(e.a.favorite==1 && e.a.mingle==0 && e.a.birthMonth==2 && e.a.birthDay==29);}
    std::puts("PASS every creator color and body value; hidden imported metadata survives edits without exposed profile controls");
}
static void focusAndUndo(){
    Editor e;openTab(e,1);e.tap(140,182);e.key(KEY_DOWN);openTab(e,1);
    unsigned before=e.a.height;e.key(KEY_RIGHT);assert(e.a.height==before+1);e.key(KEY_DOWN);before=e.a.build;e.key(KEY_LEFT);assert(e.a.build==before-1);
    openTab(e,4);const Avatar old=e.a;const int page=e.ui.page();e.key(KEY_X);e.tap(59,40);assert(e.a.hair!=old.hair);e.key(KEY_SELECT);assert(!std::memcmp(&e.a,&old,sizeof(old)) && e.ui.page()==page);
    std::puts("PASS creator focus: Shirt-to-Body restores D-pad control; undo returns to the selected part's page");
}
static void workflow(){
    Editor e;e.ui.begin(e.a,true);assert(e.ui.stage()==MiiEditor::Stage::Gender);e.tap(178,95);assert(e.a.body==1);capture(e,"gender");
    e.tap(128,150);assert(e.ui.stage()==MiiEditor::Stage::Face);capture(e,"face");
    openTab(e,4);capture(e,"hair");openTab(e,6);capture(e,"eyes");openTab(e,9);capture(e,"extras");
    openTab(e,1);Avatar before=e.a;
    e.ui.input(e.a,KEY_TOUCH,KEY_TOUCH,false,70,61,70,61);e.ui.input(e.a,0,KEY_TOUCH,false,226,61,70,61);e.ui.input(e.a,0,0,true,226,61,70,61);assert(e.a.height==128);
    e.key(KEY_SELECT);assert(!std::memcmp(&before,&e.a,sizeof(before)));
    e.tap(64,115);assert(e.a.build==0);e.tap(226,115);assert(e.a.build==128);capture(e,"body");
    e.tap(140,182);assert(e.ui.stage()==MiiEditor::Stage::Face && e.ui.tab()==13);capture(e,"shirt");
    openTab(e,3);capture(e,"details");openTab(e,10);capture(e,"mustache");openTab(e,11);capture(e,"beard");openTab(e,12);e.tap(132,89);assert(e.a.mole==1);capture(e,"mole");
    assert(e.tap(221,182)==MiiEditor::Action::Exit);assert(e.key(KEY_START)==MiiEditor::Action::Exit);
    assert(e.tap(244,10)==MiiEditor::Action::None);assert(e.key(KEY_B)==MiiEditor::Action::Exit);
    std::puts("PASS creator workflow, facial hair and visual mole selection, drag sliders with gesture undo, single exit action");
}
static void liveMenuCache(){
    Editor e;MiiPhoto photo;
    auto top=std::make_unique<Screen>(),bottom=std::make_unique<Screen>(),freshTop=std::make_unique<Screen>(),freshBottom=std::make_unique<Screen>();
    auto verify=[&]{
        e.ui.draw(*top,*bottom,e.a,photo,nullptr,true);
        MiiEditor fresh=e.ui;fresh.draw(*freshTop,*freshBottom,e.a,photo,nullptr,true);
        assert(!std::memcmp(top->pixels,freshTop->pixels,sizeof(top->pixels)));
        assert(!std::memcmp(bottom->pixels,freshBottom->pixels,sizeof(bottom->pixels)));
    };
    for(int tab:{2,3,4,5,6,7,8,9,10,11,12,13,1}){
        openTab(e,tab);verify();
        for(int i=0;i<8;++i){e.key(KEY_RIGHT);verify();}
        e.key(KEY_Y);verify();
        for(int row=0;row<5;++row){e.key(KEY_DOWN);verify();e.key(KEY_LEFT);verify();e.key(KEY_RIGHT);verify();}
        e.key(KEY_SELECT);verify();e.key(KEY_X);verify();
    }
    e.tap(140,182);verify();e.tap(233,90);verify();e.tap(233,119);verify();
    e.tap(30,182);verify();e.tap(178,95);verify();
    std::puts("PASS live menu cache matches fresh rendering across categories, parts, colors, controls, undo, pages, body and profile");
}
static void visualSelectors(){
    std::set<uint32_t> hashes;
    for(unsigned i=0;i<6;++i){
        const auto& p=presetPhoto(i);
        assert(validPhotoPixels(p.pixels));
        hashes.insert(photoHash(p));
        uint8_t encoded[MII_PHOTO_BYTES];
        auto size=encodePhoto(encoded,p);
        MiiPhoto decoded;assert(decodePhoto(encoded,size,decoded));
        assert(photoHash(decoded)==photoHash(p));
    }
    assert(hashes.size()==6);
    std::puts("PASS original portrait palette, six distinct presets and photo round trips");
}
int main(){allChoices();controls();everyColorAndProfile();focusAndUndo();workflow();liveMenuCache();visualSelectors();}

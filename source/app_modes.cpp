#include "app.hpp"
#include <nds.h>
#include <algorithm>
#include <cstdio>

namespace gp {
namespace {
constexpr uint8_t Selected=212;
void tile(Screen& s,int x,int y,int w,int h,const char* text,bool selected){
    if(text && (!std::strcmp(text,"Back") || !std::strcmp(text,"Cancel"))){s.backButton(x,y,w,h,text,selected);return;}
#ifdef GP_UI_LAYOUT_AUDIT
    auditControl(&s,x,y,w,h);
#endif
    s.rounded(x,y+2,w,h,5,Shadow);s.rounded(x,y,w,h,5,selected?DarkAccent:Panel,selected?Selected:uint8_t(Edge));
    if(text && *text)s.label(x+(w-Screen::measure(text,TextStyle::Button))/2,y+(h-12)/2,text,TextStyle::Button);
}
void symbol(Screen& s,GameMode mode,int x,int y){
    const uint8_t ink=Accent;
    switch(mode){
    case GameMode::Normal:
        s.rounded(x-10,y-8,16,17,2,LightPanel,ink);for(int i=0;i<3;++i)s.line(x-6,y-4+i*4,x+1,y-4+i*4,Edge);
        s.icon(x+7,y+2,Icon::Pencil,ink,16);break;
    case GameMode::KnockOff:
        for(int i=1;i>=0;--i){s.rounded(x-12+i*6,y-8+i*4,17,15,2,Panel,ink);s.ellipse(x-8+i*6,y-4+i*4,7,7,Edge);}break;
    case GameMode::Animation:{
        s.rounded(x-13,y-8,26,17,2,Panel,ink);for(int i=-9;i<=9;i+=6){s.rect(x+i,y-6,2,2,ink);s.rect(x+i,y+5,2,2,ink);}
        int triangle[]={x-3,y-3,x-3,y+4,x+5,y};s.polygon(triangle,3,ink);break;}
    case GameMode::Icebreaker:
        s.rounded(x-11,y-8,22,15,4,Panel,ink);s.line(x-6,y+6,x-9,y+10,ink,2);s.ellipse(x-6,y-3,3,3,ink);s.ellipse(x-1,y-3,3,3,ink);s.ellipse(x+4,y-3,3,3,ink);break;
    case GameMode::Complement:
        s.rounded(x-11,y-8,22,18,2,Panel,ink);s.line(x-7,y+5,x-1,y-2,ink,2);s.line(x-1,y-2,x+5,y+5,Edge,2);s.line(x+6,y-6,x+6,y,ink,2);s.line(x+3,y-3,x+9,y-3,ink,2);break;
    case GameMode::Masterpiece:{
        s.rounded(x-12,y-9,24,19,2,Edge,ink);s.rect(x-9,y-6,18,13,Panel);s.ellipse(x-2,y-4,5,5,ink);int points[]={x-6,y+6,x,y-1,x+6,y+6};s.polygon(points,3,ink);break;}
    case GameMode::Story:
        s.rounded(x-12,y-7,25,17,2,Panel,ink);s.line(x,y-6,x,y+8,ink);for(int i=0;i<3;++i){s.line(x-9,y-3+i*4,x-3,y-3+i*4,Edge);s.line(x+3,y-3+i*4,x+10,y-3+i*4,Edge);}break;
    case GameMode::Secret:
        s.ellipse(x-7,y-10,14,16,ink);s.ellipse(x-4,y-7,8,11,Panel);s.rounded(x-11,y-2,22,13,3,ink);s.ellipse(x-1,y+1,3,4,Panel);s.line(x,y+4,x,y+7,Panel,2);break;
    case GameMode::Sandwich:
        s.rounded(x-12,y-8,25,6,3,Panel,ink);s.line(x-11,y,x+11,y,ink,2);s.line(x-10,y+3,x+10,y+3,Edge,2);s.rounded(x-12,y+6,25,5,2,Panel,ink);break;
    }
}
}
void App::handleModeChoice(uint32_t down){
    if(!session_.canStart()){modeChoicePopup_=false;return;}
    if(down&KEY_B){modeChoicePopup_=false;return;}
    if(down&(KEY_UP|KEY_DOWN))modeChoiceFocus_^=1;
    for(int i=0;i<2;++i)if(hit(28,76+i*42,200,32)){modeChoiceFocus_=uint8_t(i);down|=KEY_A;}
    if(down&KEY_A){modeChoicePopup_=false;modeFocus_=0;session_.beginModeSelection(ModeChoice(modeChoiceFocus_));}
}
void App::handleModeSelection(uint32_t down){
    if(down&KEY_LEFT)modeFocus_=uint8_t((modeFocus_+MODE_COUNT-1)%MODE_COUNT);
    if(down&KEY_RIGHT)modeFocus_=uint8_t((modeFocus_+1)%MODE_COUNT);
    if(down&KEY_UP)modeFocus_=uint8_t((modeFocus_+MODE_COUNT-3)%MODE_COUNT);
    if(down&KEY_DOWN)modeFocus_=uint8_t((modeFocus_+3)%MODE_COUNT);
    for(unsigned i=0;i<MODE_COUNT;++i)if(hit(8+int(i%3)*80,32+int(i/3)*42,76,38))modeFocus_=uint8_t(i);
    if((down&KEY_B)|| (session_.host && hit(12,162,63,22))){
        if(session_.host)session_.cancelModeSelection();
        else {session_.abort("A player left the room.");leaving_=true;leaveAt_=now_+750;}
        return;
    }
    if((down&KEY_A)||hit(79,162,165,22)){
        if(session_.modeChoice()==ModeChoice::Vote)session_.voteMode(GameMode(modeFocus_));
        else if(session_.host)session_.chooseMode(GameMode(modeFocus_));
    }
}
void App::renderModeChoice(){
    for(int y=0;y<192;++y)for(int x=y&1;x<256;x+=2)bottom.pixels[y*256+x]=Background;
    bottom.panel(16,36,224,124);bottom.centerLabel(49,"Who chooses the mode?",TextStyle::Button);
    tile(bottom,28,76,200,32,"Host Chooses",modeChoiceFocus_==0);
    tile(bottom,28,118,200,32,"Vote",modeChoiceFocus_==1);
}
void App::renderModeSelection(){
    top.backdrop(true,true);bottom.backdrop();
    const bool vote=session_.modeChoice()==ModeChoice::Vote;
    top.centerLabel(12,vote?"Vote for a mode":"Choose a mode",TextStyle::Heading);
    top.centerLabel(43,modeName(GameMode(modeFocus_)),TextStyle::Button);
    top.panel(12,65,232,92);symbol(top,GameMode(modeFocus_),128,82);
    top.wrapped(24,105,modeDescription(GameMode(modeFocus_)),208,Ink,12);
    char label[64];
    if(vote){top.panel(48,158,160,20);std::snprintf(label,sizeof(label),"%d / %u voted   %d sec",session_.votesCast(),unsigned(session_.count),session_.votingSeconds());top.centerLabel(164,label,TextStyle::Small);
        top.centerLabel(178,"Ties: host's vote, then first mode",TextStyle::Small,Muted);
    }else top.centerLabel(178,session_.host?"Choose a box, then select Play mode.":"The host is choosing a mode.",TextStyle::Small,Muted);
    bottom.centerLabel(13,vote?"Choose your vote":"Select a mode",TextStyle::Heading);
    for(unsigned i=0;i<MODE_COUNT;++i){
        int x=8+int(i%3)*80,y=32+int(i/3)*42;tile(bottom,x,y,76,38,"",modeFocus_==i);symbol(bottom,GameMode(i),x+38,y+12);
        const char* name=modeName(GameMode(i));const TextStyle style=Screen::measure(name,TextStyle::Small)<=68?TextStyle::Small:TextStyle::Compact;bottom.label(x+(76-Screen::measure(name,style))/2,y+24,name,style);
        if(vote){int votes=session_.votesFor(GameMode(i));if(votes){std::snprintf(label,sizeof(label),"%d",votes);bottom.label(x+65,y+3,label,TextStyle::Small,Ink);}
            if(session_.modeVote(session_.slot)==int(i)){bottom.rounded(x+2,y+2,13,12,3,Selected);bottom.icon(x+8,y+8,Icon::Check,White,8);}}
    }
    if(session_.host)tile(bottom,12,162,63,22,"Back",false);
    else bottom.label(11,168,"B: leave",TextStyle::Small,Muted);
    if(vote)tile(bottom,79,162,165,22,session_.modeVote(session_.slot)==modeFocus_?"Vote sent":"Vote",true);
    else if(session_.host)tile(bottom,79,162,165,22,"Play mode",true);
    else tile(bottom,79,162,165,22,"Waiting for host",false);
}
void App::renderModeLoading(){
    top.backdrop(true);bottom.backdrop();top.centerLabel(17,modeName(session_.gameMode()),TextStyle::Heading);
    top.centerLabel(48,"Getting the room ready",TextStyle::Button);
    int progress=session_.modeProgress(session_.slot);
    if(session_.host){progress=100;for(int i=1;i<MAX_PLAYERS;++i)if(session_.players[i].active)progress=std::min(progress,session_.modeProgress(i));}
    char text[48];std::snprintf(text,sizeof(text),"%d%%",progress);top.centerLabel(91,text,TextStyle::Title);
    top.rounded(20,129,216,12,4,Panel,Edge);top.rect(23,132,210*progress/100,6,Accent);
    top.panel(18,148,220,31);top.wrapped(25,153,"The game starts when every console is ready.",206,Muted,12);
    bottom.label(12,14,"CONSOLES",TextStyle::Small,Accent);
    int row=0;for(int i=0;i<MAX_PLAYERS;++i)if(session_.players[i].active){int y=32+row++*16;
        bottom.rect(8,y,240,15,i==session_.slot?DarkAccent:Panel);bottom.label(14,y+3,session_.players[i].name,TextStyle::Small);
        int value=session_.modeProgress(i);if(value==100)std::snprintf(text,sizeof(text),"Ready");else std::snprintf(text,sizeof(text),"%d%%",value);
        bottom.label(236-Screen::measure(text,TextStyle::Small),y+3,text,TextStyle::Small);
    }
    if(session_.host)tile(bottom,30,162,196,22,"Cancel",false);
    else bottom.centerLabel(174,"Please keep your console on.",TextStyle::Small,Muted);
}
}

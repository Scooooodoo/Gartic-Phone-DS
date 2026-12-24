#include "app.hpp"
#ifndef GARTIC_GUEST
#include <cstdio>
#include <cstring>
namespace gp {
void App::updateResultSave(){
    if(drawingStorage_.busy()){
        if(session_.state!=State::Reveal && session_.state!=State::LoadingReveal && session_.state!=State::Lobby && session_.state!=State::Error)drawingStorage_.cancel();
        else drawingStorage_.advance(nullptr);
        resultNoticeAt_=now_;
    }
    if(page_!=Page::Game || (session_.state!=State::Reveal && session_.state!=State::LoadingReveal)){
        resultsMenu_=false;resultShownImage_=false;
    }
}
void App::saveResultDrawings(){
    if(guest_ || session_.state!=State::Reveal || drawingStorage_.busy())return;
    drawingStorage_.beginRound(session_.archive(),session_.count,session_.rounds(),session_.animatedResults()?uint16_t(session_.animationFrameMs()):0);resultNoticeAt_=now_;
}
bool App::handleResultsMenu(uint32_t down){
    if(guest_ || page_!=Page::Game || session_.state!=State::Reveal){resultsMenu_=false;return false;}
    if(!resultsMenu_){
        if(!chatOpen_ && ((down&KEY_Y)||hit(12,10,60,20))){resultsMenu_=true;resultsMenuFocus_=session_.archive()&&session_.archive()->imageCount()&&!drawingStorage_.busy()?0:1;return true;}
        return false;
    }
    if(down&(KEY_B|KEY_Y|KEY_SELECT)){resultsMenu_=false;return true;}
    const bool canSave=session_.archive() && session_.archive()->imageCount() && !drawingStorage_.busy();
    if(down&KEY_DOWN)resultsMenuFocus_=uint8_t(resultsMenuFocus_==2?(canSave?0:1):resultsMenuFocus_+1);
    if(down&KEY_UP)resultsMenuFocus_=uint8_t(resultsMenuFocus_==0?2:resultsMenuFocus_==1?(canSave?0:2):1);
    int action=(down&(KEY_A|KEY_START))?resultsMenuFocus_:-1;
    if(hit(28,50,200,28) && canSave)action=0;
    if(hit(28,102,200,28))action=1;
    if(hit(28,146,200,28))action=2;
    if(action>=0){
        if(action==0 && !canSave)return true;
        resultsMenu_=false;
        if(action==0)saveResultDrawings();
        else if(action==1)handleChat(KEY_R);
    }
    return true;
}
void App::renderResultsMenu(){
    if(guest_ || page_!=Page::Game || (session_.state!=State::Reveal && session_.state!=State::LoadingReveal) || chatOpen_)return;
    if(session_.state==State::Reveal)bottom.button(12,10,60,20,"Menu");
    if(resultsMenu_){
        bottom.backdrop();bottom.centerLabel(16,"Results menu",TextStyle::Button);
        const bool hasDrawings=session_.archive() && session_.archive()->imageCount();
        const bool canSave=hasDrawings && !drawingStorage_.busy();
        bottom.button(28,50,200,28,drawingStorage_.busy()?"Saving drawings...":"Save all drawings",resultsMenuFocus_==0,canSave);
        if(!hasDrawings)bottom.centerLabel(84,"No drawings in this round.",TextStyle::Small,Muted);
        bottom.button(28,102,200,28,"Room chat",resultsMenuFocus_==1);
        bottom.button(28,146,200,28,"Close",resultsMenuFocus_==2);return;
    }
    if(drawingStorage_.busy() || (resultNoticeAt_ && now_-resultNoticeAt_<5000)){
        bottom.rect(8,34,240,96,Panel);
        bottom.rounded(12,46,232,60,4,Panel,Edge);
        if(drawingStorage_.busy()){
            char label[48];std::snprintf(label,sizeof(label),"Saving %u/%u drawings: %u%%",drawingStorage_.savedCount(),drawingStorage_.drawingCount(),drawingStorage_.progress());bottom.text(20,58,label);
            bottom.text(20,77,"Keep the SD card inserted.",Muted);
        }else bottom.textBox(20,56,drawingStorage_.message(),216,39,Ink);
    }
}
}
#endif

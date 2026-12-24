#include "app.hpp"
#ifndef GARTIC_GUEST
#include <cstdio>
namespace gp {
void App::openDrawingGallery(){
    if(guest_)return;
    page_=Page::SavedDrawings;drawingStorage_.browse(0,packed_);
    galleryPlaying_=drawingStorage_.galleryAnimation() && drawingStorage_.galleryReady();galleryFrameAt_=now_;
}
void App::handleDrawingGallery(uint32_t down){
    if(guest_){galleryPlaying_=false;selectPreset();return;}
    if((down&KEY_B)||hit(12,10,58,22)){galleryPlaying_=false;home();return;}
    updateDrawingGallery();
    const bool animation=drawingStorage_.galleryAnimation();
    if(animation && ((down&(KEY_A|KEY_X))||hit(12,123,110,24))){
        if(drawingStorage_.galleryReady()){galleryPlaying_=!galleryPlaying_;galleryFrameAt_=now_;}return;
    }
    if((animation?hit(134,123,110,24):((down&KEY_X)||hit(72,123,112,24)))){openDrawingGallery();return;}
    if(animation && drawingStorage_.galleryFrameCount()>1){
        const bool previous=(down&KEY_L)||hit(16,89,105,22),next=(down&KEY_R)||hit(135,89,105,22);
        if(previous||next){
            const unsigned count=drawingStorage_.galleryFrameCount();
            galleryPlaying_=false;galleryFrameAt_=now_;
            drawingStorage_.showGalleryFrame((drawingStorage_.galleryFrame()+count+(previous?-1:1))%count,packed_);return;
        }
    }
    int direction=0;
    if(((down&KEY_LEFT)||hit(12,150,110,22)) && drawingStorage_.galleryPosition()>1)direction=-1;
    else if(((down&KEY_RIGHT)||hit(134,150,110,22)) && drawingStorage_.galleryPosition()<drawingStorage_.galleryCount())direction=1;
    if(direction){drawingStorage_.browse(direction,packed_);galleryPlaying_=drawingStorage_.galleryAnimation() && drawingStorage_.galleryReady();galleryFrameAt_=now_;}
}
void App::updateDrawingGallery(){
    if(page_!=Page::SavedDrawings || !galleryPlaying_ || !drawingStorage_.galleryReady() || !drawingStorage_.galleryAnimation())return;
    const unsigned interval=drawingStorage_.galleryFrameMs(),count=drawingStorage_.galleryFrameCount();
    if(!interval || !count){galleryPlaying_=false;return;}
    const uint32_t steps=(now_-galleryFrameAt_)/interval;
    if(!steps)return;
    galleryFrameAt_+=steps*interval;
    const unsigned frame=(drawingStorage_.galleryFrame()+steps)%count;
    if(frame!=drawingStorage_.galleryFrame() && !drawingStorage_.showGalleryFrame(frame,packed_))galleryPlaying_=false;
}
void App::renderDrawingGallery(){
    const bool animation=drawingStorage_.galleryAnimation();
    top.clear(Panel);bottom.backdrop();top.centerLabel(3,animation?"Saved animation":"Saved drawing",TextStyle::Button);
    bottom.button(12,10,58,22,"Back");bottom.label(84,15,"Saved drawings",TextStyle::Button);
    bottom.panel(12,34,232,83);
    if(drawingStorage_.galleryCount()){
        top.centerLabel(20,drawingStorage_.filename(),TextStyle::Small,Muted);
        if(drawingStorage_.galleryReady())top.picture(packed_);
        else top.wrapped(18,78,drawingStorage_.message(),220,Muted);
        char label[40];std::snprintf(label,sizeof(label),"%u / %u saves",drawingStorage_.galleryPosition(),drawingStorage_.galleryCount());
        bottom.centerLabel(animation?39:45,label,TextStyle::Button);bottom.centerLabel(animation?56:69,drawingStorage_.filename(),TextStyle::Small);
        if(animation){
            if(drawingStorage_.galleryFrameCount()){
                std::snprintf(label,sizeof(label),"Frame %u / %u - %s",drawingStorage_.galleryFrame()+1,drawingStorage_.galleryFrameCount(),galleryPlaying_?"Playing":"Paused");
                bottom.centerLabel(72,label,TextStyle::Small,Muted);
            }
            bottom.button(16,89,105,22,"< Frame",false,drawingStorage_.galleryFrameCount()>1);
            bottom.button(135,89,105,22,"Frame >",false,drawingStorage_.galleryFrameCount()>1);
        }else bottom.centerLabel(93,"Newest drawings appear first.",TextStyle::Small,Muted);
    }else{
        top.panel(12,60,232,70);top.wrapped(24,78,"Save drawings during final viewing, then open them here.",208,Muted);
        bottom.wrapped(24,48,drawingStorage_.message(),208,Ink,13);
        bottom.wrapped(24,83,"Results: Menu > Save all drawings",208,Muted,12);
    }
    if(animation){
        bottom.button(12,123,110,24,galleryPlaying_?"Pause":"Play",false,drawingStorage_.galleryReady());
        bottom.button(134,123,110,24,"Refresh");
    }else bottom.button(72,123,112,24,"Refresh");
    bottom.button(12,150,110,22,"Previous",false,drawingStorage_.galleryPosition()>1);
    bottom.button(134,150,110,22,"Next",false,drawingStorage_.galleryPosition()<drawingStorage_.galleryCount());
    bottom.rect(8,174,240,12,Panel);
    bottom.centerLabel(174,animation?"A/X: play/pause   L/R: frame":"Left/Right: browse   X: refresh",TextStyle::Small,Muted);
}
}
#endif

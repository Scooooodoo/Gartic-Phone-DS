#pragma once
#include "avatar.hpp"
#ifndef GARTIC_GUEST
#include "ui.hpp"
namespace gp {
struct MiiHead;
class MiiEditor {
public:
    enum class Stage : uint8_t { Gender, Face };
    enum class Action : uint8_t { None, Exit };
    void begin(const Avatar& avatar,bool chooseGender=false);
    Action input(Avatar& avatar,uint32_t down,uint32_t held,bool tap,int x,int y,int startX,int startY);
    void draw(Screen& top,Screen& bottom,const Avatar& avatar,const MiiPhoto& photo,const MiiHead* head=nullptr,bool livePreview=false) const;
    Stage stage()const{return stage_;}
    int tab()const{return tab_;}
    int page()const{return page_;}
    void invalidate(){liveDrawn_=false;gesture_=false;}
    static unsigned count(unsigned tab);
    static unsigned style(unsigned tab,unsigned position);
    static unsigned position(unsigned tab,unsigned style);
private:
    Stage stage_=Stage::Face;
    int tab_=2,page_=0,control_=0;
    bool controls_=false,undo_=false,gesture_=false;
    Avatar previous_,gestureStart_;
    mutable bool liveDrawn_=false;
    mutable uint32_t liveDrawKey_=0;
    mutable Avatar liveDrawAvatar_;
    mutable const Screen* liveTop_=nullptr;
    mutable const Screen* liveBottom_=nullptr;
    void selectTab(int tab,const Avatar& avatar);
};
}
#endif

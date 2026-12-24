#pragma once
#ifndef GARTIC_GUEST
#include "ui.hpp"
#include <algorithm>

namespace gp::miiselection {
// Neutral entries in the public portrait palette. Reusing them keeps
// public saved portraits and wireless photos consistent.
inline constexpr uint8_t Border=212;
inline constexpr uint8_t Fill=138;   // RGB 126,124,128

inline uint8_t artwork(uint8_t color){
    if(color==Accent)return Border;
    if(color==Highlight || color==DarkAccent)return Fill;
    return color;
}
inline void button(Screen& screen,int x,int y,int w,int h,const char* label,bool selected=false){
    screen.button(x,y,w,h,label,selected);
    if(!selected)return;
    for(int py=std::max(0,y);py<std::min(192,y+h);++py)
        for(int px=std::max(0,x);px<std::min(256,x+w);++px){
            auto& color=screen.pixels[py*256+px];
            if(color==Highlight || color==Accent || color==Edge || color==ConnectionEdge)color=Border;
            else if(color==Panel || color==FocusPanel || color==FocusBackLight || color==FocusBackMid || color==ConnectionLight || color==ConnectionMid || (color>=GradientBase && color<GradientBase+16))color=Fill;
            else if(color==Ink)color=White;
        }
}
}
#endif

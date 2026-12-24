#pragma once
#include "core.hpp"
#include "avatar.hpp"
#include "mii_photo.hpp"

namespace gp {
enum UiColor : uint8_t {
    White=1, Background=24, Ink=25, Panel=26, Accent=27, Muted=28,
    DarkAccent=29, Highlight=30, LightPanel=31, Edge=32, FocusPanel=33,
    FocusBackLight=34, Shadow=35, FocusBackMid=0,
    ConnectionBase=64, ConnectionLight=80, ConnectionMid=81, ConnectionEdge=82, ConnectionShadow=83, GradientBase=112,
    ChatSent=3, ChatSentEdge=13, ChatReceived=112, ChatReceivedEdge=9
};
enum class TextStyle : uint8_t { Small, Body, Button, Heading, Title, Compact };
enum class Icon : uint8_t { People, Pencil, Face, Hair, Brows, Eyes, Nose, Mouth, Glasses, Shirt, Check, Wireless, Crown, Arrow, Mii };
class Screen {
public:
    alignas(4) uint8_t pixels[256 * 192]{};
    void clear(uint8_t color = Background);
    void clipVertical(int top,int bottom);
    void resetClip(){clipTop_=0;clipBottom_=192;}
    void rect(int x,int y,int w,int h,uint8_t color);
    void rounded(int x,int y,int w,int h,int radius,uint8_t fill,uint8_t border=0);
    void ellipse(int x,int y,int w,int h,uint8_t color);
    void line(int x0,int y0,int x1,int y1,uint8_t color,int width=1);
    void polygon(const int* xy,int points,uint8_t color);
    static int measure(const char* text,TextStyle style=TextStyle::Small);
    void label(int x,int y,const char* text,TextStyle style=TextStyle::Body,uint8_t color=Ink);
    void centerLabel(int y,const char* text,TextStyle style=TextStyle::Heading,uint8_t color=Ink);
    void text(int x,int y,const char* text,uint8_t color=Ink,int scale=1);
    void wrapped(int x,int y,const char* text,int width=240,uint8_t color=Ink,int lineHeight=12);
    void textBox(int x,int y,const char* text,int width,int height,uint8_t color=Ink);
    void centered(int y,const char* text,uint8_t color=Ink,int scale=1);
    void button(int x,int y,int w,int h,const char* label,bool selected=false,bool enabled=true);
    void backButton(int x,int y,int w,int h,const char* label="Back",bool selected=false,bool enabled=true);
    void menuButton(int x,int y,int w,int h,const char* label,Icon icon,bool selected=false,const char* subtitle=nullptr);
    void backdrop(bool stage=false,bool footer=false);
    void panel(int x,int y,int w,int h);
    void title(bool guest=false,const char* name=nullptr);
    void icon(int x,int y,Icon icon,uint8_t color=Accent,int size=16);
    void photo(int x,int base,int height,const MiiPhoto& photo);
    void photoHead(int x,int y,int height,const MiiPhoto& photo);
    void photoHead(int x,int y,int size,const MiiPhoto& photo,const PhotoRegion& region);
    void picture(const uint8_t* packed,int y=32);
    void editing(const uint8_t* unpacked);
    void signal(int x,int y,unsigned level);
private:
    int clipTop_=0,clipBottom_=192;
};
inline uint8_t panelGradient(unsigned step){return uint8_t(GradientBase+1+(step<14?step:14));}
inline bool inside(int x,int y,int bx,int by,int bw,int bh) {return x>=bx && x<bx+bw && y>=by && y<by+bh;}
void palette(uint16_t* out);
#ifdef GP_UI_LAYOUT_AUDIT
// Desktop-only instrumentation; the production ROM contains no audit state.
void auditReset(const Screen* screen);
void auditPaint(const Screen* screen,int x,int y,int w,int h);
void auditLabel(const Screen* screen,int x,int y,const char* text,TextStyle style,int height,int clipTop,int clipBottom);
void auditLabelEnd();
void auditControl(const Screen* screen,int x,int y,int w,int h);
#endif
} // namespace gp

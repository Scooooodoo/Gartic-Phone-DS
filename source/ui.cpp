#include "ui.hpp"
#include "mint_fonts.hpp"
#include "ui_art.hpp"
#include "mii_renderer.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstdio>

namespace gp {
void Screen::signal(int x,int y,unsigned level){
    level=std::min(level,3u);
    const uint8_t rim=level==0?uint8_t(7):level==1?uint8_t(5):uint8_t(8);
    rect(x,y,16,16,Edge);rect(x+1,y+1,14,14,2);
    rect(x+1,y+1,14,1,rim);rect(x+1,y+14,14,1,rim);
    ellipse(x+2,y+4,3,3,White);rect(x+3,y+7,1,6,White);
    for(unsigned i=0;i<3;++i){int height=3+int(i)*3;rect(x+6+int(i)*3,y+13-height,2,height,i<level?uint8_t(White):uint8_t(9));}
}
namespace {
const mintfont::Font& face(TextStyle style) {
    switch(style){
    case TextStyle::Small:case TextStyle::Body:return mintfont::BodyFont;
    case TextStyle::Button:return mintfont::ButtonFont;
    case TextStyle::Heading:return mintfont::HeadingFont;
    case TextStyle::Title:return mintfont::TitleFont;
    default:return mintfont::SmallFont;
    }
}
int glyph(char c){return c>=32 && c<=126?c-32:'?'-32;}
int wrapLine(const char* text,int width,int& consumed){
    int n=0,space=-1,w=0;const auto& font=face(TextStyle::Small);
    while(text[n] && text[n]!='\n' && n<TEXT_LIMIT){
        int next=font.widths[glyph(text[n])];if(n && w+next>width)break;
        w+=next;if(text[n]==' ')space=n;++n;
    }
    consumed=n;
    if(text[n] && text[n]!='\n' && space>0){n=space;consumed=space+1;}
    return n;
}
bool returning(const char* text){return text && (!std::strcmp(text,"Back") || !std::strcmp(text,"BACK") || !std::strcmp(text,"Cancel") || !std::strcmp(text,"CANCEL"));}
}
void Screen::clear(uint8_t color){resetClip();std::memset(pixels,color,sizeof(pixels));
#ifdef GP_UI_LAYOUT_AUDIT
    auditReset(this);
#endif
}
void Screen::clipVertical(int top,int bottom){clipTop_=std::clamp(top,0,192);clipBottom_=std::clamp(bottom,clipTop_,192);}
void Screen::rect(int x,int y,int w,int h,uint8_t color){
    int endX=std::min(256,x+w),endY=std::min(clipBottom_,y+h);x=std::max(0,x);y=std::max(clipTop_,y);
    if(endX<=x || endY<=y)return;
#ifdef GP_UI_LAYOUT_AUDIT
    auditPaint(this,x,y,endX-x,endY-y);
#endif
    for(int row=y;row<endY;++row)std::memset(pixels+row*256+x,color,size_t(endX-x));
}
void Screen::rounded(int x,int y,int w,int h,int radius,uint8_t fill,uint8_t border){
    if(w<=0 || h<=0)return;
    radius=std::max(0,std::min(radius,std::min(w,h)/2));
    for(int row=0;row<h;++row){
        int inset=0;
        if(row<radius || row>=h-radius){
            int dy=row<radius?radius-row-1:row-(h-radius);
            while(inset<radius && (radius-inset)*(radius-inset)+dy*dy>radius*radius)++inset;
        }
        rect(x+inset,y+row,w-2*inset,1,border?border:fill);
        if(border && row>0 && row<h-1)rect(x+inset+1,y+row,w-2*inset-2,1,fill);
    }
}
void Screen::ellipse(int x,int y,int w,int h,uint8_t color){
    if(w<=0 || h<=0)return;
    for(int row=std::max(0,-y);row<h && y+row<192;++row){
        int dy=2*row+1-h;int64_t limit=int64_t(w)*w*(int64_t(h)*h-int64_t(dy)*dy);
        int inset=0;while(inset<w/2 && int64_t(2*inset+1-w)*(2*inset+1-w)*h*h>limit)++inset;
        rect(x+inset,y+row,w-2*inset,1,color);
    }
}
void Screen::line(int x0,int y0,int x1,int y1,uint8_t color,int width){
    int dx=std::abs(x1-x0),sx=x0<x1?1:-1,dy=-std::abs(y1-y0),sy=y0<y1?1:-1,err=dx+dy;
    for(;;){rect(x0-width/2,y0-width/2,width,width,color);if(x0==x1 && y0==y1)break;
        int e2=2*err;if(e2>=dy){err+=dy;x0+=sx;}if(e2<=dx){err+=dx;y0+=sy;}}
}
void Screen::polygon(const int* xy,int points,uint8_t color){
    if(!xy || points<3 || points>20)return;
    int low=192,high=-1;for(int i=0;i<points;++i){low=std::min(low,xy[i*2+1]);high=std::max(high,xy[i*2+1]);}
    for(int y=std::max(0,low);y<=std::min(191,high);++y){
        int intersections[20],n=0;
        for(int i=0,j=points-1;i<points;j=i++){
            int x0=xy[2*j],y0=xy[2*j+1],x1=xy[2*i],y1=xy[2*i+1];
            if((y0<=y && y1>y)||(y1<=y && y0>y))intersections[n++]=x0+(y-y0)*(x1-x0)/(y1-y0);
        }
        std::sort(intersections,intersections+n);for(int i=0;i+1<n;i+=2)rect(intersections[i],y,intersections[i+1]-intersections[i]+1,1,color);
    }
}
int Screen::measure(const char* s,TextStyle style){
    if(!s)return 0;
    int w=0,maxWidth=0;const auto& f=face(style);
    for(;*s;++s){if(*s=='\n'){maxWidth=std::max(maxWidth,w);w=0;}else w+=f.widths[glyph(*s)];}
    return std::max(w,maxWidth);
}
void Screen::label(int x,int y,const char* s,TextStyle style,uint8_t color){
    if(!s)return;
    const auto& f=face(style);int begin=x;
#ifdef GP_UI_LAYOUT_AUDIT
    auditLabel(this,x,y,s,style,f.height,clipTop_,clipBottom_);
#endif
    // Dark text belongs on the white cards; use white over the blue stage.
    // Decide once per label, so a word never changes color across its glyphs.
    const int cx=std::clamp(x+measure(s,style)/2,0,255),cy=std::clamp(y+f.height/2,0,191);
    const uint8_t under=pixels[cy*256+cx];
    if(under>=ConnectionBase && under<ConnectionBase+16 && (color==Ink || color==Muted || color==Accent))color=White;
    for(;*s;++s){if(*s=='\n'){x=begin;y+=f.height+2;continue;}
        int g=glyph(*s),w=f.widths[g];
        for(int row=0;row<f.height;++row){uint32_t bits=f.rows[g*f.height+row];for(int col=0;bits && col<32;++col,bits>>=1)if(bits&1)rect(x+col,y+row,1,1,color);}
        x+=w;
    }
#ifdef GP_UI_LAYOUT_AUDIT
    auditLabelEnd();
#endif
}
void Screen::centerLabel(int y,const char* s,TextStyle style,uint8_t color){
    label((256-measure(s,style))/2,y,s,style,color);
}
void Screen::text(int x,int y,const char* s,uint8_t color,int scale){
    if(scale<1 || scale>3)return;
    label(x,y,s,scale==1?TextStyle::Small:TextStyle::Title,color);
}
void Screen::centered(int y,const char* s,uint8_t color,int scale){TextStyle style=scale==1?TextStyle::Small:TextStyle::Title;centerLabel(y,s,style,color);}
void Screen::wrapped(int x,int y,const char* s,int width,uint8_t color,int lineHeight){
    if(!s || width<=0)return;
    const char* p=s;lineHeight=std::max(lineHeight,int(face(TextStyle::Small).height)+1);
    while(*p && y<192){int consume=0,n=wrapLine(p,width,consume);
        char lineText[TEXT_LIMIT+1]{};std::memcpy(lineText,p,size_t(n));label(x,y,lineText,TextStyle::Small,color);
        p+=consume;if(*p=='\n')++p;while(*p==' ')++p;y+=lineHeight;
    }
}
void Screen::textBox(int x,int y,const char* text,int width,int height,uint8_t color){
    if(!text || width<=0 || height<int(face(TextStyle::Small).height))return;
    constexpr int spacing=13;const int visible=1+(height-int(face(TextStyle::Small).height))/spacing;
    int count=0;const char* p=text;
    while(*p){int used=0;wrapLine(p,width,used);p+=used;if(*p=='\n')++p;while(*p==' ')++p;++count;}
    p=text;int skip=std::max(0,count-visible);
    while(*p){int used=0,n=wrapLine(p,width,used);
        if(skip)--skip;else{char lineText[TEXT_LIMIT+1]{};std::memcpy(lineText,p,size_t(n));label(x,y,lineText,TextStyle::Small,color);y+=spacing;}
        p+=used;if(*p=='\n')++p;while(*p==' ')++p;
    }
}
void Screen::button(int x,int y,int w,int h,const char* s,bool selected,bool enabled){
    if(returning(s)){backButton(x,y,w,h,s,selected,enabled);return;}
#ifdef GP_UI_LAYOUT_AUDIT
    auditControl(this,x,y,w,h);
#endif
    rounded(x,y+2,w,h,5,Shadow);
    rounded(x,y,w,h,5,selected?FocusPanel:Panel,Edge);
    for(int row=2;row<h-2;++row){int inset=row<5 || row>=h-5?3:1;rect(x+inset,y+row,w-2*inset,1,selected?uint8_t(FocusPanel):panelGradient(unsigned(row*15/std::max(1,h))));}
    TextStyle style=TextStyle::Button;if(measure(s,style)>w-10)style=TextStyle::Compact;
    label(x+(w-measure(s,style))/2,y+(h-face(style).height)/2,s,style,enabled?Ink:Muted);
}
void Screen::backButton(int x,int y,int w,int h,const char* text,bool selected,bool enabled){
#ifdef GP_UI_LAYOUT_AUDIT
    auditControl(this,x,y,w,h);
#endif
    rounded(x,y+2,w,h,5,ConnectionShadow);rounded(x,y,w,h,5,selected?FocusBackLight:ConnectionLight,ConnectionEdge);
    const int middle=h/2;
    for(int row=2;row<h-2;++row){const int inset=row<5 || row>=h-5?3:1;
        rect(x+inset,y+row,w-2*inset,1,row<middle?(selected?FocusBackLight:ConnectionLight):(selected?FocusBackMid:ConnectionMid));}
    line(x+5,y+1,x+w-6,y+1,LightPanel);
    const TextStyle style=measure(text,TextStyle::Button)<=w-10?TextStyle::Button:TextStyle::Compact;
    label(x+(w-measure(text,style))/2,y+(h-face(style).height)/2,text,style,enabled?Ink:Muted);
}
void Screen::menuButton(int x,int y,int w,int h,const char* s,Icon symbol,bool selected,const char* subtitle){
    button(x,y,w,h,"",selected);
    icon(x+21,y+h/2,symbol,Accent,symbol==Icon::Mii?20:22);
    label(x+43,y+(subtitle?9:(h-mintfont::ButtonFont.height)/2),s,TextStyle::Button,Ink);
    if(subtitle)label(x+43,y+25,subtitle,TextStyle::Compact,Muted);
    icon(x+w-13,y+h/2,Icon::Arrow,Muted,10);
}
void Screen::backdrop(bool stage,bool footer){
    resetClip();
#ifdef GP_UI_LAYOUT_AUDIT
    auditReset(this);
#endif
    uint8_t stripe[256];unsigned previous=255;
    for(int y=0;y<192;++y){const unsigned shade=unsigned(y)*8/192,pattern=shade*2+unsigned(y/20%2);
        if(pattern!=previous){
            for(int x=0;x<256;x+=20){
                std::memset(stripe+x,uint8_t(ConnectionBase+shade+(((x/20+y/20)&1)?8:0)),size_t(std::min(20,256-x)));
            }
            previous=pattern;
        }
        std::memcpy(pixels+y*256,stripe,sizeof(stripe));}
    if(stage){
        for(int y=151;y<192;++y){const int row=y<158?0:y<170?1:y<187?2:3,step=20+(y-151)*3/2;
            for(int col=-7;col<=7;++col)rect(128+col*step,y,step,1,((col+row)&1)?uint8_t(Panel):uint8_t(ConnectionBase+14));}
        if(footer)rect(0,176,256,16,Panel);
    }else{
        rounded(4,6,248,184,7,ConnectionShadow);rounded(4,4,248,184,7,LightPanel,ConnectionEdge);
        rounded(6,6,244,180,6,Panel);
    }
}
void Screen::panel(int x,int y,int w,int h){rounded(x,y+2,w,h,7,Shadow);rounded(x,y,w,h,7,Panel,Edge);}
void Screen::title(bool guest,const char* name){
    backdrop(true,guest && name && *name);
    rounded(23,19,210,111,14,LightPanel,Accent);
    centerLabel(36,"GARTIC",TextStyle::Title,Ink);
    centerLabel(70,"PHONE",TextStyle::Title,Accent);
    centerLabel(105,"D S",TextStyle::Heading,Muted);
    if(guest){panel(59,140,138,23);icon(73,151,Icon::Wireless,Accent,12);label(87,146,"Download Play",TextStyle::Button);
        if(name){char greeting[24];std::snprintf(greeting,sizeof(greeting),"Hi, %s!",name);centerLabel(178,greeting,TextStyle::Small);}}
    else{rounded(55,158,146,21,5,Panel,Edge);centerLabel(163,"Write. Draw. Describe.",TextStyle::Small,Muted);}
}
void Screen::icon(int x,int y,Icon symbol,uint8_t color,int size){
    if(symbol==Icon::Mii){ellipse(x-size/4,y-size/2,size/2,size/2,color);rounded(x-size/3,y,size*2/3,size/2,3,color);return;}
    const unsigned id=unsigned(symbol),count=sizeof(uiart::Sizes);
    if(size<=0 || id>=sizeof(uiart::Icons)/sizeof(uiart::Icons[0])/count)return;
    unsigned match=0;
    for(unsigned i=1;i<count;++i)if(std::abs(int(uiart::Sizes[i])-size)<std::abs(int(uiart::Sizes[match])-size))match=i;
    const auto& art=uiart::Icons[id*count+match];
    const int left=x-art.width/2,top=y-art.height/2;
    for(unsigned row=0;row<art.height;++row){
        uint32_t mask=uiart::Rows[art.offset+row];
        for(unsigned column=0;mask && column<art.width;++column,mask>>=1)
            if(mask&1)rect(left+int(column),top+int(row),1,1,color);
    }
}
void Screen::picture(const uint8_t* packed,int y){
    if(!packed || y<0 || y+HEIGHT>192)return;
    for(int i=0;i<IMAGE_BYTES;++i){pixels[y*WIDTH+2*i]=uint8_t((packed[i]&15)+1);pixels[y*WIDTH+2*i+1]=uint8_t((packed[i]>>4)+1);}
}
void Screen::editing(const uint8_t* unpacked){for(int i=0;i<PIXELS;++i)pixels[i]=uint8_t((unpacked[i]&15)+1);}
void palette(uint16_t* out){
    auto rgb=[](int r,int g,int b){return uint16_t((r>>3)|((g>>3)<<5)|((b>>3)<<10));};
    for(int i=0;i<256;++i)out[i]=rgb(220,244,237);
    const int colors[16][3]={{255,255,255},{20,24,36},{45,95,225},{242,135,36},{239,207,58},{142,75,202},{214,66,85},{50,155,110},
        {165,174,193},{100,66,44},{245,142,181},{60,190,208},{31,51,122},{138,185,248},{237,214,181},{88,91,111}};
    for(int i=0;i<16;++i)out[i+1]=rgb(colors[i][0],colors[i][1],colors[i][2]);
    out[Background]=rgb(185,222,241);out[Ink]=rgb(40,77,76);out[Panel]=rgb(248,255,251);out[Accent]=rgb(20,125,148);
    out[Muted]=rgb(83,118,111);out[DarkAccent]=rgb(193,222,241);out[Highlight]=rgb(45,140,223);out[LightPanel]=rgb(255,255,255);
    out[Edge]=rgb(159,197,190);out[Shadow]=rgb(177,206,201);
    // UI-only slots: portraits and the title cutout never store these indices.
    // Keep focus calm without changing the button's frame, text or icon.
    out[FocusPanel]=rgb(222,231,232);out[FocusBackLight]=rgb(157,206,229);out[FocusBackMid]=rgb(98,168,200);
    out[ChatReceived]=rgb(230,232,236);
    for(int i=0;i<15;++i)out[GradientBase+1+i]=rgb(255-i*18/14,255-i*8/14,255-i*12/14);
    // Blue UI-only slots 64-83 are excluded from every saved/wire portrait
    // pixel. Keep the drawing and portrait palettes unchanged.
    for(int i=0;i<8;++i){
        out[ConnectionBase+i]=rgb(21+i*7,126+i*5,183+i*5);
        out[ConnectionBase+8+i]=rgb(31+i*7,140+i*5,195+i*5);
    }
    out[ConnectionLight]=rgb(178,224,245);out[ConnectionMid]=rgb(111,187,223);
    out[ConnectionEdge]=rgb(74,130,162);out[ConnectionShadow]=rgb(46,101,136);
    miiPalette(out);
}
} // namespace gp

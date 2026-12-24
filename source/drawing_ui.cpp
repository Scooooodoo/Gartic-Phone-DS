#include "drawing_ui.hpp"
#include <algorithm>
#include <cstdio>

namespace gp::drawingui {
namespace {
void button(Screen& screen,const Rect& r,const char* text,bool selected=false,bool enabled=true){
    screen.button(r.x,r.y,r.w,r.h,text,selected,enabled);
    if(selected){
        screen.rounded(r.x+2,r.y+2,r.w-4,r.h-4,4,DarkAccent);
        if(text[0])screen.label(r.x+(r.w-Screen::measure(text,TextStyle::Button))/2,r.y+7,text,TextStyle::Button);
    }
}
void eraser(Screen& s,int x,int y,uint8_t ink){
    const int outline[]{x-8,y+1,x,y-7,x+8,y+1,x+2,y+7,x-3,y+7};
    s.polygon(outline,5,ink);
    const int middle[]{x-5,y+1,x,y-4,x+5,y+1,x,y+6};s.polygon(middle,4,Panel);
    s.line(x-3,y+6,x+1,y+6,ink,2);s.line(x-1,y-2,x+4,y+3,ink,2);
}
void undo(Screen& s,int x,int y,uint8_t ink){
    s.line(x-6,y-3,x+2,y-3,ink,2);s.line(x+3,y-3,x+7,y+1,ink,2);
    s.line(x+7,y+1,x+7,y+5,ink,2);s.line(x+7,y+5,x+3,y+7,ink,2);
    const int arrow[]{x-8,y-3,x-1,y-9,x-1,y+3};s.polygon(arrow,3,ink);
}
void bin(Screen& s,int x,int y,uint8_t ink){
    s.rounded(x-6,y-5,13,14,2,ink);s.rect(x-4,y-3,9,10,Panel);
    s.line(x-1,y-1,x-1,y+5,ink);s.line(x+2,y-1,x+2,y+5,ink);
    s.line(x-8,y-7,x+8,y-7,ink,2);s.line(x-3,y-10,x+3,y-10,ink,2);
}
void clock(Screen& s,int x,int y,uint8_t ink){
    s.ellipse(x-6,y-6,13,13,ink);s.ellipse(x-4,y-4,9,9,Panel);
    s.line(x,y,x,y-3,ink);s.line(x,y,x+3,y+1,ink);
}
// Native Body type for ordinary prompts; long 120-character prompts fall back
// to Small. Word wrapping also splits uninterrupted words within the panel.
int wrap(const char* text,TextStyle style,char lines[6][TEXT_LIMIT+1]){
    int count=0;
    while(*text && count<6){
        int length=0,width=0,space=-1;
        while(text[length] && text[length]!='\n' && length<TEXT_LIMIT){
            const char letter[]{text[length],0};int next=Screen::measure(letter,style);
            if(length && width+next>216)break;
            width+=next;if(text[length]==' ')space=length;++length;
        }
        int consumed=length;
        if(text[length] && text[length]!='\n' && space>0){length=space;consumed=space+1;}
        std::memcpy(lines[count],text,size_t(length));lines[count][length]=0;++count;
        text+=consumed;if(*text=='\n')++text;while(*text==' ')++text;
    }
    return count;
}
}
const char* colorName(int color){
    static constexpr const char* names[]{"White","Black","Blue","Orange","Yellow","Purple","Red","Green",
        "Gray","Brown","Pink","Cyan","Navy","Sky blue","Cream","Slate"};
    return names[std::clamp(color,0,15)];
}
void toolbar(Screen& s,int color,int width,bool erasing,bool open,bool canUndo){
    s.rect(0,160,256,32,Background);s.rect(0,160,256,1,Edge);s.rect(0,161,256,1,LightPanel);
    button(s,Tools,"",open);s.icon(17,176,Icon::Pencil,Accent,17);
    s.rounded(30,169,15,15,3,uint8_t(color+1),Edge);
    s.rect(35,174,Widths[width],Widths[width],color==0?Muted:White);
    button(s,Eraser,"",erasing);eraser(s,75,176,Accent);
    button(s,Undo,"",false,canUndo);undo(s,116,175,canUndo?Accent:Edge);
    button(s,Clear,"");bin(s,159,176,Accent);
    button(s,Done,"");s.icon(197,176,Icon::Check,Accent,12);s.label(209,170,"Done",TextStyle::Button);
}
void tools(Screen& s,int color,int width,bool erasing){
    s.panel(3,23,250,134);s.label(12,31,"Colors & brush",TextStyle::Button);
    button(s,Close,"");s.line(229,34,237,42,Accent,2);s.line(237,34,229,42,Accent,2);
    for(int i=0;i<16;++i){
        auto r=swatch(i);bool selected=!erasing&&color==i;
        s.rounded(r.x,r.y,r.w,r.h,4,selected?Accent:Edge);
        s.rounded(r.x+2,r.y+2,r.w-4,r.h-4,3,uint8_t(i+1));
        if(selected){s.rounded(r.x+14,r.y+1,13,12,3,Panel,Accent);s.icon(r.x+20,r.y+6,Icon::Check,Accent,8);}
    }
    s.label(12,112,"Brush size",TextStyle::Small,Muted);
    static constexpr const char* sizes[]{"Fine","Medium","Broad"};
    for(int i=0;i<3;++i){auto r=brush(i);button(s,r,"",width==i);
        s.ellipse(r.x+12-Widths[i]/2,r.y+14-Widths[i]/2,Widths[i],Widths[i],Ink);
        s.label(r.x+24,r.y+9,sizes[i],TextStyle::Small);
    }
}
void dialog(Screen& s,bool leaving,bool practice,bool confirm){
    // A neutral scrim keeps the drawing visible while separating the modal.
    for(int y=0;y<192;++y)for(int x=y&1;x<256;x+=2)s.pixels[y*256+x]=Background;
    s.panel(15,43,226,103);
    s.centerLabel(57,leaving?"Leave drawing?":"Clear the drawing?",TextStyle::Heading);
    s.centerLabel(82,leaving?(practice?"Your drawing will be discarded.":"This will end the session."):"You can undo this.",TextStyle::Small,Muted);
    button(s,Cancel,"Cancel",!confirm);button(s,Confirm,leaving?"Leave":"Clear",confirm);
}
void heading(Screen& s,const char* prompt,bool practice,int round,int players,bool timed,int seconds,int duration,int submitted,int color,int width,bool erasing,int rounds,int roundDuration){
    if(roundDuration)duration=roundDuration;
    s.backdrop();s.icon(22,23,Icon::Pencil,Accent,20);
    s.label(39,12,"Draw",TextStyle::Heading);
    char text[56];
    if(practice)std::snprintf(text,sizeof(text),"Practice");
    else std::snprintf(text,sizeof(text),"Round %d / %d",round,rounds?rounds:players);
    s.label(39,29,text,TextStyle::Small,Muted);
    s.rounded(175,10,69,33,6,Panel,Edge);
    if(timed){
        clock(s,187,22,seconds<=10?Highlight:Accent);
        std::snprintf(text,sizeof(text),"%d:%02d",std::max(0,seconds)/60,std::max(0,seconds)%60);
        s.label(198,15,text,TextStyle::Button,seconds<=10?Highlight:Ink);
        s.rounded(179,35,65,3,1,DarkAccent);
        s.rect(179,35,std::clamp(seconds,0,std::max(1,duration))*65/std::max(1,duration),3,Accent);
    }else{s.label(184,18,"Untimed",TextStyle::Small,Muted);}
    s.panel(8,48,240,95);s.label(19,58,"Draw this sentence",TextStyle::Small,Muted);
    s.line(19,72,237,72,DarkAccent);
    char lines[6][TEXT_LIMIT+1]{};TextStyle style=TextStyle::Body;int count=wrap(prompt,style,lines);
    if(count>4){style=TextStyle::Compact;count=wrap(prompt,style,lines);}
    int lineHeight=style==TextStyle::Body?14:10;
    int y=78+std::max(0,(60-count*lineHeight)/2);
    for(int i=0;i<count;++i)s.label(20,y+i*lineHeight,lines[i],style);
    s.panel(8,144,240,29);s.rounded(17,150,17,17,3,erasing?uint8_t(White):uint8_t(color+1),Edge);
    if(erasing)eraser(s,25,158,Accent);
    else s.ellipse(25-Widths[width]/2,158-Widths[width]/2,Widths[width],Widths[width],color==0?Ink:White);
    std::snprintf(text,sizeof(text),"%s",erasing?"Eraser":colorName(color));s.label(42,147,text,TextStyle::Small);
    static constexpr const char* sizes[]{"Fine (1 px)","Medium (3 px)","Broad (6 px)"};s.label(42,160,sizes[width],TextStyle::Small,Muted);
    if(practice)std::snprintf(text,sizeof(text),"START: done");
    else std::snprintf(text,sizeof(text),"%d / %d done",submitted,players);
    s.label(236-Screen::measure(text,TextStyle::Small),154,text,TextStyle::Small,Muted);
    s.centerLabel(174,"L: undo   R: size   X: tools   B: back",TextStyle::Small,Muted);
}
} // namespace gp::drawingui

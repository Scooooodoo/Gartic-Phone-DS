#include "mii_editor.hpp"
#ifndef GARTIC_GUEST
#include "mii_renderer.hpp"
#include "mii_selection.hpp"
#include <nds.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
namespace gp {
namespace {

constexpr int categories[]={2,4,5,6,7,8,9,1};
constexpr const char* names[]={"Appearance","Body","Face shape","Face details","Hair","Eyebrows","Eyes","Nose","Mouth","Glasses","Mustache","Beard","Mole","Shirt color"};
uint8_t& choice(Avatar& a,int tab){switch(tab){case 2:return a.face;case 3:return a.feature;case 4:return a.hair;case 5:return a.brows;case 6:return a.eyes;case 7:return a.nose;case 8:return a.mouth;case 9:return a.glasses;case 10:return a.mustache;case 11:return a.beard;case 12:return a.mole;default:return a.shirt;}}
void choose(Avatar& a,int tab,unsigned id){auto& p=choice(a,tab);if(p==id)return;p=uint8_t(id);if(tab==5)a.browRotation=uint8_t(neutralBrowRotation(id));if(tab==6)a.eyeRotation=uint8_t(neutralEyeRotation(id));}
enum Art {Tface_w,Tface_a,Thair_w,Thair_a,Teyebrow_w,Teyebrow_a,Teye_w,Teye_a,Tnose_w,Tnose_a,Tmouth_w,Tmouth_a,Tetc_w,Tetc_a,Tbody_w,Tbody_a,
 Tfaceline_a,Tfaceline_w,Tfacetex_a,Tfacetex_w,Tglass_w,Tglass_a,Tmustache_w,Tmustache_a,Tmole_w,Tmole_a,Tbeard_w,Tbeard_a,Back_w,Next_w,Height_bar,Weight_bar,Bodyheight_w,Mirror_w,Up_w,Down_w,Big_w,Small_w,Rotate_right_w,Rotate_left_w,Narrow_w,Wide_w,Left_w,Right_w,Ando_w};
void button(Screen& s,int x,int y,int w,int h,const char* label,bool selected=false){
    miiselection::button(s,x,y,w,h,label,selected);
}
void sprite(Screen& s,unsigned id,int x,int y,int width=0,int height=0,bool selected=false){
    if(id>=100){unsigned part=(id-100)%100;char n[12];std::snprintf(n,sizeof(n),"%u",part+1);
        button(s,x-19,y-15,38,30,n,selected);return;}
    if(id<16){constexpr Icon icons[]={Icon::Face,Icon::Hair,Icon::Brows,Icon::Eyes,Icon::Nose,Icon::Mouth,Icon::Glasses,Icon::Shirt};
        if(selected)s.rounded(x-14,y-10,28,20,3,LightPanel);
        s.icon(x,y,icons[id/2],selected?Ink:White,16);return;}
    if(id==Height_bar||id==Weight_bar){s.rounded(x-81,y-3,162,6,3,Edge);return;}
    if(id==Bodyheight_w){s.rounded(x-4,y-7,8,14,3,Accent);return;}
    const char* label="?";int w=width?width:29,h=height?height:21;
    switch(id){case Tfaceline_a:case Tfaceline_w:label="Shape";w=48;h=19;break;
    case Tfacetex_a:case Tfacetex_w:label="Detail";w=48;h=19;break;
    case Tglass_w:case Tglass_a:label="Glasses";w=48;h=19;break;
    case Tmustache_w:case Tmustache_a:label="Stache";w=48;h=19;break;
    case Tmole_w:case Tmole_a:label="Mole";w=48;h=19;break;
    case Tbeard_w:case Tbeard_a:label="Beard";w=48;h=19;break;
    case Back_w:case Left_w:label="<";break;case Next_w:case Right_w:label=">";break;
    case Up_w:label="^";break;case Down_w:label="v";break;
    case Big_w:case Rotate_right_w:case Wide_w:label="+";break;
    case Small_w:case Rotate_left_w:case Narrow_w:label="-";break;
    case Mirror_w:label="Flip";w=56;break;case Ando_w:label="Undo";w=56;break;}
    button(s,x-w/2,y-h/2,w,h,label,selected);
}
unsigned part(int, unsigned id,bool){return 100+id;}
int category(int tab){if(tab==2 || tab==3)return 0;if(tab>=4 && tab<=8)return tab-3;if(tab>=9 && tab<=12)return 6;return 7;}
int columns(int tab){return tab==2 || tab==10 || tab==11 || tab==12?2:3;}
int firstRow(int tab){return tab>=9 && tab<=12?1:0;}
struct ChoiceBox {int x,y,w,h;};
ChoiceBox choiceBox(int tab,int i){
    if(tab==12)return {46+i*60,65,52,48};
    if(tab==10 || tab==11)return {48+i%2*60,55+i/2*50,56,46};
    int cols=columns(tab);return {(cols==2?80:59)+(i%cols)*43-21,40+(i/cols+firstRow(tab))*37-18,42,36};
}
void genderIcon(Screen& s,int cx,int y,bool female){
    const uint8_t c=female?uint8_t(7):uint8_t(3);
    s.ellipse(cx-6,y,12,12,c);
    s.rounded(cx-6,y+14,12,18,3,c);
    s.line(cx-6,y+17,cx-12,y+30,c,4);s.line(cx+6,y+17,cx+12,y+30,c,4);
    if(female){int skirt[]={cx-5,y+23,cx+5,y+23,cx+10,y+36,cx-10,y+36};s.polygon(skirt,4,c);}
    s.line(cx-4,y+(female?35:29),cx-4,y+46,c,4);s.line(cx+4,y+(female?35:29),cx+4,y+46,c,4);
}
unsigned categoryArt(int cat,bool selected){constexpr unsigned ids[][2]={{Tface_w,Tface_a},{Thair_w,Thair_a},{Teyebrow_w,Teyebrow_a},{Teye_w,Teye_a},{Tnose_w,Tnose_a},{Tmouth_w,Tmouth_a},{Tetc_w,Tetc_a},{Tbody_w,Tbody_a}};return ids[cat][selected];}
void faceCategory(Screen& s,bool selected){sprite(s,categoryArt(0,selected),17,11,0,0,selected);}
struct Property {const char* name;uint8_t* value;uint8_t low,high;unsigned minus,plus;};
int properties(Avatar& a,int tab,Property* p){
    int n=0;auto add=[&](const char* name,uint8_t& v,int lo,int hi,unsigned minus,unsigned plus){p[n++]={name,&v,uint8_t(lo),uint8_t(hi),minus,plus};};
    if(tab==4)add("Flip",a.hairFlip,0,1,Mirror_w,Mirror_w);
    if(tab==5){add("Vertical",a.browY,3,18,Up_w,Down_w);add("Size",a.browSize,0,8,Big_w,Small_w);add("Rotation",a.browRotation,0,11,Rotate_right_w,Rotate_left_w);add("Spacing",a.browSpacing,0,12,Narrow_w,Wide_w);}
    if(tab==6){add("Vertical",a.eyeY,0,18,Up_w,Down_w);add("Size",a.eyeSize,0,7,Big_w,Small_w);add("Rotation",a.eyeRotation,0,7,Rotate_right_w,Rotate_left_w);add("Spacing",a.eyeSpacing,0,12,Narrow_w,Wide_w);}
    if(tab==7){add("Vertical",a.noseY,0,18,Up_w,Down_w);add("Size",a.noseSize,0,8,Big_w,Small_w);}
    if(tab==8){add("Vertical",a.mouthY,0,18,Up_w,Down_w);add("Size",a.mouthSize,0,8,Big_w,Small_w);}
    if(tab==9){add("Vertical",a.glassesY,0,20,Up_w,Down_w);add("Size",a.glassesSize,0,7,Big_w,Small_w);}
    if(tab==10){add("Vertical",a.mustacheY,0,16,Up_w,Down_w);add("Size",a.mustacheSize,0,8,Big_w,Small_w);}
    if(tab==12){add("Vertical",a.moleY,0,30,Up_w,Down_w);add("Size",a.moleSize,0,8,Big_w,Small_w);add("Horizontal",a.moleX,0,16,Left_w,Right_w);}
    return n;
}
uint8_t* color(Avatar& a,int tab,unsigned& kind,int& n){
    kind=1;n=8;switch(tab){case 2:kind=0;n=6;return &a.skin;case 4:return &a.hairColor;case 5:return &a.browColor;case 6:kind=3;n=6;return &a.eyeColor;case 8:kind=4;n=3;return &a.mouthColor;case 9:kind=5;n=6;return &a.glassesColor;case 10:case 11:return &a.beardColor;default:n=0;return nullptr;}
}
int controlY(int tab,int row){return (tab>=9?60:35)+row*26;}
void swatches(Screen& s,const Avatar& avatar,int tab){
    Avatar a=avatar;unsigned kind;int n;auto* field=color(a,tab,kind,n);
    for(int i=0;field && i<n;++i){int y=23+i*18;s.rounded(171,y,15,15,3,miiSwatch(kind,i),*field==i?uint8_t(miiselection::Border):uint8_t(Edge));if(*field==i)s.icon(179,y+7,Icon::Check,White,8);}
}
void footer(Screen& s,MiiEditor::Stage stage,int tab){
    s.rect(0,171,256,21,DarkAccent);
    button(s,4,173,52,17,"Gender",stage==MiiEditor::Stage::Gender);
    button(s,60,173,48,17,"Face",stage==MiiEditor::Stage::Face && tab!=13);
    button(s,112,173,62,17,"Shirt",stage==MiiEditor::Stage::Face && tab==13);
    button(s,190,173,62,17,"Exit");
}
}
unsigned MiiEditor::count(unsigned tab){constexpr unsigned counts[]={0,0,8,12,72,24,48,12,24,9,4,4,2,12};return tab<14?counts[tab]:0;}
unsigned MiiEditor::style(unsigned tab,unsigned pos){return pos<count(tab)?pos:0;}
unsigned MiiEditor::position(unsigned tab,unsigned id){return id<count(tab)?id:0;}
void MiiEditor::begin(const Avatar& a,bool gender){stage_=gender?Stage::Gender:Stage::Face;tab_=2;page_=0;control_=0;controls_=false;undo_=gesture_=false;previous_=gestureStart_=a;liveDrawn_=false;}
void MiiEditor::selectTab(int tab,const Avatar& a){tab_=tab;Avatar tmp=a;unsigned pos=position(tab,choice(tmp,tab));page_=int(pos/12);control_=0;controls_=false;}
MiiEditor::Action MiiEditor::input(Avatar& a,uint32_t down,uint32_t held,bool tap,int x,int y,int startX,int startY){
    auto hit=[&](int bx,int by,int w,int h){return tap && inside(x,y,bx,by,w,h) && inside(startX,startY,bx,by,w,h);};
    if(down&KEY_TOUCH){gesture_=true;gestureStart_=a;}
    Avatar before=a;
    if((down&(KEY_B|KEY_START))||hit(190,173,62,17))return Action::Exit;
    if(hit(4,173,52,17)){stage_=Stage::Gender;controls_=false;return Action::None;}
    if(hit(60,173,48,17)){stage_=Stage::Face;selectTab(2,a);return Action::None;}
    if(hit(112,173,62,17)){stage_=Stage::Face;selectTab(13,a);return Action::None;}
    bool undoRequested=(down&KEY_SELECT)||(stage_==Stage::Face && hit(195,145,57,23));
    if(undoRequested && undo_){a=previous_;page_=int(position(tab_,choice(a,tab_))/12);undo_=false;gesture_=false;return Action::None;}
    if(stage_==Stage::Gender){
        if(down&(KEY_LEFT|KEY_RIGHT))a.body^=1;
        if(hit(45,60,66,68))a.body=0;
        if(hit(145,60,66,68))a.body=1;
        if((down&KEY_A)||hit(90,139,78,24)){stage_=Stage::Face;selectTab(2,a);}
    }else{
        int cat=category(tab_);
        if(down&KEY_L){cat=(cat+7)%8;selectTab(categories[cat],a);}
        if(down&KEY_R){cat=(cat+1)%8;selectTab(categories[cat],a);}
        for(int i=0;i<8;++i)if(hit(1,i*21,32,21))selectTab(categories[i],a);
        if(tab_==2 || tab_==3){if(hit(53,1,48,19))selectTab(2,a);if(hit(103,1,48,19))selectTab(3,a);}
        if(tab_>=9 && tab_<=12){constexpr int t[]={9,10,12,11};for(int i=0;i<4;++i)if(hit(53+(i%2)*50,1+(i/2)*20,48,19))selectTab(t[i],a);}
        if(tab_==1 || tab_==13){if(hit(45,1,64,19))selectTab(1,a);if(hit(114,1,64,19))selectTab(13,a);}
        if(down&KEY_Y){controls_=!controls_;control_=0;}
        if(tab_==1){
            uint8_t* fields[]={&a.height,&a.build};
            if(down&(KEY_UP|KEY_DOWN))control_=1-control_;
            for(int i=0;i<2;++i){int by=53+i*54;
                bool drag=(held&KEY_TOUCH) && inside(startX,startY,42,by-15,206,44);
                if(drag || hit(42,by-15,206,44)){control_=i;*fields[i]=uint8_t(std::clamp((x-64)*128/162,0,128));}
                if(i==control_&&(down&KEY_LEFT))*fields[i]=uint8_t(std::max(0,int(*fields[i])-1));
                if(i==control_&&(down&KEY_RIGHT))*fields[i]=uint8_t(std::min(128,int(*fields[i])+1));
            }
        }else{
            int n=int(count(tab_)),pages=(n+11)/12;
            if((down&KEY_X)||(pages>1 && hit(125,0,23,21)))page_=(page_+1)%pages;
            if(pages>1 && hit(57,0,23,21))page_=(page_+pages-1)%pages;
            if(!controls_){int pos=int(position(tab_,choice(a,tab_))),step=0;if(down&KEY_LEFT)step=-1;if(down&KEY_RIGHT)step=1;if(down&KEY_UP)step=-columns(tab_);if(down&KEY_DOWN)step=columns(tab_);
                if(step){pos=(pos+step+n)%n;choose(a,tab_,style(tab_,unsigned(pos)));page_=pos/12;}}
            int visible=std::min(12-firstRow(tab_)*3,n-page_*12);
            for(int i=0;i<visible;++i){auto b=choiceBox(tab_,i);
                if(hit(b.x,b.y,b.w,b.h))choose(a,tab_,style(tab_,unsigned(page_*12+i)));}
            unsigned kind;int colors;auto* field=color(a,tab_,kind,colors);
            for(int i=0;field && i<colors;++i)if(hit(170,22+i*18,17,17))*field=uint8_t(i);
            Property props[4];int total=properties(a,tab_,props);int focusCount=total+(field?1:0);
            if(controls_ && focusCount){if(down&KEY_UP)control_=(control_+focusCount-1)%focusCount;if(down&KEY_DOWN)control_=(control_+1)%focusCount;}
            if(controls_ && field && control_==total){if(down&KEY_LEFT)*field=uint8_t((*field+colors-1)%colors);if(down&(KEY_RIGHT|KEY_A))*field=uint8_t((*field+1)%colors);}
            for(int i=0;i<total;++i){int cy=controlY(tab_,i)+13,delta=0;
                bool reversed=props[i].minus==Big_w || props[i].minus==Rotate_right_w;
                if(tab_!=4 && hit(192,cy-12,30,24))delta=reversed?1:-1;
                if(tab_!=4 && hit(224,cy-12,30,24))delta=reversed?-1:1;
                if(controls_&&control_==i&&(down&KEY_LEFT))delta=reversed?1:-1;
                if(controls_&&control_==i&&(down&(KEY_RIGHT|KEY_A)))delta=reversed?-1:1;
                if(tab_==4 && hit(193,62,61,24))delta=1;
                if(delta){control_=i;*props[i].value=tab_==4?uint8_t(!a.hairFlip):uint8_t(std::clamp(int(*props[i].value)+delta,int(props[i].low),int(props[i].high)));}}
        }
    }
    if(std::memcmp(&before,&a,sizeof(a))){previous_=gesture_?gestureStart_:before;undo_=true;}
    if(tap || !(held&KEY_TOUCH))gesture_=false;
    return Action::None;
}
void MiiEditor::draw(Screen& top,Screen& bottom,const Avatar& a,const MiiPhoto& photo,const MiiHead* head,bool livePreview)const{
    const uint32_t key=unsigned(stage_)|(unsigned(tab_)<<2)|(unsigned(page_)<<6)|(unsigned(control_)<<10)|(unsigned(controls_)<<14)|(unsigned(undo_)<<15);
    // Size/rotation/position change only the live 3D view. The bitmap menu
    // shows a selected part, color and focus, not those numeric settings.
    Avatar menu;
    if(stage_==Stage::Gender)menu.body=a.body;
    else if(tab_==1){menu.height=a.height;menu.build=a.build;}
    else{Avatar copy=a;choice(menu,tab_)=choice(copy,tab_);unsigned kind;int count;auto* field=color(copy,tab_,kind,count);if(field)*color(menu,tab_,kind,count)=*field;}
    const uint32_t menuKey=controls_?key:key&~(15u<<10);
    if(livePreview && liveDrawn_ && liveTop_==&top && liveBottom_==&bottom && liveDrawKey_==menuKey && !std::memcmp(&menu,&liveDrawAvatar_,sizeof(menu)))return;
    liveDrawn_=livePreview;liveDrawKey_=menuKey;liveDrawAvatar_=menu;liveTop_=&top;liveBottom_=&bottom;
    top.backdrop(true);bottom.clear(Panel);bottom.rect(0,0,34,171,DarkAccent);
    const char* title=stage_==Stage::Gender?"Choose gender":names[tab_];
    if(!livePreview && stage_==Stage::Face && tab_!=1 && tab_!=13){
        if(head){for(int y=0;y<MII_HEAD_SIZE;++y)for(int x=0;x<MII_HEAD_SIZE;++x){int dx=128-MII_HEAD_SIZE/2+x,dy=95-MII_HEAD_SIZE/2+y;uint8_t c=head->pixels[y*MII_HEAD_SIZE+x];if(c && dy>=0 && dy<192)top.pixels[dy*256+dx]=c;}}
        else top.photoHead(128,95,112,photo);
    }else if(!livePreview)top.photo(128,184,158,photo);
    top.rounded(2,2,252,21,3,Panel,Edge);top.centerLabel(5,title,TextStyle::Button,Ink);
    top.rect(0,176,256,16,Panel);top.centerLabel(178,stage_==Stage::Face?"L/R: category  X: page  Y: controls":"B / START: exit",TextStyle::Small,Ink);
    if(stage_==Stage::Gender){
        bottom.rect(0,0,231,171,Panel);bottom.centerLabel(21,"Choose your Mii's gender",TextStyle::Body,Ink);
        button(bottom,45,60,66,68,"",a.body==0);button(bottom,145,60,66,68,"",a.body==1);
        for(int i=0;i<2;++i)genderIcon(bottom,78+i*100,65,i!=0);
        bottom.label(61,115,"Male",TextStyle::Small,Ink);bottom.label(155,115,"Female",TextStyle::Small,Ink);button(bottom,90,139,78,24,"Next");
    }else{
        int cat=category(tab_);faceCategory(bottom,cat==0);
        for(int i=1;i<8;++i)sprite(bottom,categoryArt(i,i==cat),17,11+i*21,0,0,i==cat);
        if(tab_==1 || tab_==13){button(bottom,45,1,64,19,"Body",tab_==1);button(bottom,114,1,64,19,"Shirt",tab_==13);}
        if(tab_==1){
            uint8_t v[]={a.height,a.build};const unsigned bar[]={Height_bar,Weight_bar};
            for(int i=0;i<2;++i){int y=53+i*54;sprite(bottom,bar[i],145,y+8);sprite(bottom,Bodyheight_w,64+int(v[i])*162/128,y+8);char text[30];std::snprintf(text,sizeof(text),"%s  %u",i?"Build":"Height",unsigned(v[i]));bottom.label(66,y-23,text,TextStyle::Small,Ink);}
        }else{
            int n=int(count(tab_)),pages=(n+11)/12,row=firstRow(tab_);
            if(tab_==2 || tab_==3){sprite(bottom,tab_==2?Tfaceline_a:Tfaceline_w,77,10,0,0,tab_==2);sprite(bottom,tab_==3?Tfacetex_a:Tfacetex_w,127,10,0,0,tab_==3);}
            else if(tab_>=9 && tab_<=12){const unsigned ids[][2]={{Tglass_w,Tglass_a},{Tmustache_w,Tmustache_a},{Tmole_w,Tmole_a},{Tbeard_w,Tbeard_a}};constexpr int t[]={9,10,12,11};for(int i=0;i<4;++i)sprite(bottom,ids[i][tab_==t[i]],77+(i%2)*50,10+(i/2)*20,0,0,tab_==t[i]);}
            else if(tab_!=13 && pages>1){sprite(bottom,Back_w,69,10);sprite(bottom,Next_w,135,10);char page[32];std::snprintf(page,sizeof(page),"%d/%d",page_+1,pages);bottom.label(88,6,page,TextStyle::Small,Ink);}
            Avatar temp=a;int selected=choice(temp,tab_);int visible=std::min(12-row*3,n-page_*12);
            for(int i=0;i<visible;++i){unsigned id=style(tab_,unsigned(page_*12+i));auto b=choiceBox(tab_,i);int cx=b.x+b.w/2,cy=b.y+b.h/2;bool chosen=int(id)==selected;
                if(tab_==12){button(bottom,b.x,b.y,b.w,b.h,"",chosen);bottom.ellipse(cx-16,cy-17,32,34,Edge);bottom.ellipse(cx-14,cy-15,28,30,LightPanel);if(id)bottom.ellipse(cx-9,cy+3,4,4,Ink);}
                else if(tab_==13){bottom.rounded(cx-21,cy-18,42,36,3,miiSwatch(2,id),chosen?uint8_t(miiselection::Border):uint8_t(Ink));}
                else sprite(bottom,part(tab_,id,chosen),cx,cy,tab_==10 || tab_==11?b.w:0,tab_==10 || tab_==11?b.h:0,chosen);
                if(chosen)bottom.icon(cx+15,cy-12,Icon::Check,miiselection::Border,7);
            }
            swatches(bottom,a,tab_);
            Property p[4];int total=properties(temp,tab_,p);
            for(int i=0;i<total;++i){int cy=controlY(tab_,i)+13;if(tab_==4){sprite(bottom,Mirror_w,223,74);break;}sprite(bottom,p[i].minus,207,cy);sprite(bottom,p[i].plus,239,cy);
                if(controls_ && control_==i)bottom.rect(189,cy-10,2,20,miiselection::Border);}
        }
        if(undo_)sprite(bottom,Ando_w,223,157);
    }
    footer(bottom,stage_,tab_);
}
}
#endif

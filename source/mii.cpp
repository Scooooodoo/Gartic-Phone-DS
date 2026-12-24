// Original geometry-based portrait renderer for the public edition.
// No commercial models, textures, captures, executable code or artwork.
#include "avatar.hpp"
#include "mii_photo.hpp"
#include "mii_renderer.hpp"
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
namespace gp {
namespace {
struct Portrait {
    MiiPhoto& p;
    void oval(int cx,int cy,int rx,int ry,uint8_t c){
        if(rx<=0||ry<=0)return;
        for(int y=std::max(0,cy-ry);y<=std::min(159,cy+ry);++y)
            for(int x=std::max(0,cx-rx);x<=std::min(95,cx+rx);++x){
                int dx=x-cx,dy=y-cy;
                if(dx*dx*ry*ry+dy*dy*rx*rx<=rx*rx*ry*ry)p.pixels[y*96+x]=c;
            }
    }
    void line(int x0,int y0,int x1,int y1,int width,uint8_t c){
        int steps=std::max(std::abs(x1-x0),std::abs(y1-y0));
        for(int i=0;i<=steps;++i)oval(x0+(x1-x0)*i/std::max(1,steps),y0+(y1-y0)*i/std::max(1,steps),width,width,c);
    }
};
void paint(const Avatar& a,MiiPhoto& photo){
    photo=MiiPhoto{};Portrait p{photo};
    const uint8_t skin=miiSwatch(0,a.skin),hair=miiSwatch(1,a.hairColor),shirt=miiSwatch(2,a.shirt);
    const uint8_t dark=255,white=17,eye=miiSwatch(3,a.eyeColor),lips=miiSwatch(4,a.mouthColor);
    int bodyW=20+a.build/8+3*a.body,bodyH=24+a.height/6;
    p.oval(48,156-bodyH/2,bodyW,bodyH/2,shirt);
    p.line(48-bodyW+5,136,48-bodyW+1,152,5,shirt);
    p.line(48+bodyW-5,136,48+bodyW-1,152,5,shirt);
    p.oval(48,107,11,15,skin);
    int rx=26+a.face%4*2,ry=36-a.face/4*3;
    p.oval(48,64,rx+1,ry+1,dark);p.oval(48,63,rx,ry,skin);
    p.oval(48-rx,65,5,8,skin);p.oval(48+rx,65,5,8,skin);
    if(a.hair){
        int h=13+a.hair%7,offset=int(a.hair%9)-4;
        if(a.hairFlip)offset=-offset;
        p.oval(48+offset,41,rx+2,h,hair);
        for(int i=0;i<1+a.hair%4;++i)
            p.oval(36+int(i)*8+offset,44+int((a.hair+i*3)%10),7,6,hair);
        if(a.hair%3==0){p.oval(48-rx,57,5,19,hair);p.oval(48+rx,57,5,19,hair);}
    }
    int ex=10+a.eyeSpacing,ey=58+int(a.eyeY)-12;
    int es=2+a.eyeSize/2;
    for(int sign:{-1,1}){
        int x=48+sign*ex,tilt=(int(a.eyeRotation)-4)*sign;
        p.oval(x,ey,es+2,es,white);p.oval(x+(a.eyes%3)-1,ey,es,es,eye);
        p.oval(x,ey,1+(a.eyes%2),2,dark);p.oval(x-1,ey-1,1,1,white);
        if(a.eyes%4==0)p.line(x-es-1,ey-tilt,x+es+1,ey+tilt,1,dark);
        int bx=48+sign*(10+a.browSpacing),by=ey-9+int(a.browY)-10;
        int bw=3+a.browSize,bt=(int(a.browRotation)-6)*sign;
        p.line(bx-bw,by-bt/2,bx+bw,by+bt/2,1+a.brows%2,miiSwatch(1,a.browColor));
        if(a.glasses){
            uint8_t c=miiSwatch(5,a.glassesColor);int gr=6+a.glassesSize;
            p.oval(x,ey+int(a.glassesY)-10,gr+1,gr+1,c);
            p.oval(x,ey+int(a.glassesY)-10,gr-1,gr-1,white);
            p.oval(x,ey+int(a.glassesY)-10,2,2,eye);
        }
    }
    if(a.glasses)p.line(48-ex+8,ey+int(a.glassesY)-10,48+ex-8,ey+int(a.glassesY)-10,1,miiSwatch(5,a.glassesColor));
    int ny=70+int(a.noseY)-9;
    p.oval(48+int(a.nose%3)-1,ny,2+a.noseSize/3,2+a.nose%4,skin);
    p.line(46,ny+2,50,ny+2,1,dark);
    if(a.beard)p.oval(48,90,12+a.beard*2,4+a.beard*2,miiSwatch(1,a.beardColor));
    int my=82+int(a.mouthY)-13,mw=4+a.mouthSize;
    if(a.mouth%3==0)p.oval(48,my,mw,2+a.mouth%4,lips);
    else {p.line(48-mw,my,48,my+2,1,lips);p.line(48,my+2,48+mw,my,1,lips);}
    if(a.mustache){int y=my-6+int(a.mustacheY)-10;for(int sign:{-1,1})p.oval(48+sign*5,y,3+a.mustacheSize/2,2,miiSwatch(1,a.beardColor));}
    if(a.mole)p.oval(34+int(a.moleX),54+int(a.moleY),1+a.moleSize/4,1+a.moleSize/4,dark);
    if(a.feature)for(int i=0;i<a.feature%4+1;++i){p.oval(31+int(i)*3,75,1,1,lips);p.oval(65-int(i)*3,75,1,1,lips);}
}
}
void renderOriginalPortrait(const Avatar& a,MiiPhoto& photo){paint(a,photo);}
#ifndef GARTIC_GUEST
bool renderMiiPhoto(const Avatar& a,MiiPhoto& photo){if(!validAvatar(a))return false;paint(a,photo);return true;}
bool renderMiiHead(const Avatar& a,MiiHead& head){
    MiiPhoto photo;if(!renderMiiPhoto(a,photo))return false;
    for(int y=0;y<160;++y)for(int x=0;x<160;++x)head.pixels[y*160+x]=photo.pixels[(y*100/160)*96+x*96/160];
    return true;
}
bool validateMiiRenderer(){return true;}
#endif
}

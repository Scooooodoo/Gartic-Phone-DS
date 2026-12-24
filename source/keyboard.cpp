#include "keyboard.hpp"
#include <algorithm>
#include <cstdlib>
#include <limits>
namespace gp {
int keyboardKeys(Key* keys,bool symbols){
    int n=0;
    auto row=[&](const char* chars,int x,int y,int width){for(int i=0;chars[i];++i)keys[n++]={x+i*width,y,width-2,23,chars[i],KeyAction::Character};};
    row("1234567890",8,56,24);
    if(symbols){row("!@#$%^&*()",8,82,24);row("-_=+[]{}<>",8,108,24);row("\\|;:'\",./?`~",8,134,20);}
    else{row("qwertyuiop",8,82,24);row("asdfghjkl",11,108,26);row("zxcvbnm",8,134,26);keys[n++]={194,134,52,23,0,KeyAction::Erase};}
    keys[n++]={8,162,42,24,0,symbols?KeyAction::Erase:KeyAction::Shift};
    keys[n++]={54,162,44,24,0,KeyAction::Symbols};keys[n++]={102,162,62,24,' ',KeyAction::Character};keys[n++]={168,162,78,24,0,KeyAction::Finish};return n;
}
int keyboardFocus(const Key* keys,int count,int current,int dx,int dy){
    if(count<=0)return 0;
    current=std::clamp(current,0,count-1);int result=current,best=std::numeric_limits<int>::max();
    const auto& from=keys[current];int x=from.x*2+from.w,y=from.y*2+from.h;
    for(int i=0;i<count;++i){const auto& to=keys[i];int xx=to.x*2+to.w,yy=to.y*2+to.h;
        if(dx && yy==y && (xx-x)*dx>0){int distance=std::abs(xx-x);if(distance<best){best=distance;result=i;}}
        if(dy && (yy-y)*dy>0){int distance=std::abs(yy-y)*512+std::abs(xx-x);if(distance<best){best=distance;result=i;}}
    }return result;
}
}

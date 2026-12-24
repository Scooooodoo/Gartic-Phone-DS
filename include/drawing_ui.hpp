#pragma once
#include "ui.hpp"

namespace gp::drawingui {
// The image remains 256 x 160. Only the lower 32 display rows hold controls.
struct Rect { int x,y,w,h; };
inline constexpr Rect Tools{4,163,48,26}, Eraser{56,163,38,26}, Undo{98,163,38,26},
    Clear{140,163,38,26}, Done{182,163,70,26}, Close{220,30,26,21},
    Cancel{25,108,99,30}, Confirm{132,108,99,30};
inline constexpr int Widths[]{1,3,6};
inline constexpr Rect swatch(int index){return {9+(index%8)*30,55+(index/8)*29,28,26};}
inline constexpr Rect brush(int index){return {9+index*80,122,77,29};}
const char* colorName(int color);
void toolbar(Screen& screen,int color,int width,bool erasing,bool open,bool canUndo);
void tools(Screen& screen,int color,int width,bool erasing);
void dialog(Screen& screen,bool leaving,bool practice,bool confirm);
void heading(Screen& screen,const char* prompt,bool practice,int round,int players,
    bool timed,int seconds,int duration,int submitted,int color,int width,bool erasing,int rounds=0,int roundDuration=0);
} // namespace gp::drawingui

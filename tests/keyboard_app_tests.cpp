// Test compiler access permits inspecting actual App text without OCR.
#include "fake_radio.hpp"
#include "keyboard.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
using namespace gp;
int main(){
 fake::reset();auto a=std::make_unique<App>();a->initialize(false);a->editName();uint32_t now=1;
 auto key=[&](uint32_t k){now+=17;fake::deliver(now);a->frame(now,k,0,0,0,0);};
 auto tap=[&](int x,int y){now+=17;fake::deliver(now);a->frame(now,KEY_TOUCH,KEY_TOUCH,0,x,y);now+=17;fake::deliver(now);a->frame(now,0,0,KEY_TOUCH,x,y);};
 auto erase=[&](){while(a->input_[0])key(KEY_B);};
 auto character=[&](char c){bool upper=c>='A'&&c<='Z';char value=upper?char(c-'A'+'a'):c;Key keys[KEYBOARD_MAX_KEYS];int found=-1,count=keyboardKeys(keys,a->symbols_);
  for(int i=0;i<count;++i)if(keys[i].action==KeyAction::Character && keys[i].value==value)found=i;
  if(found<0){key(KEY_X);count=keyboardKeys(keys,a->symbols_);for(int i=0;i<count;++i)if(keys[i].action==KeyAction::Character && keys[i].value==value)found=i;}
  assert(found>=0);if(a->shifted_!=upper)key(KEY_L);auto k=keys[found];tap(k.x+k.w/2,k.y+k.h/2);
 };
 erase();key(KEY_START);assert(a->page_==App::Page::Name);
 for(int c=32;c<=126;++c){character(char(c));assert(std::strlen(a->input_)==1 && a->input_[0]==c);key(KEY_B);assert(!a->input_[0]);}
 const char* name="A1!@#_+-?9";for(const char* c=name;*c;++c)character(*c);
 character('X');assert(!std::strcmp(a->input_,name));if(!a->symbols_)key(KEY_X);tap(24,174);assert(std::strlen(a->input_)==9);character('9');key(KEY_START);assert(!std::strcmp(a->name_,name));
#ifdef GARTIC_GUEST
 assert(a->page_==App::Page::Presets && a->guest_);
#else
 assert(a->page_==App::Page::Home && !a->guest_);
#endif
 a->editName();erase();key(KEY_DOWN);key(KEY_A);assert(!std::strcmp(a->input_,"q"));
 tap(72,174);assert(a->symbols_);key(KEY_UP);key(KEY_A);assert(std::strlen(a->input_)==2);tap(72,174);assert(!a->symbols_);tap(24,174);tap(121,145);assert(a->input_[2]=='B');
 a->input_[0]=0;std::string text;
 for(unsigned i=0;i<TEXT_LIMIT+3;++i){char c=char(32+i%95);Key keys[KEYBOARD_MAX_KEYS];bool upper=c>='A'&&c<='Z';char value=upper?char(c-'A'+'a'):c;int found=-1;
  for(bool symbols:{false,true}){int count=keyboardKeys(keys,symbols);for(int j=0;j<count;++j)if(keys[j].action==KeyAction::Character && keys[j].value==value){a->symbols_=symbols;found=j;break;}if(found>=0)break;}
  assert(found>=0);a->shifted_=upper;a->keyFocus_=found;a->click_=false;a->handleKeyboard(KEY_A,false);if(i<TEXT_LIMIT)text+=c;assert(text==a->input_);
 }
 a->handleKeyboard(KEY_B,false);assert(std::strlen(a->input_)==TEXT_LIMIT-1);
 std::puts("PASS actual App keyboard: all printable ASCII via touch, Shift, digits, page switches, delete, D-pad/A, name confirmation, and 10/120-character boundaries");
}

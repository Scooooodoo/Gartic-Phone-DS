#include "keyboard.hpp"
#include "mint_fonts.hpp"
#include <cassert>
#include <cstdio>
#include <set>
#include <vector>
using namespace gp;
int main(){
 std::set<char> characters;
 for(bool symbols:{false,true}){
  Key keys[KEYBOARD_MAX_KEYS];int n=keyboardKeys(keys,symbols);assert(n>0 && n<=int(KEYBOARD_MAX_KEYS));
  for(int i=0;i<n;++i){const auto& k=keys[i];assert(k.x>=0 && k.y>=50 && k.x+k.w<=256 && k.y+k.h<=192);
   if(k.action==KeyAction::Character){assert(k.value>=32 && k.value<=126);characters.insert(k.value);if(k.value>='a'&&k.value<='z')characters.insert(char(k.value-'a'+'A'));}
   for(int j=i+1;j<n;++j){const auto& q=keys[j];assert(k.x+k.w<=q.x || q.x+q.w<=k.x || k.y+k.h<=q.y || q.y+q.h<=k.y);}
  }
  std::vector<bool> reached(n);std::vector<int> queue{0};reached[0]=true;
  for(size_t at=0;at<queue.size();++at)for(auto d:{std::pair<int,int>{-1,0},{1,0},{0,-1},{0,1}}){int next=keyboardFocus(keys,n,queue[at],d.first,d.second);assert(next>=0 && next<n);if(!reached[next]){reached[next]=true;queue.push_back(next);}}
  for(bool value:reached)assert(value);
  for(int i=0;i<10;++i)assert(keys[i].value=="1234567890"[i]);
  assert(keys[n-3].action==KeyAction::Symbols && keys[n-2].value==' ' && keys[n-1].action==KeyAction::Finish);
 }
 for(int c=32;c<=126;++c)assert(characters.count(char(c)));
 assert(characters.size()==95);
 for(const auto* f:{&mintfont::SmallFont,&mintfont::ButtonFont})for(int c=33;c<=126;++c){assert(f->widths[c-32]>0);bool visible=false;for(int y=0;y<f->height;++y)visible|=f->rows[(c-32)*f->height+y]!=0;assert(visible);}
 std::puts("PASS keyboard: all 95 printable ASCII characters, visible font glyphs, digits on both pages, bounded nonoverlapping touch targets and complete D-pad reachability");
}

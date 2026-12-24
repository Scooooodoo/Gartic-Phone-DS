#pragma once
#include <cstdint>
namespace gp {
enum class KeyAction:uint8_t {Character,Erase,Shift,Finish,Symbols};
struct Key {int x,y,w,h;char value;KeyAction action;};
constexpr unsigned KEYBOARD_MAX_KEYS=48;
int keyboardKeys(Key* keys,bool symbols);
int keyboardFocus(const Key* keys,int count,int current,int dx,int dy);
}

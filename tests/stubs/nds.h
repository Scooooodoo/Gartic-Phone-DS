#pragma once
#include <cstdint>
enum : uint32_t {
    KEY_A=1, KEY_B=2, KEY_SELECT=4, KEY_START=8, KEY_RIGHT=16, KEY_LEFT=32,
    KEY_UP=64, KEY_DOWN=128, KEY_R=256, KEY_L=512, KEY_X=1024, KEY_Y=2048, KEY_TOUCH=4096
};
struct TestPersonalData { uint16_t name[10]{}; uint8_t nameLen=0, birthDay=1; };
extern TestPersonalData* PersonalData;

#pragma once
#include <cstdint>
struct Wifi_AccessPoint {
    struct { uint8_t players_current=1, players_max=8; uint32_t game_id=0; } nintendo;
};
enum Wifi_MPPacketType { WIFI_MPTYPE_DATA };

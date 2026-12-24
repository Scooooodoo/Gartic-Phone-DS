#pragma once
#include "avatar.hpp"
#include "mii_photo.hpp"
namespace gp {
#ifndef GARTIC_GUEST
constexpr uint32_t MII_RENDER_REVISION=0x00082400;
bool renderMiiPhoto(const Avatar& avatar,MiiPhoto& photo);
// Creator-only cache. Never saved or sent; network portraits remain 96 x 160.
constexpr int MII_HEAD_SIZE=160;
struct MiiHead {uint8_t pixels[MII_HEAD_SIZE*MII_HEAD_SIZE]{};};
bool renderMiiHead(const Avatar& avatar,MiiHead& head);
bool validateMiiRenderer();
class Screen;
#endif
}

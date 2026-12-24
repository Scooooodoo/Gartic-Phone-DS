#pragma once
#include "avatar.hpp"
#ifndef GARTIC_GUEST
namespace gp {
// Original DS engine's 74-byte little-endian appearance record. Names/IDs stay zero.
bool encodeNativeMiiRecord(const Avatar& avatar,uint8_t* out);
}
#endif

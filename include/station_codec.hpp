#pragma once
#include <cstddef>
#include <cstdint>
namespace gp {
bool stationCompressed(const uint8_t* data,size_t size);
size_t stationExpandedSize(const uint8_t* data,size_t size);
bool unpackStation(const uint8_t* data,size_t size,uint8_t* output,size_t capacity);
}

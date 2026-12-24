#include "core.hpp"
#include <algorithm>
#include <cstdlib>
#include <new>

namespace gp {
bool validDuration(uint16_t seconds) {
    for (auto preset : TIMER_PRESETS) if (preset == seconds) return true;
    return false;
}
size_t compressImage(const uint8_t* packed, uint8_t* out, size_t capacity) {
    if (!packed || !out) return 0;
    size_t i = 0, used = 0;
    auto runAt = [&](size_t at) {
        size_t n = 1;
        while (n < 128 && at + n < IMAGE_BYTES && packed[at + n] == packed[at]) ++n;
        return n;
    };
    while (i < IMAGE_BYTES) {
        size_t run = runAt(i);
        if (run >= 3) {
            if (used + 2 > capacity) return 0;
            out[used++] = uint8_t(0x80 | (run - 1)); out[used++] = packed[i]; i += run;
        } else {
            size_t start = i;
            do { ++i; } while (i < IMAGE_BYTES && i - start < 128 && runAt(i) < 3);
            size_t n = i - start;
            if (used + 1 + n > capacity) return 0;
            out[used++] = uint8_t(n - 1); std::memcpy(out + used, packed + start, n); used += n;
        }
    }
    return used < IMAGE_BYTES ? used : 0;
}
bool decompressImage(const uint8_t* data, size_t length, uint8_t* packed) {
    if (!data || !packed || !length || length >= IMAGE_BYTES) return false;
    size_t i = 0, used = 0;
    while (i < length) {
        uint8_t token = data[i++]; size_t n = (token & 0x7F) + 1;
        if (used + n > IMAGE_BYTES) return false;
        if (token & 0x80) {
            if (i >= length) return false;
            std::memset(packed + used, data[i++], n);
        } else {
            if (n > length - i) return false;
            std::memcpy(packed + used, data + i, n); i += n;
        }
        used += n;
    }
    return used == IMAGE_BYTES;
}
uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < n; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
void packImage(const uint8_t* pixels, uint8_t* packed) {
    for (int i = 0; i < IMAGE_BYTES; ++i) packed[i] = (pixels[i * 2] & 15) | ((pixels[i * 2 + 1] & 15) << 4);
}
void unpackImage(const uint8_t* packed, uint8_t* pixels) {
    for (int i = 0; i < IMAGE_BYTES; ++i) {
        pixels[i * 2] = packed[i] & 15;
        pixels[i * 2 + 1] = packed[i] >> 4;
    }
}
void Canvas::reset() { std::memset(pixels, 0, sizeof(pixels)); next_ = count_ = 0; }
void Canvas::beginStroke() {
    packImage(pixels, history_[next_]);
    next_ = (next_ + 1) % 4;
    count_ = std::min(4, count_ + 1);
}
void Canvas::dot(int x, int y, uint8_t color, int width) {
    width = std::max(1, std::min(width, 8));
    int left = -(width / 2), right = (width - 1) / 2;
    for (int dy = left; dy <= right; ++dy) for (int dx = left; dx <= right; ++dx) {
        int px = x + dx, py = y + dy;
        if (px >= 0 && px < WIDTH && py >= 0 && py < HEIGHT) pixels[py * WIDTH + px] = color & 15;
    }
}
void Canvas::line(int x0, int y0, int x1, int y1, uint8_t color, int width) {
    x0 = std::max(0, std::min(x0, WIDTH - 1)); x1 = std::max(0, std::min(x1, WIDTH - 1));
    y0 = std::max(0, std::min(y0, HEIGHT - 1)); y1 = std::max(0, std::min(y1, HEIGHT - 1));
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1, error = dx + dy;
    while (true) {
        dot(x0, y0, color, width);
        if (x0 == x1 && y0 == y1) break;
        int twice = 2 * error;
        if (twice >= dy) { error += dy; x0 += sx; }
        if (twice <= dx) { error += dx; y0 += sy; }
    }
}
void Canvas::clear() { beginStroke(); std::memset(pixels, 0, sizeof(pixels)); }
bool Canvas::undo() {
    if (!count_) return false;
    next_ = (next_ + 3) % 4;
    unpackImage(history_[next_], pixels);
    --count_;
    return true;
}
Archive::~Archive(){for(auto& image:images_)delete[] image.data;}
void Archive::reset(int players,int rounds,const EntryKind* kinds) {
    for(auto& image:images_){delete[] image.data;image={};}
    players_ = players >= 2 && players <= MAX_PLAYERS ? players : 0;
    rounds_=rounds?rounds:players_;
    if(rounds_<1 || rounds_>MAX_ROUNDS)players_=rounds_=0;
    for(int i=0;i<MAX_ROUNDS;++i)kinds_[i]=kinds?kinds[i]:outputKind(i);
    usedImages_ = 0;
    for (auto& chain : entries_) for (auto& e : chain) e = Entry{};
}
bool Archive::valid(int chain, int stage, int author, EntryKind kind) const {
    return players_ && chain >= 0 && chain < players_ && stage >= 0 && stage < rounds_
        && author == contributor(chain, stage, players_) && kind == kinds_[stage]
        && entries_[chain][stage].kind == EntryKind::None;
}
bool Archive::storeText(int chain, int stage, int author, const char* text, size_t length) {
    if (!valid(chain, stage, author, EntryKind::Text) || !text || !length || length > TEXT_LIMIT) return false;
    for (size_t i = 0; i < length; ++i) if (uint8_t(text[i]) < 32 || uint8_t(text[i]) > 126) return false;
    Entry& e = entries_[chain][stage]; e.kind = EntryKind::Text; e.author = uint8_t(author); e.length = uint16_t(length);
    std::memcpy(e.text, text, length); e.text[length] = 0;
    return true;
}
bool Archive::storeImage(int chain, int stage, int author, const uint8_t* pixels, size_t length) {
    if (!valid(chain, stage, author, EntryKind::Image) || !pixels || length != IMAGE_BYTES || usedImages_ >= MAX_IMAGES) return false;
    size_t lengthStored=pixels==decoded_?0:compressImage(pixels,decoded_,sizeof(decoded_));
    if(!lengthStored)lengthStored=IMAGE_BYTES;
    auto* stored=new(std::nothrow) uint8_t[lengthStored];if(!stored)return false;
    std::memcpy(stored,lengthStored<IMAGE_BYTES?decoded_:pixels,lengthStored);
    Entry& e = entries_[chain][stage]; e.kind = EntryKind::Image; e.author = uint8_t(author); e.length = IMAGE_BYTES;
    e.imageIndex = uint8_t(usedImages_++);images_[e.imageIndex]={stored,uint16_t(lengthStored)};
    return true;
}
const uint8_t* Archive::imageData(int index)const{
    if(index<0 || index>=usedImages_)return nullptr;
    const auto& image=images_[index];
    if(image.length==IMAGE_BYTES)return image.data;
    return decompressImage(image.data,image.length,decoded_)?decoded_:nullptr;
}
bool Archive::view(int chain, int stage, View& out) const {
    if (chain < 0 || chain >= players_ || stage < 0 || stage >= rounds_) return false;
    const Entry& e = entries_[chain][stage]; if (e.kind == EntryKind::None) return false;
    out.kind = e.kind; out.author = e.author;
    if (e.kind == EntryKind::Text) std::memcpy(out.text, e.text, sizeof(out.text));
    else {const auto* image=imageData(e.imageIndex);if(!image)return false;std::memcpy(out.image,image,IMAGE_BYTES);}
    return true;
}
} // namespace gp

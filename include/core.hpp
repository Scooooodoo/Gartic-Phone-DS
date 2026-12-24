#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace gp {
constexpr int WIDTH = 256, HEIGHT = 160, PIXELS = WIDTH * HEIGHT;
constexpr int IMAGE_BYTES = PIXELS / 2, MAX_PLAYERS = 8, TEXT_LIMIT = 120;
constexpr int NAME_LIMIT = 10, MAX_ROUNDS=8, MAX_IMAGES=MAX_PLAYERS*MAX_ROUNDS;
constexpr uint32_t LOCAL_GAME_ID = 0x47504441, GUEST_GAME_ID = 0x47504442;
using PackedImage = uint8_t[IMAGE_BYTES];

inline uint16_t read16(const uint8_t* p) { return uint16_t(p[0]) | uint16_t(p[1]) << 8; }
inline uint32_t read32(const uint8_t* p) { return uint32_t(read16(p)) | uint32_t(read16(p + 2)) << 16; }
inline void write16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline void write32(uint8_t* p, uint32_t v) { write16(p, uint16_t(v)); write16(p + 2, uint16_t(v >> 16)); }
uint32_t crc32(const uint8_t* p, size_t n);
void packImage(const uint8_t* pixels, uint8_t* packed);
void unpackImage(const uint8_t* packed, uint8_t* pixels);
// Lossless PackBits-style encoding of packed pixels. Zero means use raw data.
size_t compressImage(const uint8_t* packed, uint8_t* out, size_t capacity);
bool decompressImage(const uint8_t* data, size_t length, uint8_t* packed);

constexpr uint16_t TIMER_PRESETS[] = {0, 15, 30, 60, 90, 120, 180};
constexpr int TIMER_PRESET_COUNT = int(sizeof(TIMER_PRESETS) / sizeof(TIMER_PRESETS[0]));
struct RoundSettings { uint16_t textSeconds = 60, drawingSeconds = 120; };
bool validDuration(uint16_t seconds);

class Canvas {
public:
    uint8_t pixels[PIXELS]{};
    void reset();
    void beginStroke();
    void line(int x0, int y0, int x1, int y1, uint8_t color, int width);
    void clear();
    bool undo();
    int undoCount() const { return count_; }
private:
    uint8_t history_[4][IMAGE_BYTES]{};
    int next_ = 0, count_ = 0;
    void dot(int x, int y, uint8_t color, int width);
};

enum class EntryKind : uint8_t { None, Text, Image };
struct Entry {
    EntryKind kind = EntryKind::None;
    uint8_t author = 0, imageIndex = 0;
    uint16_t length = 0;
    char text[TEXT_LIMIT + 1]{};
};
struct View {
    EntryKind kind = EntryKind::None;
    uint8_t author = 0;
    char text[TEXT_LIMIT + 1]{};
    PackedImage image{};
};
class Archive {
public:
    Archive()=default;
    ~Archive();
    Archive(const Archive&)=delete;
    Archive& operator=(const Archive&)=delete;
    void reset(int players,int rounds=0,const EntryKind* kinds=nullptr);
    bool storeText(int chain, int stage, int author, const char* text, size_t length);
    bool storeImage(int chain, int stage, int author, const uint8_t* pixels, size_t length);
    bool view(int chain, int stage, View& out) const;
    const Entry& entry(int chain, int stage) const { return entries_[chain][stage]; }
    int imageCount() const { return usedImages_; }
    const uint8_t* imageData(int index) const;
    const Archive* retain()const { ++references_;return this; }
    void release()const { if(!--references_)delete this; }
private:
    mutable unsigned references_=1;
    Entry entries_[MAX_PLAYERS][MAX_ROUNDS]{};
    struct StoredImage {uint8_t* data=nullptr;uint16_t length=0;} images_[MAX_IMAGES]{};
    mutable PackedImage decoded_{};
    EntryKind kinds_[MAX_ROUNDS]{};
    int players_=0,rounds_=0,usedImages_=0;
    bool valid(int chain, int stage, int author, EntryKind kind) const;
};
inline int contributor(int chain, int stage, int players) { return (chain + stage) % players; }
inline int chainFor(int player, int stage, int players) { return (player + players - stage%players) % players; }
inline EntryKind outputKind(int stage) { return stage % 2 ? EntryKind::Image : EntryKind::Text; }
} // namespace gp

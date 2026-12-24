#pragma once
#include "core.hpp"

namespace gp {
enum class GameMode : uint8_t { Normal, KnockOff, Animation, Icebreaker, Complement, Masterpiece, Story, Secret, Sandwich };
constexpr unsigned MODE_COUNT=9, MODE_PROGRAM_BYTES=384;
constexpr uint8_t NO_REFERENCE=255;
enum ModeFlag : uint8_t { HiddenWork=1, MemoryReference=2, Underlay=4, LockedUnderlay=8 };
enum class ModeChoice : uint8_t { HostChooses, Vote };
const char* modeName(GameMode mode);
const char* modeDescription(GameMode mode);
bool validMode(unsigned mode);

struct RoundRule {
    EntryKind kind=EntryKind::None;
    uint8_t reference=NO_REFERENCE, flags=0;
    uint16_t seconds=0, previewMs=0;
};

// Bounded data, never native executable code. Only Normal's program is built
// into the limited guest. The shared engine interprets a validated round plan.
class ModeProgram {
public:
    void clear(){valid_=false;}
    bool load(const uint8_t* bytes,size_t length);
    bool valid()const{return valid_;}
    bool matches(GameMode mode,unsigned players,const RoundSettings& settings)const;
    GameMode mode()const{return GameMode(data_[9]);}
    unsigned players()const{return data_[10];}
    unsigned rounds()const{return data_[11];}
    bool animated()const{return valid_ && (data_[16]&1);}
    uint16_t frameMs()const{return read16(data_+18);}
    uint32_t hash()const{return valid_?read32(data_+380):0;}
    const uint8_t* bytes()const{return data_;}
    const char* instruction(unsigned round)const{return reinterpret_cast<const char*>(data_+(round?120:24));}
    RoundRule rule(unsigned round)const;
    uint32_t durationMs(unsigned round)const;
private:
    uint8_t data_[MODE_PROGRAM_BYTES]{};
    bool valid_=false;
};
// Extra program authors are excluded at compile time from GARTIC_GUEST.
bool buildModeProgram(GameMode mode,unsigned players,const RoundSettings& settings,ModeProgram& out);
}

#pragma once
#include <cstdint>
namespace gp {
// Authoring diagnostics; playback itself runs on ARM7, independently of UI work.
struct MiiMusicStats {
    uint32_t state,starts,stops,failures,bankBytes,order,row,loops;
};
extern volatile MiiMusicStats miiMusicStats;
void updateMiiMusic(bool wanted,uint32_t now);
}

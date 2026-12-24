#pragma once
#include "mii_renderer.hpp"
namespace gp {
#if defined(__NDS__) && !defined(GARTIC_GUEST)
// Native hardware capture. Call only from an installed console outside a room.
bool renderNativeMii(const Avatar& avatar,MiiPhoto* photo,MiiHead* head);
bool renderNativeMiiPreview(const Avatar& avatar,bool fullBody);
// Main-loop VBlank service: upload changed resources and submit the new view.
void serviceNativeMiiPreview();
void endNativeMiiPreview();
bool nativeMiiPreviewActive();
struct MiiNativeStats {
    uint32_t builds=0,uploads=0,submits=0,captures=0,failedCaptures=0;
    uint32_t maxBuildTicks=0,maxServiceTicks=0,maxFrameTicks=0;
    uint32_t inputSamples=0,inputDrops=0;
};
extern MiiNativeStats miiNativeStats;
#endif
}

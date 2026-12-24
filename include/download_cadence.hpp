#pragma once
#include <cstdint>

namespace gp {
// These deadlines use the same wrapping millisecond clock as the radio. A UI
// frame also services the sender, so it resets both timestamps.
struct DownloadCadence {
    static constexpr uint32_t UiPeriodMs=16, ServicePeriodMs=2;
    uint32_t uiAt=0,serviceAt=0;
    bool uiDue(uint32_t now)const{return uint32_t(now-uiAt)>=UiPeriodMs;}
    bool serviceDue(uint32_t now)const{return uint32_t(now-serviceAt)>=ServicePeriodMs;}
    void serviced(uint32_t now){serviceAt=now;}
    void frame(uint32_t now){uiAt=serviceAt=now;}
};
}

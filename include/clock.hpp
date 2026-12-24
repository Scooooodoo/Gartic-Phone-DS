#pragma once
#include <cstdint>
#include <limits>

namespace gp {
// All protocol clocks use monotonic milliseconds, modulo 2^32. Durations
// are much shorter than 2^31 ms, so signed differences also handle wrap.
inline int32_t clockDifference(uint32_t a, uint32_t b) { return int32_t(a-b); }
class TickAccumulator {
public:
    uint64_t update(uint32_t tick) { total_+=uint32_t(tick-last_);last_=tick;return total_; }
private:
    uint32_t last_=0;
    uint64_t total_=0;
};
class HostClock {
public:
    void reset() { samples_=0; bestRoundTrip_=std::numeric_limits<uint32_t>::max(); offset_=0; }
    bool observe(uint32_t sent, uint32_t hostReceived, uint32_t hostSent, uint32_t received) {
        int32_t elapsed=clockDifference(received,sent), processing=clockDifference(hostSent,hostReceived);
        if(elapsed<0 || processing<0 || processing>elapsed) return false;
        uint32_t roundTrip=uint32_t(elapsed-processing);
        if(roundTrip>1000) return false; // A queued or retried probe is a poor clock sample.
        int32_t offset=int32_t((int64_t(clockDifference(hostReceived,sent))+clockDifference(hostSent,received))/2);
        if(roundTrip<=bestRoundTrip_) {bestRoundTrip_=roundTrip;offset_=offset;}
        if(samples_<3)++samples_;
        return true;
    }
    bool ready() const { return samples_>=3; }
    uint32_t time(uint32_t local) const { return local+uint32_t(offset_); }
    uint32_t roundTrip() const { return bestRoundTrip_; }
private:
    uint32_t bestRoundTrip_=std::numeric_limits<uint32_t>::max();
    int32_t offset_=0;
    uint8_t samples_=0;
};
}

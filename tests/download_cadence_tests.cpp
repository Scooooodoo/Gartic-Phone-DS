#include "download_cadence.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>

static void run(uint32_t start){
    gp::DownloadCadence cadence;
    cadence.frame(start);
    unsigned frames=0,services=0;
    uint32_t previousService=start,previousFrame=start;
    for(uint32_t elapsed=1;elapsed<=1600;++elapsed){
        const uint32_t now=start+elapsed;
        if(cadence.uiDue(now)){
            assert(uint32_t(now-previousFrame)==16);
            assert(uint32_t(now-previousService)==2);
            cadence.frame(now);previousFrame=previousService=now;++frames;
        }else if(cadence.serviceDue(now)){
            assert(uint32_t(now-previousService)==2);
            cadence.serviced(now);previousService=now;++services;
        }
    }
    assert(frames==100 && services==700);
    // After a slow frame/service, do not issue a burst of stale catch-up work.
    cadence.frame(start+1700);
    assert(!cadence.uiDue(start+1715) && cadence.uiDue(start+1716));
    assert(!cadence.serviceDue(start+1701) && cadence.serviceDue(start+1702));
    cadence.serviced(start+1710);
    assert(!cadence.serviceDue(start+1711) && cadence.serviceDue(start+1712));
    assert(cadence.uiDue(start+1716));
}
int main(){
    run(0);run(0xfffffff0u);run(0xfffffffeu);
    std::puts("PASS Download Play cadence: 2 ms service / 16 ms UI, delayed-work reset and 32-bit clock wrap");
}

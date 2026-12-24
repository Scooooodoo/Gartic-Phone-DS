#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
namespace gp {
// Budget the firmware and station airtime for every receiver. The driver
// separately limits the radio to one unfinished Download Play command.
class DownloadPacing {
public:
    void reset(uint32_t now) {level_=steps_=backoffs_=0;troubled_=healthy_=progress_=now;}
    unsigned interval(bool boot,size_t bytes,uint16_t recipients) const {
        unsigned clients=0;
        for(unsigned bits=recipients&0xfffe;bits;bits>>=1)clients+=bits&1;
        const unsigned air=unsigned(bytes+32)*4+0x60+0xf0+
            ((boot?0x0106:0x016a)+10)*clients+208+300;
        const unsigned base=std::max(boot?4u:2u,(air+999)/1000);
        return std::min(32u,base<<level_);
    }
    void trouble(uint32_t now) {
        if(now-troubled_<250)return;
        if(level_<4){++level_;++backoffs_;}
        troubled_=healthy_=now;steps_=0;
    }
    void progress(uint32_t now) {
        if(now-progress_>500){healthy_=now;steps_=0;}
        progress_=now;if(steps_<32)++steps_;
        if(level_ && steps_>=32 && now-troubled_>=2000 && now-healthy_>=2000){
            --level_;healthy_=now;steps_=0;
        }
    }
    unsigned backoffs()const{return backoffs_;}
    unsigned level()const{return level_;}
private:
    uint32_t troubled_=0,healthy_=0,progress_=0;
    unsigned level_=0,steps_=0,backoffs_=0;
};
}

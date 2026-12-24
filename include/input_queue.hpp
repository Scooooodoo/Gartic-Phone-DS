#pragma once
#include <cstdint>
namespace gp {
struct InputSample {uint32_t down=0,held=0,up=0;uint16_t x=0,y=0;};
// Single ARM9 producer (VBlank IRQ), single consumer (main loop). Keep touch
// down and release as separate events even if rendering spans their interval.
class InputQueue {
    static constexpr unsigned Count=16;
    InputSample samples_[Count]{};
    volatile unsigned read_=0,write_=0;
    static void barrier(){__asm__ volatile("" ::: "memory");}
public:
    bool push(const InputSample& sample){
        const unsigned next=(write_+1)%Count;
        if(next==read_)return false;
        samples_[write_]=sample;barrier();write_=next;return true;
    }
    bool pop(InputSample& sample){
        const unsigned at=read_;if(at==write_)return false;
        barrier();sample=samples_[at];barrier();read_=(at+1)%Count;return true;
    }
    void clear(){read_=write_;}
};
}

#include "input_queue.hpp"
#include <cassert>
#include <cstdio>
int main(){
    gp::InputQueue q;gp::InputSample out;
    assert(!q.pop(out));
    // A tap starts and ends while the main thread is rendering. Both edges
    // and their coordinates must survive until that thread resumes.
    assert(q.push({1,1,0,207,100}));assert(q.push({0,0,1,207,100}));
    assert(q.pop(out) && out.down==1 && out.held==1 && !out.up && out.x==207 && out.y==100);
    assert(q.pop(out) && out.up==1 && !out.held && !out.down && out.x==207 && out.y==100);
    assert(!q.pop(out));
    for(unsigned batch=0;batch<200;++batch){
        for(unsigned i=0;i<15;++i)assert(q.push({batch*15+i,0,0,uint16_t(i),uint16_t(batch)}));
        assert(!q.push({99999,0,0,0,0}));
        for(unsigned i=0;i<15;++i)assert(q.pop(out) && out.down==batch*15+i && out.x==i && out.y==batch);
        assert(!q.pop(out));
    }
    assert(q.push({1,2,3,4,5}));q.clear();assert(!q.pop(out));assert(q.push({6,7,8,9,10}));assert(q.pop(out)&&out.down==6&&out.y==10);
    std::puts("PASS creator input queue: complete taps survive delayed rendering; 3000 FIFO events, wraparound, overflow and exit cleanup");
}

#include "download_pacing.hpp"
#include <cassert>
#include <cstdio>
using gp::DownloadPacing;
int main(){
    DownloadPacing p;p.reset(100);
    assert(p.interval(true,500,2)==4 && p.interval(false,134,2)==2);
    assert(p.interval(true,500,0xfe)>=5 && p.interval(false,134,0xfe)>=4);
    assert(p.interval(false,134,3)==p.interval(false,134,2));
    puts("PASS adaptive pacing preserves 4/2 ms single-guest minima and budgets airtime for every polled receiver");
    p.trouble(349);assert(p.level()==0);p.trouble(350);assert(p.level()==1);
    for(unsigned i=351;i<600;++i)p.trouble(i);
    assert(p.level()==1 && p.backoffs()==1 && p.interval(false,134,2)==4);
    for(unsigned i=600;i<5000;i+=250)p.trouble(i);
    assert(p.level()==4 && p.backoffs()==4 && p.interval(true,500,0xfe)==32);
    puts("PASS adaptive pacing rate-limits slowdown and caps the interval under sustained missing replies");
    p.reset(0);p.trouble(250);
    for(unsigned i=300;i<2200;i+=25)p.progress(i);
    assert(p.level()==1);p.progress(2250);assert(p.level()==0);
    p.trouble(2500);p.progress(3500);p.progress(5500);assert(p.level()==1);
    for(unsigned i=5525;i<=7500;i+=25)p.progress(i);
    assert(p.level()==0);
    puts("PASS adaptive pacing recovers only after sustained protocol progress and ignores isolated late replies");
    p.reset(0xffffff00u);p.trouble(0x00000000u);assert(p.level()==1);
    for(unsigned i=25;i<=2000;i+=25)p.progress(i);
    assert(p.level()==0);
    puts("PASS adaptive pacing remains correct across the 32-bit millisecond timer wrap");
}

// Compile the actual app with GARTIC_GUEST to check its restricted entry path.
#include "fake_radio.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
using namespace gp;
int main(){
    fake::reset();auto app=std::make_unique<App>();app->initialize(false);
    uint32_t now=1;
    auto step=[&](uint32_t keys){now+=17;fake::deliver(now);app->frame(now,keys,0,0,0,0);};
    for(int i=0;i<10;++i)step(KEY_Y|KEY_SELECT); // No practice/host menu even if caller passes false.
    assert(!fake::hasSession(0) && !fake::downloadAttempts());
    step(KEY_START); // Name -> six presets.
    for(int i=0;i<7;++i)step(KEY_RIGHT);
    step(KEY_B); // Presets -> name.
    assert(!fake::hasSession(0) && !fake::downloadAttempts());
    step(KEY_START);step(KEY_A); // Confirm a preset; only a client scan may start.
    for(int i=0;i<20;++i)step(KEY_Y|KEY_SELECT);
    assert(!fake::downloadAttempts() && !fake::hostUsesGuestRoom());
    std::puts("PASS compiled guest enforces name/preset/client flow and has no host or practice entry point");
}

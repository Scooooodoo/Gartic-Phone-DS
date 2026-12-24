// Inspect private queue proof, but reach every state by actual wire traffic.
#include "download_receiver_fixture.hpp"
using S=DownloadSender::State;
template<class F>void until(BroadcastTest& t,F f){for(unsigned i=0;i<100000 && !f();++i)t.step();assert(f());}
int main(){
    BroadcastTest t(1);t.frameStep=2;t.deferStationRsa=true;
    auto& s=const_cast<DownloadSender&>(t.host.peer(0).sender);auto& d=t.devices[0];
    until(t,[&]{return s.stationReceiver() && s.state==S::Signature && s.signatureQueued_;});
    // A harmless idle poll may be queued while the prior control ACK is
    // still arriving. It must not erase proof of the real command sent.
    s.queued(4,uint16_t(1u<<d.aid));assert(!s.replyArmed_);
    t.reply(d,1,8);assert(s.state==S::MenuWait);
    t.deferStationRsa=false;t.deferMenuLength=true;
    until(t,[&]{return s.state==S::MenuLength && s.sizeQueued_;});
    s.queued(4,uint16_t(1u<<d.aid));t.reply(d,14);assert(s.state==S::MenuData);d.stage=2;t.deferMenuLength=false;
    t.deferGuestLength=true;
    until(t,[&]{return s.state==S::GuestLength && s.sizeQueued_;});
    s.queued(4,uint16_t(1u<<d.aid));t.reply(d,15);assert(s.state==S::GuestData);d.stage=4;t.deferGuestLength=false;t.run();
    std::puts("PASS late RSA/menu-size/game-size control ACKs survive idle polls after a real command was queued, with exact reconstructed files");
    BroadcastTest request(1);request.frameStep=2;request.deferStationRsa=true;
    auto& other=const_cast<DownloadSender&>(request.host.peer(0).sender);
    until(request,[&]{return other.stationReceiver() && other.state==S::Signature && other.signatureQueued_;});
    request.request(request.devices[0],"demomenu");assert(other.state==S::MenuLength);
    std::puts("PASS actual manager menu request proves queued RSA acceptance when the separate RSA ACK was lost");
    BroadcastTest early(1);early.frameStep=2;early.deferMenuLength=true;
    auto& first=const_cast<DownloadSender&>(early.host.peer(0).sender);
    until(early,[&]{return first.state==S::MenuLength && !first.sizeQueued_;});
    early.reply(early.devices[0],14);assert(first.state==S::MenuLength);
    std::puts("PASS unsolicited size ACK cannot advance a control state before its size command was queued");
}

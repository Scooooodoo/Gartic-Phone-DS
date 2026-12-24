#include "network_fixture.hpp"
using namespace gp::sessionwire;
namespace {
struct Gate {
    Node* node; bool block=false; std::vector<uint8_t> last;
    static bool send(void* p,int peer,const uint8_t* bytes,size_t size){
        auto& g=*static_cast<Gate*>(p);
        if(size==HEADER_BYTES+10 && bytes[5]==1 && bytes[HEADER_BYTES]==SignalReport){
            g.last.assign(bytes,bytes+size);if(g.block)return true;
        }
        return Network::send(g.node,peer,bytes,size);
    }
};
void joined(Network& n){
    n.until([&]{return n.allState(State::Lobby) && n.nodes[0]->session.count==n.nodes.size();});
    for(size_t i=1;i<n.nodes.size();++i)n.nodes[i]->session.setReady(true);
    n.until([&]{return n.nodes[0]->session.canStart();});
}
int slotFor(const Session& h,int aid){for(int i=1;i<MAX_PLAYERS;++i)if(h.players[i].active && h.players[i].endpoint==aid)return i;assert(false);return -1;}
void levelsAndLoad(){
    Network n(8,12,25,15,{1,2,1,3,1,2,1,3},{0,75000,123456,0xffff0000u,2000,44000,909090,300});
    auto& h=n.nodes[0]->session;
    for(size_t i=1;i<n.nodes.size();++i){n.nodes[i]->session.setLocalSignal(unsigned(i%4));
        if(i%2)n.nodes[i]->session.setDownloadGuest(0x591ac127);}
    for(auto& node:n.nodes)node->session.transport.setPacketBudget(1);
    joined(n);n.until([&]{for(int i=1;i<8;++i)if(h.players[slotFor(h,i)].signal!=i%4)return false;return true;});
    for(int i=1;i<8;++i){int s=slotFor(h,i);assert(h.playerSignalLevel(s)==unsigned(i%4));assert(h.players[s].limited==bool(i%2));}
    assert(!h.playerSignalLevel(-1) && !h.playerSignalLevel(0) && !h.playerSignalLevel(8));
    auto& c=n.nodes[1]->session;
    for(unsigned value:{0u,1u,3u,2u,0u}){
        c.setLocalSignal(value);n.until([&]{return h.playerSignalLevel(slotFor(h,1))==value && h.players[slotFor(h,1)].signal==value;});
    }
    assert(h.canStart());assert(h.start());n.until([&]{return n.allState(State::Playing);});
    c.setLocalSignal(3);n.until([&]{return h.playerSignalLevel(slotFor(h,1))==3;});
    std::puts("PASS signal reports: seven independent guests, all four levels, mixed ROM/DL, different clocks and frame rates, packet budget one, loss/duplicates/corruption, ready/start and gameplay");
}
void staleAndReconnect(){
    Network n(2);auto& h=n.nodes[0]->session;auto& c=n.nodes[1]->session;
    Gate gate{n.nodes[1].get(),false,{}};c.attach(&gate,Gate::send);c.setLocalSignal(3);joined(n);
    n.until([&]{return h.playerSignalLevel(1)==3;});auto firstAt=h.players[1].signalAt;
    gate.block=true;c.setLocalSignal(1);n.until([&]{return !gate.last.empty() && gate.last.back()==1;});
    auto delayed=gate.last;uint32_t start=n.now;
    while(n.now-start<6500)n.tick();
    assert(h.players[1].active && h.state==State::Lobby && !h.playerSignalLevel(1));
    assert(h.transport.lastSeen(1)>firstAt+4000); // Other traffic cannot keep an old reading alive.
    h.input(1,delayed.data(),delayed.size(),n.now);assert(h.players[1].signalAt==firstAt && !h.playerSignalLevel(1));
    gate.block=false;n.until([&]{return h.playerSignalLevel(1)==1;});auto oldPacket=gate.last;
    n.mask&=uint16_t(~2);n.tick();assert(!h.playerSignalLevel(1));
    n.mask|=2;c.beginClient("Rejoined",n.now);c.setLocalSignal(2);uint32_t old=h.peerConnection_[1];
    n.until([&]{return h.peerConnection_[1]!=old;});assert(h.players[1].signal==255 && !h.playerSignalLevel(1));
    h.input(1,oldPacket.data(),oldPacket.size(),n.now);assert(!h.playerSignalLevel(1));
    n.until([&]{return c.state==State::Lobby && h.playerSignalLevel(1)==2;});
    c.abort("Leave");n.until([&]{return !h.players[1].active;});assert(!h.playerSignalLevel(1));
    h.close();assert(!h.playerSignalLevel(1));h.beginHost(22,"Again",n.now);assert(h.players[1].signal==255);
    std::puts("PASS signal freshness: heartbeat replacement, expiry despite live traffic, delayed reliable report rejection/recovery, immediate physical loss, same-AID rejoin, old connection replay, leave and rehost reset");
}
void validationAndRate(){
    Network n(2);auto& h=n.nodes[0]->session;auto& c=n.nodes[1]->session;c.setLocalSignal(2);joined(n);
    n.until([&]{return h.playerSignalLevel(1)==2;});
    uint8_t p[10]={SignalReport};write32(p+1,h.peerConnection_[1]);write32(p+5,n.now);p[9]=1;
    auto at=h.players[1].signalAt;
    for(int invalid=0;invalid<6;++invalid){
        write32(p+1,h.peerConnection_[1]);write32(p+5,n.now);p[9]=1;size_t size=10;
        if(invalid==0)write32(p+1,h.peerConnection_[1]+1);
        if(invalid==1)p[9]=4;
        if(invalid==2)write32(p+5,n.now-SIGNAL_EXPIRY_MS);
        if(invalid==3)write32(p+5,n.now+1001);
        if(invalid==4)size=9;
        h.received(invalid==5?2:1,p,size);assert(h.players[1].signalAt==at && h.playerSignalLevel(1)==2);
    }
    p[9]=0;h.received(1,p,10);assert(h.players[1].signal==0 && !h.playerSignalLevel(1));
    h.now_=0x100;h.players[1].signalAt=0xfffffff0u;h.players[1].signal=2;assert(h.playerSignalLevel(1)==2);
    h.now_=h.players[1].signalAt+SIGNAL_EXPIRY_MS;assert(!h.playerSignalLevel(1));
    h.state=State::Error;assert(!h.playerSignalLevel(1));
    c.transport.cancel(0);c.now_=10000;c.lastSignalReport_=10000;c.lastReportedSignal_=2;c.localSignal_=2;
    c.now_=11999;assert(!c.serviceSignalClient());c.now_=12000;assert(c.serviceSignalClient());assert(c.lastHeartbeat_==12000);
    c.transport.cancel(0);c.setLocalSignal(1);c.now_=12249;assert(!c.serviceSignalClient());c.now_=12250;assert(c.serviceSignalClient());
    c.transport.cancel(0);c.setLocalSignal(5);assert(c.localSignal_==0);c.clock_.reset();assert(!c.serviceSignalClient());
    std::puts("PASS signal validation: connection/level/size/sender/age checks, real zero level, wrapping clock, error state, two-second refresh, 250 ms change limit and synchronized timestamp requirement");
}
}
int main(){levelsAndLoad();staleAndReconnect();validationAndRate();}

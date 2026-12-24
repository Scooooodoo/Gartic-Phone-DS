#include "network_fixture.hpp"

namespace {
void joined(Network& net){net.until([&]{return net.allState(State::Lobby) && net.nodes[0]->session.count==net.nodes.size();});}
void ready(Network& net){for(unsigned i=1;i<net.nodes.size();++i)net.nodes[i]->session.setReady(true);net.until([&]{return net.nodes[0]->session.canStart();});}
void repeatedRejoin(){
    Network net(3,10,15,3);constexpr uint32_t nonce=0x812617;
    auto& host=net.nodes[0]->session;host.requireDownloadGuest(nonce);net.nodes[1]->session.setDownloadGuest(nonce);
    joined(net);ready(net);assert(host.players[net.nodes[1]->session.slot].limited && !host.players[net.nodes[2]->session.slot].limited);
    std::vector<uint8_t> previousHello;
    for(unsigned cycle=0;cycle<12;++cycle){
        auto& guest=net.nodes[1]->session;auto connection=guest.clientConnection_;
        net.until([&]{return !guest.transport.busy(0);});uint8_t pulse=sessionwire::Heartbeat;
        assert(guest.transport.queue(0,&pulse,1,net.now));std::vector<uint8_t> oldPacket;
        net.until([&]{for(auto it=net.packets.begin();it!=net.packets.end();++it)if(it->from==1 && it->bytes.size()==HEADER_BYTES+1 && it->bytes[5]==1 && it->bytes[HEADER_BYTES]==pulse){oldPacket=it->bytes;net.packets.erase(it);return true;}return false;});
        // Restart the client with no Leave or physical-mask change. The host
        // still has its old slot/sequence state, as with a rapid reassociation.
        guest.beginClient("Rejoined",net.now);guest.setDownloadGuest(nonce);
        assert(guest.clientConnection_ && guest.clientConnection_!=connection);
        std::vector<uint8_t> currentHello;
        net.until([&]{for(const auto& p:net.packets)if(p.from==1 && p.bytes.size()>HEADER_BYTES && p.bytes[5]==1 && !read32(p.bytes.data()+8) && p.bytes[HEADER_BYTES]==sessionwire::Hello)currentHello=p.bytes;return !currentHello.empty();});
        net.until([&]{return host.peerConnection_[1]==guest.clientConnection_;});
        host.input(1,oldPacket.data(),oldPacket.size(),net.now);
        joined(net);net.until([&]{return host.playerSynchronized(guest.slot) && host.playerPhotosReady(guest.slot);});
        assert(host.count==3 && !host.players[guest.slot].ready);
        if(!previousHello.empty()){host.input(1,previousHello.data(),previousHello.size(),net.now);assert(host.count==3 && host.peerConnection_[1]==guest.clientConnection_);}
        previousHello=currentHello;ready(net);
    }
    std::puts("PASS twelve fast downloaded-client reconnects on an occupied AID, with loss/duplicates/corruption, retired Hello rejection, fresh clock/photo barriers and a simultaneous ROM guest");
}
void staleLobbyAndInvalidHello(){
    Network net(2);joined(net);ready(net);auto& h=net.nodes[0]->session;auto& c=net.nodes[1]->session;
    h.makeLobby(c.slot);std::vector<uint8_t> oldLobby(h.message_,h.message_+sessionwire::LOBBY_BYTES);
    c.beginClient("Fresh",net.now);auto tag=c.clientConnection_;
    c.received(0,oldLobby.data(),oldLobby.size());assert(c.state==State::Joining);
    joined(net);assert(c.clientConnection_==tag);
    uint8_t invalid[PACKET_BYTES]{};const uint8_t* body=nullptr;size_t size=0;
    for(unsigned n=0;n<PACKET_BYTES;++n)assert(!Transport::initialObject(invalid,n,body,size));
    std::puts("PASS old Lobby cannot assign a fresh connection, and malformed reset candidates cannot reach the rejoin path");
}
void mixedCapacity(){
    Network net(8,7,12,3);constexpr uint32_t nonce=0x381841;
    net.nodes[0]->session.requireDownloadGuest(nonce);
    for(unsigned i=1;i<8;i+=2)net.nodes[i]->session.setDownloadGuest(nonce);
    joined(net);ready(net);auto& h=net.nodes[0]->session;
    for(unsigned i=1;i<8;++i)assert(h.players[net.nodes[i]->session.slot].limited==bool(i%2));
    assert(h.beginModeSelection(ModeChoice::HostChooses));net.until([&]{return net.allState(State::SelectingMode);});
    assert(h.chooseMode(GameMode::Masterpiece));net.until([&]{return net.allState(State::Playing);});
    bool sent[8]{};net.until([&]{bool done=true;for(unsigned i=0;i<8;++i)if(!sent[i]){PackedImage image{};image[0]=uint8_t(i);sent[i]=net.nodes[i]->session.submitImage(image);done&=sent[i];}return done;});
    net.until([&]{return net.allState(State::Reveal) && h.canNavigate();});
    for(auto& node:net.nodes)assert(node->session.resultsReceived()==8);
    std::puts("PASS complete eight-player Download Play room with four limited guests and four ROM players, selective mode delivery and identical result count");
}
}
int main(){repeatedRejoin();staleLobbyAndInvalidHello();mixedCapacity();}

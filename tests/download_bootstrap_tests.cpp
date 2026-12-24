// Independent packet-budget and reordered-completion checks against the real
// sender. This is a protocol model, not stock-firmware or RF emulation.
#include "download_play.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
using namespace gp;
using State=DownloadSender::State;
struct BootstrapPeer {
    std::vector<uint8_t> boot=std::vector<uint8_t>(4096),frame;
    DownloadPackage package;
    DownloadSender sender;
    uint32_t now=120;
    bool queueReady=true;
    static bool send(void* context,const uint8_t* data,size_t size) {
        auto& peer=*static_cast<BootstrapPeer*>(context);
        if(!peer.queueReady)return false;
        peer.frame.assign(data,data+size);return true;
    }
    BootstrapPeer() {
        write32(boot.data()+0x20,512);write32(boot.data()+0x24,0x02000000);
        write32(boot.data()+0x28,0x02000000);write32(boot.data()+0x2c,1234);
        write32(boot.data()+0x30,2048);write32(boot.data()+0x34,0x02380000);
        write32(boot.data()+0x38,0x02380000);write32(boot.data()+0x3c,567);
        write32(boot.data()+0x80,3072);
        for(size_t i=512;i<1746;++i)boot[i]=uint8_t(i*13);
        for(size_t i=2048;i<2615;++i)boot[i]=uint8_t(i*7);
        package.bootstrap=boot.data();package.bootSize=boot.size();
        sender.begin(package,now,this,send);
    }
    explicit BootstrapPeer(const DownloadPackage& supplied) {
        boot.assign(supplied.bootstrap,supplied.bootstrap+supplied.bootSize);
        package=supplied;package.bootstrap=boot.data();
        sender.begin(package,now,this,send);
    }
    void tick() { now+=20;frame.clear();sender.tick(now,2); }
    void nextPacket() {
        for(unsigned tries=0;tries<100;++tries){tick();if(!frame.empty())return;}
        assert(false && "No packet produced");
    }
    void reply(uint8_t opcode,uint16_t wanted=0) {
        uint8_t data[10]={4,1,opcode};
        // FIX94's stock receiver adapter: p+3 is received-count/status,
        // p+5 is the next request. Keep them distinct to catch conflation.
        write16(data+3,0x55);write16(data+5,wanted);
        sender.input(1,data,sizeof(data),now);
    }
    void handshake() {
        nextPacket();assert(sender.state==State::Name);
        for(uint8_t part=0;part<5;++part) {
            uint8_t data[10]={4,1,7,part};
            if(part)for(unsigned at=4;at<10;at+=2)data[at]='A';
            sender.input(1,data,sizeof(data),now);
        }
        nextPacket();assert(sender.state==State::Signature);reply(8);
        assert(sender.state==State::SignatureWait);
        now+=1100;frame.clear();sender.tick(now,2);
        assert(sender.state==State::BootData);
        if(queueReady && frame.empty())nextPacket();
    }
};
void negotiation() {
    BootstrapPeer peer;peer.handshake();
    peer.reply(9,1);peer.nextPacket();
    assert(peer.frame[2]==4 && read16(peer.frame.data()+5)==1);
    uint8_t vendor[136];peer.sender.beacon(vendor,"Test",1,0);
    size_t advertised=read16(vendor+20);
    // A WMB data command has opcode(1), reserved(2), block ID(2) and
    // command sequence(1). Port header and recipient footer are separate.
    size_t receiverBlockBytes=advertised-6;
    size_t actualBlockBytes=peer.frame.size()-10;
    printf("Beacon-derived startup block: %zu bytes; actual command: %zu bytes\n",
        receiverBlockBytes,actualBlockBytes);fflush(stdout);
    assert(receiverBlockBytes==actualBlockBytes);
    // The photo's 97% is consistent with these exact signed CPU lengths.
    constexpr size_t arm9=125788,arm7=163436;
    auto blocks=[](size_t bytes,size_t width){return (bytes+width-1)/width;};
    assert(blocks(arm9,receiverBlockBytes)+blocks(arm7,receiverBlockBytes)==591);
    assert(blocks(arm9,504)+blocks(arm7,504)==575);
    assert(575*100/592==97);
    puts("PASS beacon and packet budgets agree; former budget predicts the observed 97% boundary");
}
void completion() {
    BootstrapPeer peer;peer.handshake();
    const unsigned total=peer.package.codeBlocks();assert(total==5);
    // Deliver every code block, then a delayed old request before GotAll.
    for(unsigned block=1;block<=total;++block) {
        peer.reply(9,uint16_t(block));peer.nextPacket();
        assert(read16(peer.frame.data()+5)==block);
    }
    peer.reply(9,uint16_t(total-1));
    peer.reply(10,0xaaaa); // These bytes are stale/garbage in GotAll.
    printf("Reordered GotAll: state %u, rejected %u\n",unsigned(peer.sender.state),peer.sender.rejected);fflush(stdout);
    assert(peer.sender.state==State::BootFinish);
    assert(peer.sender.progress()==99);
    unsigned rejected=peer.sender.rejected;peer.reply(10,0xbbbb);
    assert(peer.sender.state==State::BootFinish && peer.sender.rejected==rejected);
    peer.nextPacket();assert(peer.frame==std::vector<uint8_t>({1,17,5,0,2,0}));
    peer.reply(11);assert(peer.sender.state==State::Waiting && !peer.sender.endpoint);
    // Completion before any startup packet has entered the queue is invalid.
    BootstrapPeer early;early.nextPacket();
    for(uint8_t part=0;part<5;++part) {
        uint8_t data[10]={4,1,7,part};if(part)data[4]='A';
        early.sender.input(1,data,sizeof(data),early.now);
    }
    early.nextPacket();early.reply(8);early.queueReady=false;
    early.now+=1100;early.sender.tick(early.now,2);
    assert(early.sender.state==State::BootData);early.reply(10);
    assert(early.sender.state==State::BootData && early.sender.rejected==1);
    puts("PASS receiver completion survives old requests/duplicate Done, sends final command, and awaits reassociation");
}
void departedAfterFinal() {
    auto gotAll=[](BootstrapPeer& peer){
        peer.handshake();
        for(unsigned n=1;n<=peer.package.codeBlocks();++n){peer.reply(9,uint16_t(n));peer.nextPacket();}
        peer.reply(10);assert(peer.sender.state==State::BootFinish);
    };
    BootstrapPeer peer;gotAll(peer);peer.nextPacket();
    assert(peer.frame==std::vector<uint8_t>({1,17,5,0,2,0}));
    peer.now+=20;peer.sender.tick(peer.now,0);
    assert(peer.sender.state==State::Waiting && !peer.sender.endpoint && !peer.sender.delivered());
    peer.now+=20;peer.sender.tick(peer.now,2);
    assert(peer.sender.state==State::Waiting); // Preserve the existing reassociation grace period.
    peer.now+=1000;peer.sender.tick(peer.now,2);
    assert(peer.sender.state==State::Waiting && peer.sender.stationReceiver());
    // Give the firmware a full reboot grace period before probing a reused
    // association whose brief disconnect wasn't visible to the main loop.
    peer.now+=2100;peer.sender.tick(peer.now,2);
    assert(peer.sender.state==State::Name && peer.sender.endpoint==1 && peer.sender.nameParts()==0);

    BootstrapPeer early;early.handshake();early.now+=20;early.sender.tick(early.now,0);
    assert(early.sender.state==State::BootData);
    early.now+=15001;early.sender.tick(early.now,0);
    assert(early.sender.state==State::Error);

    BootstrapPeer refused;gotAll(refused);refused.queueReady=false;
    refused.tick();refused.now+=20;refused.sender.tick(refused.now,0);
    assert(refused.sender.state==State::BootFinish);
    refused.now+=15001;refused.sender.tick(refused.now,0);
    assert(refused.sender.state==State::Error);

    BootstrapPeer alreadyGone;gotAll(alreadyGone);
    alreadyGone.now+=20;alreadyGone.sender.tick(alreadyGone.now,0);
    assert(alreadyGone.sender.state==State::BootFinish);
    alreadyGone.now+=15001;alreadyGone.sender.tick(alreadyGone.now,0);
    assert(alreadyGone.sender.state==State::Error);

    BootstrapPeer unrelated;gotAll(unrelated);unrelated.nextPacket();
    unrelated.now+=20;unrelated.sender.tick(unrelated.now,2);
    assert(unrelated.sender.state==State::BootFinish && unrelated.sender.endpoint==1);
    puts("PASS signed-startup departure needs GotAll and a queued Final for the selected peer; early, failed and unrelated departures cannot advance");
}
void reconnectDeadline() {
    for(uint32_t start:{uint32_t(120),uint32_t(0xffffe000)}){
        BootstrapPeer peer;peer.now=start;peer.sender.begin(peer.package,start,&peer,BootstrapPeer::send);peer.handshake();
        for(unsigned block=1;block<=peer.package.codeBlocks();++block){peer.reply(9,uint16_t(block));peer.nextPacket();}
        peer.reply(10);peer.nextPacket();peer.reply(11);
        assert(peer.sender.state==State::Waiting && peer.sender.stationReceiver());
        peer.now+=60001;peer.sender.tick(peer.now,0);
        assert(peer.sender.state==State::Error && !peer.sender.delivered());
    }
    BootstrapPeer first;first.now+=120000;first.sender.tick(first.now,0);assert(first.sender.state==State::Waiting);
    puts("PASS missing signed-station reconnect becomes retryable after 60 seconds, including clock wrap; initial discovery remains open");
}
void reconstruct(const DownloadPackage& supplied) {
    BootstrapPeer peer(supplied);peer.handshake();
    uint8_t vendor[136];peer.sender.beacon(vendor,"Test",1,0);
    const size_t width=read16(vendor+20)-6;
    const size_t len9=read32(supplied.bootstrap+0x2c),len7=read32(supplied.bootstrap+0x3c);
    const size_t blocks9=(len9+width-1)/width,blocks7=(len7+width-1)/width;
    assert(blocks9+blocks7==supplied.codeBlocks());
    assert(peer.frame.size()==362 && std::equal(peer.frame.begin()+7,peer.frame.begin()+359,supplied.bootstrap));
    std::vector<uint8_t> arm9(len9,0xcd),arm7(len7,0xcd);
    for(size_t block=1;block<=blocks9+blocks7;++block) {
        peer.reply(9,uint16_t(block));peer.nextPacket();
        assert(peer.frame[2]==4 && read16(peer.frame.data()+5)==block);
        assert(peer.frame[0]*2==width+6 && peer.frame.size()==width+10);
        auto& cpu=block<=blocks9?arm9:arm7;
        size_t offset=(block<=blocks9?block-1:block-1-blocks9)*width;
        std::copy_n(peer.frame.data()+7,std::min(width,cpu.size()-offset),cpu.data()+offset);
    }
    assert(std::equal(arm9.begin(),arm9.end(),supplied.bootstrap+read32(supplied.bootstrap+0x20)));
    assert(std::equal(arm7.begin(),arm7.end(),supplied.bootstrap+read32(supplied.bootstrap+0x30)));
    peer.reply(10);assert(peer.sender.state==State::BootFinish);
    peer.nextPacket();peer.reply(11);assert(peer.sender.state==State::Waiting);
    printf("PASS independent beacon-sized receiver reconstructs %zu startup blocks and both exact CPU images\n",blocks9+blocks7);
}
int main(int argc,char** argv) {
    if(argc==2 && !std::strcmp(argv[1],"--negotiation"))negotiation();
    else if(argc==2 && !std::strcmp(argv[1],"--completion"))completion();
    else {
        negotiation();completion();departedAfterFinal();reconnectDeadline();
        if(argc==2) {
            std::ifstream input(argv[1],std::ios::binary);assert(input);
            std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)),{});
            DownloadPackage supplied;assert(supplied.parse(bytes.data(),bytes.size()));reconstruct(supplied);
        }
    }
}

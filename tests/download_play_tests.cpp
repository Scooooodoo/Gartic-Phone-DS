// Synthetic protocol fixtures contain no valid Nintendo signature. These tests
// verify bounds and protocol exchanges, not firmware authentication or RF timing.
#include "download_play.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <vector>
using namespace gp;
using S=DownloadSender::State;
uint16_t crc16(const uint8_t* p,size_t n){uint16_t c=0xffff;while(n--){c^=*p++;for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xa001:0);}return c;}
void checksum(std::vector<uint8_t>& data){
    write32(data.data()+32,crc32(data.data()+64,data.size()-64));
    write32(data.data()+40,crc32(data.data(),40));
}
std::vector<uint8_t> fixture(size_t guestSize=2048){
    constexpr size_t bootSize=2440,menuSize=3980;
    std::vector<uint8_t> data(64+bootSize+menuSize+guestSize+544);
    auto* p=data.data();std::memcpy(p,"GPDPB001",8);
    write32(p+8,1);write32(p+12,DOWNLOAD_BUILD);write32(p+16,bootSize);
    write32(p+20,menuSize);write32(p+24,guestSize);write32(p+28,544);write32(p+36,3);
    auto* b=p+64;write32(b+0x20,512);write32(b+0x24,0x02000010);write32(b+0x28,0x02000000);write32(b+0x2c,981);
    write32(b+0x30,1536);write32(b+0x34,0x02380010);write32(b+0x38,0x02380000);write32(b+0x3c,491);
    write32(b+0x80,2304);std::memcpy(b+2304,"ac\1\0",4);write16(b+0x15e,crc16(b,0x15e));
    for(size_t i=512;i<1493;++i)b[i]=uint8_t(i*31);
    for(size_t i=1536;i<2027;++i)b[i]=uint8_t(i*17);
    auto* menu=b+bootSize;for(size_t i=0;i<menuSize;++i)menu[i]=uint8_t(i*13);
    auto* g=menu+menuSize;write32(g+0x20,0x180);write32(g+0x24,0x02000010);write32(g+0x28,0x02332c40);write32(g+0x2c,0x100);
    write32(g+0x30,uint32_t(guestSize-512));write32(g+0x34,0x02380010);write32(g+0x38,0x02380000);write32(g+0x3c,491);
    write32(g+0x1c0,512);write32(g+0x1c4,0x02000000);write32(g+0x1c8,uint32_t(guestSize-1024));
    write16(g+0x15e,crc16(g,0x15e));
    for(size_t i=512;i<guestSize;++i)g[i]=uint8_t(i*23);
    std::memcpy(g+800,"GPDSBT04",8);write32(g+812,DOWNLOAD_BUILD);g[823]=3;
    checksum(data);return data;
}
void packageTests(){
    auto data=fixture();DownloadPackage p;assert(p.parse(data.data(),data.size()) && p.codeBlocks()==5);
    uint8_t out[WMB_BLOCK];for(unsigned i=0;i<5;++i)assert(p.codeBlock(i,out));assert(!p.codeBlock(5,out));
    p.codeBlock(2,out);assert(out[0]==p.bootstrap[1492]);
    assert(std::equal(out+1,out+490,p.bootstrap+1003)); // Reference tail padding.
    p.codeBlock(4,out);assert(out[0]==p.bootstrap[2026]);
    assert(std::equal(out+1,out+490,p.bootstrap+1537));
    for(size_t size:{size_t(0),size_t(63),data.size()-1})assert(!p.parse(data.data(),size));
    for(size_t at:{size_t(0),size_t(12),size_t(40),size_t(200),data.size()-1}){
        auto bad=data;bad[at]^=1;assert(!p.parse(bad.data(),bad.size()));
    }
    for(int field:{16,20,24,28,36}){auto bad=data;write32(bad.data()+field,0xffffffffu);checksum(bad);assert(!p.parse(bad.data(),bad.size()));}
    auto bad=data;bad[64+0x15e]^=1;checksum(bad);assert(!p.parse(bad.data(),bad.size()));
    bad=data;write32(bad.data()+64+2440+3980+0x1c8,0xffffffffu);checksum(bad);assert(!p.parse(bad.data(),bad.size()));
    bad=data;auto* invalidGuest=bad.data()+64+2440+3980;
    write32(invalidGuest+0x24,0x02300000);write16(invalidGuest+0x15e,crc16(invalidGuest,0x15e));
    checksum(bad);assert(!p.parse(bad.data(),bad.size()));
    assert(p.parse(data.data(),data.size()));uint8_t mac[]={2,3,4,5,6,7};
    assert(patchGuestBoot(const_cast<uint8_t*>(p.guest),p.guestSize,mac,0x12345678));
    GuestBoot boot=decodeGuestBoot(p.guest+800);assert(boot.valid && boot.nonce==0x12345678 && boot.channel==1);
    assert(!std::memcmp(boot.mac,mac,6));
    uint8_t record[32];std::memcpy(record,p.guest+800,32);
    for(int at:{0,8,12,16,22,23,24}){auto original=record[at];record[at]^=1;assert(!decodeGuestBoot(record).valid);record[at]=original;}
    std::memcpy(const_cast<uint8_t*>(p.guest)+900,record,32);
    assert(!patchGuestBoot(const_cast<uint8_t*>(p.guest),p.guestSize,mac,1));
    assert(!patchGuestBoot(nullptr,0,mac,1));
    std::puts("PASS Download Play package CRCs/ranges/truncation, 490-byte blocks, guest binding and duplicate-record rejection");
}
void payloadTests(){
    const auto data=fixture();const auto original=data;DownloadPackage canonical;
    assert(canonical.parse(data.data(),data.size()));
    DownloadPayload payload;uint8_t mac[]={2,3,4,5,6,7};
    assert(!payload.bind(mac,1));
    assert(payload.load(nullptr,0)==DownloadPayload::Result::Missing);
    for(uint32_t nonce=1;nonce<=20;++nonce){
        assert(payload.load(data.data(),data.size())==DownloadPayload::Result::Ready);
        const auto& runtime=payload.package();
        assert(runtime.bootstrap==canonical.bootstrap && runtime.menu==canonical.menu && runtime.icon==canonical.icon);
        assert(runtime.guest!=canonical.guest && runtime.guestSize==canonical.guestSize);
        assert(std::equal(runtime.guest,runtime.guest+runtime.guestSize,canonical.guest));
        assert(payload.bind(mac,nonce));
        GuestBoot boot=decodeGuestBoot(runtime.guest+800);
        assert(boot.valid && boot.nonce==nonce && !std::memcmp(boot.mac,mac,6));
        assert(data==original); // Every retry starts from the original unbound bundle.
        DownloadPackage stillValid;assert(stillValid.parse(data.data(),data.size()));
        payload.reset();assert(!payload.package().guest && !payload.package().bootstrap);
        payload.reset();assert(!payload.bind(mac,nonce));
    }
    assert(payload.load(data.data(),data.size())==DownloadPayload::Result::Ready);
    auto corrupt=data;corrupt.back()^=1;
    assert(payload.load(corrupt.data(),corrupt.size())==DownloadPayload::Result::Invalid);
    assert(!payload.package().guest);
    assert(payload.load(nullptr,data.size())==DownloadPayload::Result::Invalid);
    std::puts("PASS embedded payload stays immutable, copies only guest, binds fresh nonces and releases memory on reset/error");
}
struct Receiver {
    DownloadSender sender;DownloadPackage package;
    std::vector<uint8_t> blob,last,menu,guest;
    uint32_t now;unsigned attempts=0,packets=0;int fragment=0;
    bool station=false,loss=false;
    bool requireFullName=false;
    uint8_t bootstrapReplyFlags=1;
    bool bootOnGuestTerminator=false,refuseGuestTerminator=false,bootOnBootstrapFinal=false;
    unsigned guestTerminators=0;
    uint8_t stationReplyCode=0;
    unsigned idlePackets=0;
    uint16_t clients=2;
    static bool send(void* context,const uint8_t* p,size_t n){
        auto& r=*static_cast<Receiver*>(context);assert(n<=500 && !(n&1));++r.attempts;
        if(n==8 && p[1]==31 && read16(p+2)==0xffff){
            ++r.guestTerminators;
            if(r.refuseGuestTerminator)return false;
        }
        if(r.loss && r.attempts%13==0)return false;
        r.last.assign(p,p+n);return true;
    }
    Receiver(size_t size,uint32_t start,bool drop):blob(fixture(size)),now(start),loss(drop){
        assert(package.parse(blob.data(),blob.size()));sender.begin(package,now,this,send);
    }
    void reply(unsigned port,unsigned op=0){
        uint8_t p[10]{};p[0]=4;p[1]=uint8_t(port);p[2]=uint8_t(op);
        if(port==1 && sender.state<=S::BootFinish)p[1]=bootstrapReplyFlags;
        sender.input(1,p,10,now);
    }
    void request(const char* name){uint8_t p[10]={4,13};std::memcpy(p+2,name,8);sender.input(1,p,10,now);}
    void chunk(std::vector<uint8_t>& out,unsigned width){
        uint16_t sequence=read16(last.data()+2);size_t count=last.size()-8;
        assert(last[0]==count/2+1);
        assert(last[4+count]==uint8_t(sequence>>8) && last[5+count]==uint8_t(sequence));
        assert(last[6+count]==2 && last[7+count]==0);
        if(sequence==0xfffe){assert(count==30);for(size_t i=4;i<34;++i)assert(!last[i]);}
        else if(sequence==0xffff){assert(!count && out.size()==(width==30?package.menuSize:package.guestSize));}
        else{
            size_t offset=size_t(sequence)*width;
            const auto* source=width==30?package.menu:package.guest;
            assert(offset+count<=(width==30?package.menuSize:package.guestSize));
            assert(std::equal(last.begin()+4,last.begin()+4+count,source+offset));
            if(offset==out.size())out.insert(out.end(),last.begin()+4,last.begin()+4+count);
            else assert(offset+count<=out.size()); // Retried chunk, never skipped.
        }
        reply(1,stationReplyCode);reply(1,stationReplyCode); // Duplicate ACK cannot advance without another send.
    }
    void step(){
        now+=20;last.clear();sender.tick(now,clients);assert(sender.state!=S::Error);
        assert(sender.progress()>=0 && sender.progress()<=100);
        if(last.empty())return;
        ++packets;if(loss && packets%7==0)return; // Missing receiver response.
        switch(sender.state){
        case S::Name:{
            bool full=last==std::vector<uint8_t>({3,17,1,0,0,0,0,0,2,0});
            assert(full || last==std::vector<uint8_t>({1,17,1,0,2,0}));
            // Only original firmware has the extended-request fallback. The
            // signed station expects the reference short command instead.
            if(station)assert(!full);
            if(requireFullName && !station && !full){uint8_t dummy[]={0,1};sender.input(1,dummy,2,now);break;}
            uint8_t p[10]={4,bootstrapReplyFlags,7,uint8_t(fragment)};
            if(fragment)for(int i=4;i<10;i+=2)p[i]=station?' ':uint8_t('A'+fragment);
            sender.input(1,p,10,now);fragment=(fragment+1)%5;break;
        }
        case S::Signature:
            assert(last.size()==234 && last[0]==0x73 && last[1]==17 && last[2]==3);
            assert(read32(last.data()+3)==read32(package.bootstrap+0x24));
            assert(read32(last.data()+7)==read32(package.bootstrap+0x34));
            assert(read32(last.data()+15)==0x027ffe00 && read32(last.data()+23)==0x160);
            assert(read32(last.data()+31)==read32(package.bootstrap+0x28));
            assert(read32(last.data()+35)==read32(package.bootstrap+0x28));
            assert(read32(last.data()+39)==read32(package.bootstrap+0x2c));
            assert(read32(last.data()+47)==0x022c0000);
            assert(std::equal(last.begin()+63,last.begin()+199,package.bootstrap+2304));
            assert(last[232]==2 && last[233]==0);reply(1,8);break;
        case S::BootData:{
            unsigned block=read16(last.data()+5);assert(last[1]==17 && last[2]==4);
            if(!block){assert(last.size()==362 && last[0]==0xb3);assert(std::equal(last.begin()+7,last.begin()+359,package.bootstrap));}
            else{assert(last.size()==500 && last[0]==0xf8);uint8_t expected[490];assert(package.codeBlock(block-1,expected));assert(std::equal(last.begin()+7,last.begin()+497,expected));}
            uint8_t p[10]={4,bootstrapReplyFlags,9};write16(p+5,uint16_t(block+1));
            if(block==package.codeBlocks())p[2]=10;
            sender.input(1,p,10,now);break;
        }
        case S::BootFinish:
            assert(last==std::vector<uint8_t>({1,17,5,0,2,0}));
            if(!bootOnBootstrapFinal)reply(1,11);
            station=true;fragment=0;clients=0;sender.tick(now,0);clients=2;break;
        case S::MenuWait:request("demomenu");break;
        case S::MenuLength:
            if(last.size()==4){++idlePackets;reply(1,stationReplyCode);break;}
            assert(last.size()==10 && last[0]==2 && last[1]==13);
            // The Wii reference swaps its native big-endian integer before
            // copying it, which sends little-endian bytes to the DS. Decode as
            // the DS does, independently of the sender's packet writer.
            if(read32(last.data()+2)!=package.menuSize){
                std::fprintf(stderr,"Station menu announced %u bytes; DS expected %u\n",read32(last.data()+2),package.menuSize);
                std::abort();
            }
            assert(std::equal(last.begin()+2,last.begin()+6,std::array<uint8_t,4>{0x8c,0x0f,0,0}.begin()));
            assert(last[6]==0 && last[7]==0 && last[8]==2);reply(14);break;
        case S::MenuData:if(last.size()>4)chunk(menu,30);else {++idlePackets;reply(1,stationReplyCode);}break;
        case S::Selection:request("file.nds");break;
        case S::GuestLength:
            if(last.size()==4){++idlePackets;reply(1,stationReplyCode);break;}
            assert(last.size()==10 && last[0]==2 && last[1]==13 && last[6]==1 && last[7]==1);
            assert(read32(last.data()+2)==package.guestSize);reply(15);break;
        case S::GuestData:
            if(last.size()==8 && read16(last.data()+2)==0xffff && bootOnGuestTerminator){
                assert(guest.size()==package.guestSize && std::equal(guest.begin(),guest.end(),package.guest));
                clients=0; // The station closes its old radio and boots the game.
                // It cannot keep acknowledging 32 terminator sends after boot.
            }else if(last.size()>4)chunk(guest,126);
            else {++idlePackets;reply(1,stationReplyCode);}
            break;
        default:assert(last.size()==4);break;
        }
    }
    void run(){
        unsigned limit=80000;while(!sender.delivered() && limit--)step();
        assert(sender.delivered() && menu.size()==package.menuSize && guest.size()==package.guestSize);
        assert(std::equal(menu.begin(),menu.end(),package.menu));
        assert(std::equal(guest.begin(),guest.end(),package.guest));
        assert(sender.progress()==100);
    }
};
void guestHandoffTests(){
    Receiver modern(4096,0xfffff000u,true);
    modern.bootOnBootstrapFinal=true;modern.bootOnGuestTerminator=true;modern.run();
    assert(modern.guestTerminators==1);
    std::puts("PASS full bootstrap/menu/game transfer without either final reply, with loss and timer wrap");
    Receiver booted(2048,1,false);booted.bootOnGuestTerminator=true;booted.run();
    assert(booted.guestTerminators==1 && booted.sender.progress()==100);
    std::puts("PASS guest boots after one terminator and no final ACK; host completes after selected receiver leaves");
    Receiver wrapped(4096,0xfffff000u,true);wrapped.bootOnGuestTerminator=true;wrapped.run();
    std::puts("PASS guest boot disconnect with send backpressure, lost replies and timer wrap");

    auto reachEnd=[](Receiver& r){
        while(r.sender.state!=S::GuestData || r.sender.stationBytes()!=r.package.guestSize || r.sender.idleRepliesRemaining())r.step();
        assert(r.guestTerminators==0);
    };
    Receiver early(2048,1,false);
    while(early.sender.state!=S::GuestData || early.guest.empty())early.step();
    assert(early.sender.stationBytes()<early.package.guestSize);
    early.sender.tick(early.now+15001,0);assert(early.sender.state==S::Error && !early.sender.delivered());
    Receiver unsent(2048,1,false);reachEnd(unsent);
    unsent.sender.tick(unsent.now+20,0);assert(unsent.sender.state==S::GuestData);
    unsent.sender.tick(unsent.now+15001,0);assert(unsent.sender.state==S::Error);
    Receiver blocked(2048,1,false);reachEnd(blocked);blocked.refuseGuestTerminator=true;
    for(unsigned i=0;i<10;++i){blocked.now+=20;blocked.sender.tick(blocked.now,2);}
    assert(blocked.guestTerminators>0 && blocked.sender.state==S::GuestData);
    blocked.sender.tick(blocked.now+15001,0);assert(blocked.sender.state==S::Error);
    std::puts("PASS disconnect cannot complete incomplete data, an unassociated terminator queue or a failed terminator send");

    Receiver delayed(2048,1,false);reachEnd(delayed);
    while(!delayed.guestTerminators){delayed.now+=20;delayed.sender.tick(delayed.now,6);}
    delayed.sender.tick(delayed.now+20,2);assert(delayed.sender.state==S::GuestData); // A different guest left.
    delayed.now+=15001;delayed.sender.tick(delayed.now,0);
    assert(delayed.sender.state==S::GuestFinish); // Expected leave wins over the reply timeout.
    delayed.sender.tick(delayed.now+3000,0);assert(delayed.sender.delivered());
    std::puts("PASS only selected receiver departure completes handoff, including the silence-deadline frame");
}
void batchReceiverTests(){
    DownloadBatch batch;assert(!batch.complete());
    assert(!batch.begin(0) && !batch.begin(8) && !batch.full());assert(batch.begin(7));
    const uint8_t zero[6]{},multicast[6]={1,2,3,4,5,6};
    assert(!batch.observe(nullptr) && !batch.observe(zero) && !batch.observe(multicast));
    auto canonical=fixture(2048);auto before=canonical;
    DownloadPayload payload;assert(payload.load(canonical.data(),canonical.size())==DownloadPayload::Result::Ready);
    const uint8_t host[6]={2,3,4,5,6,7};constexpr uint32_t nonce=0x712b6ca1;
    assert(payload.bind(host,nonce));
    const uint8_t* guest=payload.package().guest;
    std::vector<uint8_t> bound(guest,guest+payload.package().guestSize);
    for(unsigned n=1;n<=7;++n){
        uint8_t receiver[6]={2,0,0,0,0,uint8_t(n)},other[6]={2,0,0,0,1,uint8_t(n)};
        assert(batch.observe(receiver));assert(!batch.observe(other));
        if(n==3){batch.retry();assert(batch.completed()==2);assert(batch.observe(receiver));}
        assert(batch.observe(receiver)); // Same physical DS after station reconnect.
        Receiver r(2048,n%2?0xfffff000u:1u,true);
        r.package=payload.package();r.sender.begin(r.package,r.now,&r,Receiver::send);
        r.bootOnBootstrapFinal=r.bootOnGuestTerminator=true;r.bootstrapReplyFlags=0x80;
        r.run();assert(batch.complete());assert(batch.completed()==n && !batch.active());
        assert(!batch.observe(receiver) && !batch.complete());
        assert(r.guest==bound && payload.package().guest==guest && canonical==before);
    }
    const uint8_t eighth[6]={2,0,0,0,0,8};assert(batch.full() && !batch.observe(eighth));
    batch.reset();assert(!batch.target() && !batch.completed() && !batch.active());
    std::puts("PASS seven distinct scripted receivers reuse one bound payload, survive both boot disconnects/loss/wrap, reject duplicates and preserve the completed count on retry");
}
void stationReplyTests(){
    // Download Station acknowledgements use port 1. The Wii sender treats the
    // remaining eight bytes as opaque in this phase, rather than requiring the
    // bootstrap's Dummy opcode. A leftover RSA value must still acknowledge.
    Receiver receiver(2048,1,false);receiver.stationReplyCode=8;receiver.run();
    // Each end-of-data pause also sees the deliberately duplicated final data
    // reply. The remaining idle packets plus those two replies total 95.
    assert(receiver.idlePackets==93); // 10 + 60 + 5 + 10 + 5 + 5, minus two late replies.
    std::puts("PASS station port-1 acknowledgements with nonzero leftover data and response-counted idle handoffs");

    Receiver idle(2048,1,false);
    while(idle.sender.state!=S::MenuData)idle.step();
    assert(idle.sender.idleRepliesRemaining()==60);
    // No wall-clock delay can replace the 60 replies required after length ACK.
    // Short hardware dummies keep the receiver alive but do not count as normal
    // Download Station replies and do not acknowledge any payload chunk.
    for(unsigned i=0;i<24;++i){
        idle.now+=1000;idle.last.clear();idle.sender.tick(idle.now,2);
        if(!idle.last.empty())assert(idle.last.size()==4);
        uint8_t dummy[2]={0,1};idle.sender.input(1,dummy,2,idle.now);
        assert(idle.sender.state==S::MenuData && idle.sender.idleRepliesRemaining()==60 && idle.sender.stationBytes()==0);
    }
    for(unsigned i=0;i<60;++i){
        idle.now+=20;idle.reply(1,8);
        assert(idle.sender.idleRepliesRemaining()==59-i && idle.sender.stationBytes()==0);
    }
    idle.run();
    std::puts("PASS delayed receiver readiness, short dummy liveness and complete resumed station/game transfer");

    Receiver timeout(2048,1,false);
    while(timeout.sender.state!=S::MenuData)timeout.step();
    while(timeout.sender.stationBytes()<60)timeout.step();
    unsigned bytes=timeout.sender.stationBytes();int percent=timeout.sender.progress();
    assert(bytes>=30 && percent>0 && percent<99);
    timeout.sender.tick(timeout.now+15001,2);assert(timeout.sender.state==S::Error);
    assert(timeout.sender.transferState()==S::MenuData && timeout.sender.stationBytes()==bytes && timeout.sender.progress()==percent);
    assert(!std::strcmp(timeout.sender.stageLabel(),"Station menu data"));
    std::puts("PASS station failure preserves menu progress and exact failed phase instead of showing bootstrap 99 percent");

    for(uint32_t start:{1u,0xfffff000u}){
        Receiver choosing(2048,start,false);
        while(choosing.sender.state!=S::Selection)choosing.step();
        for(unsigned second=0;second<90;++second){
            choosing.now+=1000;choosing.sender.tick(choosing.now,2);choosing.reply(1);
            assert(choosing.sender.state==S::Selection && !choosing.sender.delivered());
        }
        choosing.request("file.nds");assert(choosing.sender.state==S::GuestLength);
        choosing.run();
    }
    Receiver silentSelection(2048,1,false);
    while(silentSelection.sender.state!=S::Selection)silentSelection.step();
    silentSelection.sender.tick(silentSelection.now+15001,2);
    assert(silentSelection.sender.state==S::Error && silentSelection.sender.transferState()==S::Selection);
    std::puts("PASS menu choice may wait over a minute with valid replies, then download; silence still times out, including clock wrap");
}
void senderTests(){
    Receiver clean(2048,1,false);clean.run();
    Receiver wrapped(2048,0xfffff000u,true);wrapped.run();
    Receiver large(700000,1,true);large.run();assert(large.now>60000); // Progress avoids false 60-second stall.
    Receiver stalled(2048,1,false);stalled.step();assert(stalled.sender.state==S::Name);
    auto state=stalled.sender.state;std::mt19937 random(341);
    uint8_t malformedName[10]={1,1,7};stalled.sender.input(1,malformedName,10,stalled.now);
    assert(stalled.sender.state==state && stalled.sender.rejected==1);
    uint8_t junk[64];for(int i=0;i<10000;++i){for(auto& byte:junk)byte=uint8_t(random());stalled.sender.input(2,junk,random()%65,stalled.now);}
    assert(stalled.sender.state==state && stalled.sender.rejected>=10000);
    stalled.sender.tick(stalled.now+15001,2);assert(stalled.sender.state==S::Error);
    stalled.sender.cancel();assert(stalled.sender.state==S::Off && !stalled.sender.delivered());
    stalled.sender.begin(stalled.package,500,nullptr,Receiver::send);stalled.sender.cancel();stalled.sender.tick(100000,2);assert(stalled.sender.state==S::Off);
    Receiver beacon(2048,1,false);std::array<uint8_t,136> ad{};
    for(int i=0;i<10;++i){beacon.sender.beacon(ad.data(),"Host",123,uint8_t(i));assert(ad[18]==112 && ad[19]==11 && read16(ad.data()+20)==496);
        assert(read32(ad.data()+8)==0x08000001); // Working Download Station descriptor.
        uint32_t sum=read16(ad.data()+32);for(int j=34;j<136;j+=2)sum+=read16(ad.data()+j);
        while(sum>>16)sum=(sum&65535)+(sum>>16);
        assert(sum==65535);}
    std::puts("PASS scripted Download Play receiver: bootstrap/menu/game, retries, duplicate ACKs, large transfers, wrap, cancel, timeout and beacon checksums");
}
void receiverCompatibilityTests(){
    // A strict receiver ignores the short command, then supplies all five
    // snippets only when every request has the complete reserved-byte body.
    // Run through bootstrap, reassociation, menu and actual guest byte equality.
    for(uint8_t flags:{uint8_t(0),uint8_t(1),uint8_t(0x80),uint8_t(0x81)}){
        Receiver r(128000,0xfffff000u,true);r.requireFullName=true;r.bootstrapReplyFlags=flags;
        r.bootOnGuestTerminator=true;r.run();
        assert(r.sender.delivered() && !r.sender.rejected);
        assert(r.menu.size()==r.package.menuSize && r.guest.size()==r.package.guestSize);
    }
    // Port zero is only a bootstrap flag. It cannot acknowledge a menu chunk.
    Receiver station(2048,1,false);
    while(station.sender.state!=S::MenuData)station.step();
    auto idle=station.sender.idleRepliesRemaining(),rejected=station.sender.rejected;
    uint8_t zeroPort[10]={4,0,8};station.sender.input(1,zeroPort,sizeof(zeroPort),station.now);
    assert(station.sender.idleRepliesRemaining()==idle && station.sender.stationBytes()==0);
    assert(station.sender.rejected==rejected+1);
    std::puts("PASS full name-request fallback, bootstrap flags 00/01/80/81, loss/wrap, reassociation and exact guest bytes; port-zero cannot ACK station data");
}
int main(int argc,char** argv){
    if(argc==2 && !std::strcmp(argv[1],"--receiver-compat")){receiverCompatibilityTests();return 0;}
    if(argc==2 && !std::strcmp(argv[1],"--station-replies")){stationReplyTests();return 0;}
    if(argc==2 && !std::strcmp(argv[1],"--guest-handoff")){guestHandoffTests();return 0;}
    if(argc==2 && !std::strcmp(argv[1],"--batch")){batchReceiverTests();return 0;}
    packageTests();payloadTests();senderTests();
    batchReceiverTests();
    stationReplyTests();
    guestHandoffTests();
    receiverCompatibilityTests();
    Receiver alive(2048,1,false);alive.step();assert(alive.sender.state==S::Name);
    uint8_t dummy[2]={0,1};
    for(uint32_t t:{14000u,28000u,42000u,56000u,60000u}){
        alive.sender.input(1,dummy,2,t);alive.sender.tick(t,2);
        assert(alive.sender.state==S::Name && alive.sender.nameParts()==0);
    }
    alive.sender.tick(60022,2);assert(alive.sender.state==S::Error);
    std::puts("PASS short dummy replies preserve liveness without advancing transfer or defeating the progress timeout");
    if(argc==2){std::ifstream f(argv[1],std::ios::binary);assert(f);std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)),{});
        DownloadPackage p;assert(p.parse(bytes.data(),bytes.size()));std::puts("PASS Python-built bundle with the compiled native guest parses in C++");}
    std::puts("Download Play portable tests passed. No stock-firmware boot claim.");
}

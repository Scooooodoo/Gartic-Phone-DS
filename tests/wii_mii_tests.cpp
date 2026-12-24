#include "wii_mii.hpp"
#include "wii_fixture.hpp"
#include <cassert>
#include <cstdio>
using namespace gp;
static void input(WiiMiiReceiver& r,unsigned seq,unsigned cmd,uint32_t time=100){auto p=testWiiPacket(uint8_t(seq),uint8_t(cmd));assert(r.input(p.data(),p.size(),1,time));}
static void begin(WiiMiiReceiver& r){const uint16_t name[]={'D','S',0x2603};r.begin(name,3,0);}
static void checkReply(const WiiMiiReceiver& r,unsigned seq,unsigned cmd,unsigned status=0){
    uint8_t p[26]{};size_t n=r.reply(p,sizeof(p));assert(n==(cmd==0xf0?26:6));assert(p[0]==(n-2)/2 && p[1]==4 && p[2]==seq && !p[3] && p[4]==cmd && p[5]==status);
}
int main(){
    WiiMiiReceiver r;begin(r);checkReply(r,1,0xf0);uint8_t nickname[26];r.reply(nickname,26);assert(nickname[10]==3 && nickname[11]==0x26);
    auto raw=testWirelessMii();Avatar expected;assert(importWiiMiiWireless(raw.data(),74,expected));assert(expected.hair==71 && expected.body==1 && expected.birthMonth==12 && expected.eyeY==18 && expected.moleX==16 && expected.build==127);
    input(r,2,0xd0);checkReply(r,3,0xd0);input(r,4,0x10);checkReply(r,5,0x20);assert(!std::memcmp(&expected,&r.avatar,sizeof(expected)));
    input(r,4,0x10);assert(r.duplicates==1 && r.stage==WiiMiiReceiver::Stage::Receipt);checkReply(r,5,0x20);
    input(r,8,0x50);assert(r.unexpected==1 && r.stage==WiiMiiReceiver::Stage::Receipt);
    input(r,6,0x30);checkReply(r,7,0x40);input(r,6,0x30);assert(r.duplicates==2);
    input(r,8,0x50);checkReply(r,9,0xd0);r.tick(600);assert(r.stage==WiiMiiReceiver::Stage::Finishing);
    r.queued(600);input(r,8,0x50,700);r.tick(2000);assert(r.stage==WiiMiiReceiver::Stage::Finishing && !r.disconnected());
    input(r,10,0xd0,2001);checkReply(r,11,0xe0);assert(r.stage==WiiMiiReceiver::Stage::Closing);
    input(r,10,0xd0,2002);checkReply(r,11,0xe0);r.queued(2003);
    assert(r.stage==WiiMiiReceiver::Stage::Complete);r.tick(60000);assert(r.stage==WiiMiiReceiver::Stage::Complete);
    std::puts("PASS Wii native port 4: validated receipt and final D0 acknowledgment, best-effort E0, preview without a Wii close and no later close timeout");
    begin(r);input(r,2,0xd0);input(r,4,0x10);input(r,6,0x30);input(r,8,0x50);input(r,10,0xe0);
    assert(r.stage==WiiMiiReceiver::Stage::Complete); // Parent may choose Quit itself.
    begin(r);input(r,2,0xd0);input(r,4,0x10);input(r,6,0x30);input(r,8,0xe0);assert(r.stage==WiiMiiReceiver::Stage::Error);
    begin(r);input(r,2,0xd0);input(r,4,0x10);input(r,6,0x30);input(r,8,0x50);input(r,10,0xd0);r.queued(100);r.tick(15101);
    assert(r.stage==WiiMiiReceiver::Stage::Complete);
    begin(r);input(r,2,0xd0);input(r,4,0x10);input(r,6,0x30);input(r,8,0x50);input(r,10,0xd0);
    assert(r.disconnected() && r.stage==WiiMiiReceiver::Stage::Complete);
    std::puts("PASS Wii ending: parent-initiated end after confirmation, cancellation before confirmation, no Wii-close gate and completed receipt surviving immediate peer disconnection");
    begin(r);uint32_t now=0;
    for(unsigned i=0;i<1000;++i){now+=1000;input(r,uint8_t(2+i*2),0xd0,now);r.tick(now);assert(r.stage==WiiMiiReceiver::Stage::Waiting);}
    assert(!r.unexpected && r.accepted==1000);r.tick(now+15001);assert(r.stage==WiiMiiReceiver::Stage::Error);
    begin(r);r.tick(15001);assert(r.stage==WiiMiiReceiver::Stage::Error);
    begin(r);input(r,2,0xe0);assert(r.stage==WiiMiiReceiver::Stage::Error);
    begin(r);input(r,2,0xd0);auto bad=testWiiPacket(4,0x10,2,true);assert(r.input(bad.data(),bad.size(),1,100));checkReply(r,5,0x20,4);
    input(r,6,0x30);input(r,8,0x50);input(r,10,0xd0);r.queued(100);assert(r.stage==WiiMiiReceiver::Stage::Error);
    std::puts("PASS Wii lifecycle: counter wrap, prolonged user selection with live keepalives, inactivity timeout, Wii cancellation and invalid-Mii rejection without completion");
    auto good=testWiiPacket(2,0xd0);
    for(size_t n=1;n<good.size();++n){begin(r);assert(!r.input(good.data(),n,1,100));assert(r.stage==WiiMiiReceiver::Stage::Nickname);}
    begin(r);auto p=testWiiPacket(2,0xd0,128);r.input(p.data(),p.size(),1,100);assert(!r.accepted);r.input(p.data(),p.size(),7,100);assert(r.accepted==1);
    begin(r);p=good;p.push_back(0xff);assert(!r.input(p.data(),p.size(),1,100));assert(!r.accepted); // Whole aggregate validated first.
    begin(r);p={1,8,0,0,0xff,0xff};p.insert(p.end(),good.begin(),good.end());assert(r.input(p.data(),p.size(),1,100));assert(r.accepted==1); // Sequence footer on port 8.
    begin(r);p.assign(514,0);p[1]=3;p.insert(p.end(),good.begin(),good.end());assert(r.input(p.data(),p.size(),1,100));assert(r.accepted==1); // Zero count means 512.
    begin(r);p=good;p[3]=1;assert(r.input(p.data(),p.size(),1,100));assert(!r.accepted && r.rejected==1);
    begin(r);p=good;p[4]=0x99;assert(!r.input(p.data(),p.size(),1,100));assert(!r.accepted);
    uint32_t rng=912121;for(unsigned i=0;i<12000;++i){begin(r);p.resize(i%1025);for(auto& c:p){rng=rng*1664525u+1013904223u;c=uint8_t(rng>>24);}r.input(p.data(),p.size(),1,100);}
    assert(!importWiiMiiWireless(nullptr,74,expected));for(size_t n=0;n<74;++n)assert(!importWiiMiiWireless(raw.data(),n,expected));
    // Header bit 15 is padding in both the raw RFL structure and the
    // original DS receiver. It must not reject an otherwise valid Mii.
    raw=testWirelessMii();raw[1]|=0x80;MiiImportReport report;
    assert(importWiiMiiWireless(raw.data(),raw.size(),expected,&report));assert(report.code==MiiImportReport::Code::Ok);
    begin(r);input(r,2,0xd0);p=testWiiPacket(4,0x10);p[7]|=0x80;assert(r.input(p.data(),p.size(),1,100));
    assert(r.haveReceivedData && !std::memcmp(r.receivedData,raw.data(),74));checkReply(r,5,0x20);
    begin(r);input(r,2,0xd0);p=testWiiPacket(4,0x10,2,true);r.input(p.data(),p.size(),1,100);
    assert(r.haveReceivedData && r.importReport.code==MiiImportReport::Code::Range);
    assert(!std::strcmp(r.importReport.field,"Hair") && r.importReport.value==127);
    Avatar unchanged=expected;assert(!importWiiMiiWireless(r.receivedData,74,expected,&report));assert(!std::memcmp(&expected,&unchanged,sizeof(expected)));
    char detail[96];miiImportMessage(report,detail,sizeof(detail));assert(std::strstr(detail,"Hair: 127") && std::strstr(detail,"0-71"));
    // Match diagnostic validation against the shared appearance validator,
    // including every actual field at and outside its exact permitted range.
    size_t fieldsCount;auto* fields=miiFields(fieldsCount);assert(fieldsCount==sizeof(Avatar));
    for(size_t i=0;i<fieldsCount;++i){auto f=fields[i];Avatar a=presetAvatar(0);a.*(f.member)=uint8_t(f.maximum+1);assert(!validAvatar(a));}
    std::puts("PASS Wii import diagnostics: unused header flag accepted, exact range/value report, atomic failure and intact raw record retained");
    std::puts("PASS Wii parser: recipient masks, foreign ports, reliable-port footers, 512-byte chunks, aggregate atomicity, short/unknown/reserved frames and 12,000 bounded fuzz inputs");
}

#pragma once
// Independent wire receivers: every file byte is reconstructed from the one
// broadcast callback. No sender state is injected to complete a download.
#include "download_broadcast.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>
using namespace gp;
struct BroadcastTest {
    struct Device {
        unsigned aid=0,fragment=0,stage=0;
        uint8_t bootFlags=1;
        bool countAt5=false,rsaAccepted=false,requireShortName=false,requireFullName=false;
        unsigned bootEvery=1;
        uint32_t bootDelay=0,holdFinalUntil=0;
        uint32_t reconnect=0,selectAt=0,lastPoll=0,lengthSeen=0,lastRequest=0;
        uint8_t mac[6]{};
        std::vector<bool> blocks;
        std::vector<uint8_t> menu,guest;
    };
    DownloadBroadcast host;
    DownloadPackage package;
    std::vector<uint8_t> boot,menu,guest;
    std::array<Device,7> devices;
    std::vector<uint8_t> frame;
    std::vector<uint8_t> pending;
    uint32_t pendingAt=0;
    uint16_t pendingMask=0;
    bool pendingBoot=false,hardwareCredit=false,strictStages=false,delayLastLength=true;
    unsigned lossMask=127,launchSpread=100,selectionSpread=250;
    uint16_t mask=0;
    bool bootTiming=false,loss=false,queueLoss=false;
    bool mixedCohorts=false,deferStationRsa=false,deferMenuLength=false,deferGuestLength=false;
    uint32_t now=0,frameStep=20;
    unsigned count=0,attempts=0,sharedBoot=0,sharedGame=0;
    int silent=-1;
    static bool send(void* ptr,const uint8_t* p,size_t n,uint16_t mask,bool boot){
        auto& t=*static_cast<BroadcastTest*>(ptr);++t.attempts;
        assert(mask && !(mask&1) && n<=500 && !(n&1));
        if(n>4)assert(read16(p+n-2)==mask);
        if(!t.pending.empty())return false;
        if(t.queueLoss && t.attempts%19==0)return false;
        if(t.hardwareCredit){
            unsigned clients=0;for(unsigned b=mask;b;b>>=1)clients+=b&1;
            unsigned us=unsigned(n+32)*4+0x60+0xf0+((boot?0x0106:0x016a)+10)*clients+208+300;
            t.pending.assign(p,p+n);t.pendingAt=t.now+(us+999)/1000;t.pendingMask=mask;t.pendingBoot=boot;
        }else{t.frame.assign(p,p+n);t.mask=mask;t.bootTiming=boot;}
        if((mask&(mask-1)) && n>4){
            if(p[1]==17 && p[2]==4)++t.sharedBoot;
            if(p[1]==31 && n>8)++t.sharedGame;
        }
        return true;
    }
    BroadcastTest(unsigned n,bool drop=false):boot(4096),menu(400),guest(32768),loss(drop),queueLoss(drop),count(n){
        for(unsigned i=0;i<boot.size();++i)boot[i]=uint8_t(i*7);
        write32(boot.data()+0x20,512);write32(boot.data()+0x24,0x02000000);write32(boot.data()+0x28,0x02000000);write32(boot.data()+0x2c,1800);
        write32(boot.data()+0x30,2400);write32(boot.data()+0x34,0x02380000);write32(boot.data()+0x38,0x02380000);write32(boot.data()+0x3c,700);write32(boot.data()+0x80,3300);
        for(unsigned i=0;i<menu.size();++i)menu[i]=uint8_t(i*13);
        for(unsigned i=0;i<guest.size();++i)guest[i]=uint8_t(i*23);
        package.bootstrap=boot.data();package.bootSize=boot.size();package.menu=menu.data();package.menuSize=menu.size();package.guest=guest.data();package.guestSize=guest.size();
        assert(host.begin(package,now,n,this,send));
        for(unsigned i=0;i<n;++i){auto& d=devices[i];d.aid=i+1;d.mac[0]=2;d.mac[5]=uint8_t(i+1);d.blocks.resize(package.codeBlocks()+1);assert(host.observe(d.aid,d.mac));}
    }
    void reply(Device& d,unsigned port,unsigned op=0,unsigned value=0){
        uint8_t p[10]={4,uint8_t(d.stage?port:(port==1?d.bootFlags:port)),uint8_t(op)};
        write16(p+5,uint16_t(value));
        if(!d.stage && op==9){
            unsigned received=unsigned(std::count(d.blocks.begin(),d.blocks.end(),true));
            write16(p+3,uint16_t(d.countAt5?value:received));
            write16(p+5,uint16_t(d.countAt5?received:value));
        }
        host.input(int(d.aid),p,sizeof(p),now);
    }
    void request(Device& d,const char* file){uint8_t p[10]={4,13};std::memcpy(p+2,file,8);host.input(int(d.aid),p,sizeof(p),now);}
    void data(Device& d,std::vector<uint8_t>& received,unsigned width,const std::vector<uint8_t>& expected){
        unsigned seq=read16(frame.data()+2),bytes=unsigned(frame.size()-8);
        assert(frame[0]==bytes/2+1 && read16(frame.data()+4+bytes)==uint16_t((seq>>8)|(seq<<8)));
        if(seq==0xfffe){assert(bytes==30);reply(d,1,8);return;}
        if(seq==0xffff){
            assert(received==expected);
            if(width==30){d.stage=3;d.selectAt=now+selectionSpread*d.mac[5];reply(d,1,8);}
            else {d.stage=5;d.aid=0;}
            return;
        }
        size_t at=size_t(seq)*width;assert(at+bytes<=expected.size() && at<=received.size());
        assert(std::equal(frame.begin()+4,frame.begin()+4+bytes,expected.begin()+at));
        if(at==received.size())received.insert(received.end(),frame.begin()+4,frame.begin()+4+bytes);
        reply(d,1,8);reply(d,1,8); // Duplicates cannot ACK an untransmitted chunk.
    }
    void receive(unsigned index){
        auto& d=devices[index];if(!d.aid || !(mask&(1u<<d.aid)) || silent==int(index))return;
        d.lastPoll=now;
        if(!d.stage && (now<d.bootDelay || (now/20)%d.bootEvery)){const uint8_t dummy[2]={0,d.bootFlags};host.input(d.aid,dummy,2,now);return;}
        if(d.stage==8){reply(d,1,11);return;}
        if(loss && (lossMask&(1u<<index)) && (now/20+index*3)%17==0)return;
        if(frame.size()==4){
            if((d.stage==1 && d.rsaAccepted) || (d.stage==6 && now-d.lastRequest>=500)){request(d,"demomenu");d.stage=6;d.lastRequest=now;}
            else if((d.stage==3 && now>=d.selectAt) || (d.stage==7 && now-d.lastRequest>=500)){request(d,"file.nds");d.stage=7;d.lastRequest=now;}
            else reply(d,1,0);
            return;
        }
        if(frame[1]==17){
            if(frame[2]==1){
                assert(frame.size()==6 || frame.size()==10);
                if(d.stage)assert(frame.size()==6);
                if(!d.stage && ((d.requireShortName && frame.size()!=6) || (d.requireFullName && frame.size()!=10))){reply(d,1);return;}
                for(unsigned j=3;j+2<frame.size();++j)assert(frame[j]==0);
                uint8_t p[10]={4,uint8_t(d.stage?1:d.bootFlags),7,uint8_t(d.fragment)};
                if(d.fragment)for(unsigned j=4;j<10;j+=2)p[j]=d.stage?' ':'A';
                host.input(int(d.aid),p,10,now);d.fragment=(d.fragment+1)%5;
            }else if(frame[2]==3){d.rsaAccepted=true;if(!d.stage || !deferStationRsa)reply(d,1,8);}
            else if(frame[2]==4){
                assert(bootTiming && !d.stage);
                unsigned block=read16(frame.data()+5);assert(block<d.blocks.size());
                uint8_t expected[490];if(block){assert(package.codeBlock(block-1,expected));assert(std::equal(frame.begin()+7,frame.begin()+497,expected));}
                else assert(std::equal(frame.begin()+7,frame.begin()+359,boot.begin()));
                d.blocks[block]=true;unsigned wanted=0;while(wanted<d.blocks.size()&&d.blocks[wanted])++wanted;
                reply(d,1,wanted==d.blocks.size()?10:9,wanted);
            }else if(frame[2]==5){
                assert(std::all_of(d.blocks.begin(),d.blocks.end(),[](bool b){return b;}));
                if(now<d.holdFinalUntil){reply(d,1,10);return;}
                reply(d,1,11);d.stage=8;d.reconnect=now+500+unsigned(index)*launchSpread+d.bootDelay/2;d.fragment=0;d.rsaAccepted=false;
                // Firmware leaves only after the final exchange is allowed
                // to settle; polling it again keeps an old FinalReply alive.
            }else assert(false);
        }else{
            assert(!bootTiming && d.stage);
            if(frame[1]==13){
                if(frame[6]){
                    if(strictStages)assert(d.stage==7 || d.stage==4);
                    assert(read32(frame.data()+2)==guest.size());
                    // Delay the final guest long enough that the other six
                    // get ahead, reproducing the native catch-up transition.
                    if(delayLastLength && count==7 && index==6){
                        if(!d.lengthSeen)d.lengthSeen=now;
                        if(now-d.lengthSeen<2000){const uint8_t dummy[2]={0,1};host.input(d.aid,dummy,2,now);return;}
                    }
                    if(deferGuestLength){reply(d,1);return;}
                    d.stage=4;reply(d,15);
                }
                else{if(strictStages)assert(d.stage==6 || d.stage==2);assert(read32(frame.data()+2)==menu.size());if(deferMenuLength){reply(d,1);return;}d.stage=2;reply(d,14);}
            }else if(frame[1]==30)data(d,d.menu,30,menu);
            else if(frame[1]==31)data(d,d.guest,126,guest);
            else assert(false);
        }
    }
    void step(){
        now+=frameStep;uint16_t associated=1,occupied=1;
        for(const auto& d:devices)if(d.aid)occupied|=uint16_t(1u<<d.aid);
        // Deliberately rotate physical devices onto different AIDs after the
        // signed program boots; a numeric AID is not a receiver identity.
        for(unsigned i=0;i<count;++i){auto& d=devices[i];
            if(d.stage==8 && now>=d.reconnect && now-d.lastPoll>=100){d.aid=0;d.stage=1;d.reconnect=now+500;}
            else if(d.stage!=8 && d.reconnect && now>=d.reconnect){
                d.reconnect=0;
                for(unsigned j=0;j<7;++j){unsigned aid=(i+1+j)%7+1;if(!(occupied&(1u<<aid))){d.aid=aid;occupied|=uint16_t(1u<<aid);break;}}
                assert(d.aid);d.lastPoll=now;
            }
            if(d.aid){
                // Station peers have a much tighter keepalive requirement
                // than the application's 15-second reply timeout.
                if(d.stage && d.stage!=8 && int(i)!=silent && host.peer(i).sender.state!=DownloadSender::State::Error)assert(now-d.lastPoll<1000);
                associated|=uint16_t(1u<<d.aid);
            }}
        host.associations(associated);
        for(auto& d:devices)if(d.aid)assert(host.observe(d.aid,d.mac));
        frame.clear();
        if(!pending.empty() && now>=pendingAt){frame.swap(pending);mask=pendingMask;bootTiming=pendingBoot;for(unsigned i=0;i<count;++i)receive(i);frame.clear();}
        host.tick(now);
        if(host.pollMask(true) && host.pollMask(false))mixedCohorts=true;
        if(!frame.empty())for(unsigned i=0;i<count;++i)receive(i);
    }
    void run(){for(unsigned i=0;i<120000 && !host.delivered();++i)step();
        if(!host.delivered()){for(unsigned i=0;i<count;++i){const auto& s=host.peer(i).sender;std::fprintf(stderr,"peer%u stage%d state%d bytes%u replies%u error%s\n",i,devices[i].stage,int(s.state),s.stationBytes(),s.replies,s.error);}assert(false);}
        for(unsigned i=0;i<count;++i)assert(devices[i].menu==menu && devices[i].guest==guest);
    }
};

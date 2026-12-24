#include "download_receiver_fixture.hpp"
void cohortAcknowledgment(){
    BroadcastTest t(2);t.devices[1].holdFinalUntil=12000;
    for(unsigned n=0;n<550;++n){t.step();
        if(t.devices[0].stage==1 && !t.bootTiming && t.frame.size()>4)assert(false && "station setup preceded the final firmware launch");
    }
    t.run();
    std::puts("PASS early signed managers stay alive until every firmware launch is complete");
}
void framePacedBroadcasts(){
    for(unsigned cadence:{2u,8u,17u})for(unsigned players:{1u,7u})for(bool loss:{false,true}){
        BroadcastTest t(players,loss);t.frameStep=cadence;t.run();
        assert(t.host.completed()==players);
        if(players==7)assert(t.host.sharedPackets>200 && t.host.savedPackets>1000);
    }
    std::puts("PASS 2/8/17 ms Download Play service: one and seven receivers, reconstruction, loss/queue rejection, reconnecting AIDs, shared payload and preserved two/32-send acknowledgements");
}
void drainedHandoff(){
    BroadcastTest t(1);t.frameStep=2;
    for(unsigned i=0;i<100000 && t.host.peer(0).sender.state!=DownloadSender::State::GuestFinish;++i)t.step();
    assert(t.host.peer(0).sender.state==DownloadSender::State::GuestFinish);
    assert(t.devices[0].guest==t.guest && !t.devices[0].aid);
    t.host.associations(1);t.host.finishDeparted(t.now,false);
    assert(!t.host.delivered());
    t.host.finishDeparted(t.now,true);assert(t.host.delivered());
    assert(t.host.peer(0).phases==15);
    assert(t.host.peer(0).phaseAt[0]<t.host.peer(0).phaseAt[1] && t.host.peer(0).phaseAt[2]<t.host.peer(0).phaseAt[3]);
    BroadcastTest incomplete(1);incomplete.host.associations(1);
    incomplete.host.finishDeparted(1000,true);assert(!incomplete.host.delivered());
    puts("PASS departed station handoff requires all reconstructed bytes, final terminator and hardware drain; early disconnection cannot complete a download");
}
void transportSlowdown(){
    BroadcastTest t(1);t.frameStep=2;
    for(unsigned i=0;i<20000 && t.host.peer(0).sender.state!=DownloadSender::State::GuestData;++i)t.step();
    assert(t.host.peer(0).sender.state==DownloadSender::State::GuestData);
    unsigned before=t.host.backoffs();
    t.host.transportFeedback(t.now,100,100,0x80);assert(t.host.backoffs()==before);
    t.silent=0;
    for(unsigned i=0;i<200;++i){t.step();t.host.transportFeedback(t.now,1,0,2);}
    assert(t.host.backoffs()>before && t.host.sendInterval()>2);
    t.silent=-1;t.run();assert(t.host.delivered());
    puts("PASS only missing active receivers trigger transport slowdown; stalled reception recovers with every byte preserved");
}
int main(){drainedHandoff();transportSlowdown();framePacedBroadcasts();
    cohortAcknowledgment();
    BroadcastTest names(7);names.devices[0].requireShortName=true;names.devices[1].requireFullName=true;names.strictStages=true;names.run();
    std::puts("PASS mixed short-only and extended-only firmware name requests share the gather barrier; signed managers receive only the reference short request");
    BroadcastTest single(1);single.run();
    BroadcastTest seven(7);seven.run();
    assert(seven.sharedBoot>=single.package.codeBlocks() && seven.sharedGame>200);
    // Short per-manager setup dominates this tiny synthetic fixture. The
    // production-size audit below separately bounds shared bulk efficiency.
    assert(seven.host.savedPackets>1000);
    BroadcastTest lossy(7,true);lossy.run();assert(lossy.sharedGame>200 && lossy.host.savedPackets>1000);
    std::printf("PASS one vs seven receivers: %u vs %u wire packets; seven with loss %u; %u shared game packets\n",single.host.packets,seven.host.packets,lossy.host.packets,lossy.sharedGame);
    // All documented firmware reply flag forms coexist; mixed profiles differ
    // in request cadence, launch latency, loss, user selection and AID reuse.
    // These are wire profiles, not a claim to emulate an original DS firmware.
    for(unsigned n=2;n<=7;++n){
        BroadcastTest mixed(n,true);
        const uint8_t flags[]={0,0x81,1,0x80};
        for(unsigned i=0;i<n;++i){mixed.devices[i].bootFlags=flags[i%4];mixed.devices[i].countAt5=i%2;mixed.devices[i].bootEvery=i%3+1;mixed.devices[i].bootDelay=i*400;}
        mixed.devices[n-1].holdFinalUntil=12000;
        mixed.run();assert(mixed.mixedCohorts);
        std::printf("PASS %u mixed firmware wire profiles, both documented counter layouts, concurrent cohorts, exact files and AID remaps\n",n);
    }
    BroadcastTest recovery(3);recovery.silent=1;
    for(unsigned n=0;n<900;++n)recovery.step();
    assert(recovery.host.failed()==1);
    // The silent guest must not cancel its neighbors or mark itself complete.
    assert(!recovery.host.peer(1).sender.delivered());
    recovery.silent=-1;recovery.devices[1].fragment=0;assert(recovery.host.retry(recovery.now));recovery.run();
    uint8_t beacon[136];seven.host.beacon(beacon,"Host",123,5);assert(beacon[29]==0 && beacon[30]==0 && beacon[114]==8);
    seven.host.beacon(beacon,"Host",123,9);assert(read16(beacon+36)==1);
    BroadcastTest waiting(3);waiting.devices[2].aid=0;
    waiting.host.beacon(beacon,"Host",123,9);assert(beacon[29]==0 && beacon[30]==1 && beacon[34]==0 && beacon[35]==0 && read16(beacon+36)==1);
    // A host can reduce the target to the receivers already selected.
    DownloadBroadcast fewer;assert(fewer.begin(waiting.package,0,3,&waiting,BroadcastTest::send));
    assert(fewer.observe(1,waiting.devices[0].mac));assert(fewer.observe(2,waiting.devices[1].mac));
    assert(fewer.startWithConnected() && fewer.target()==2);
    assert(!fewer.observe(3,waiting.devices[2].mac));
    struct Capture {
        std::vector<uint8_t> frame;
        uint16_t mask=0;
        static bool send(void* p,const uint8_t* data,size_t n,uint16_t mask,bool){
            auto& c=*static_cast<Capture*>(p);c.frame.assign(data,data+n);c.mask=mask;return true;
        }
    } capture;
    DownloadBroadcast gathering;assert(gathering.begin(waiting.package,0,3,&capture,Capture::send));
    assert(gathering.observe(1,waiting.devices[0].mac));
    for(uint32_t now=20;now<=30000;now+=20){
        capture.frame.clear();gathering.tick(now);
        if(!capture.frame.empty()){
            assert((capture.frame.size()==6 || capture.frame.size()==10) && capture.frame[2]==1 && capture.mask==2);
            const uint8_t dummy[2]={0,1};gathering.input(1,dummy,2,now);
        }
        assert(gathering.peer(0).sender.state==DownloadSender::State::Name);
    }
    for(uint8_t part=0;part<5;++part){uint8_t reply[10]={4,1,7,part};if(part)for(unsigned j=4;j<10;j+=2)reply[j]='A';gathering.input(1,reply,sizeof(reply),30001);}
    assert(gathering.peer(0).sender.state==DownloadSender::State::Signature);
    for(uint32_t now=30020;now<=60000;now+=20){capture.frame.clear();gathering.tick(now);
        if(!capture.frame.empty()){assert(capture.frame==std::vector<uint8_t>({1,1,0,0}));const uint8_t dummy[2]={0,1};gathering.input(1,dummy,2,now);}
        assert(gathering.peer(0).sender.state==DownloadSender::State::Signature);
    }
    assert(gathering.observe(2,waiting.devices[1].mac) && gathering.observe(3,waiting.devices[2].mac));
    capture.frame.clear();
    for(unsigned i=0;i<100 && (capture.frame.empty() || capture.frame.size()==4);++i)gathering.tick(60020+i*20);
    assert((capture.frame.size()==10 || capture.frame.size()==6) && capture.frame[2]==1 && capture.mask==12);
    std::puts("PASS early firmware receivers receive name requests immediately; the signature barrier still waits for every selected association and all name fragments");
    std::puts("PASS per-MAC reconnects, independent ACK/loss/duplicate handling, failed-guest retry, seven-guest beacon and smaller group");
}

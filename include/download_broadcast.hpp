#pragma once
#include "download_play.hpp"
#include "download_pacing.hpp"
namespace gp {
// One shared packet on the air, with independent handshakes and ACKs for
// each physical receiver. A station reconnect may have a different AID.
class DownloadBroadcast {
public:
    using State=DownloadSender::State;
    using Send=bool(*)(void*,const uint8_t*,size_t,uint16_t,bool);
    struct Peer {
        DownloadSender sender;
        uint8_t mac[6]{};
        uint8_t aid=0;
        bool known=false;
        // Persist phase timestamps for RF timing without sampling delays.
        uint32_t phaseAt[4]{};
        uint8_t phases=0;
    };
    State state=State::Off;
    char error[81]{};
    uint32_t packets=0,sharedPackets=0,savedPackets=0;
    uint16_t lastRecipients=0;
    bool begin(const DownloadPackage&,uint32_t now,unsigned guests,void*,Send);
    void cancel();
    bool observe(unsigned aid,const uint8_t mac[6]);
    void associations(uint16_t mask);
    void input(int aid,const uint8_t*,size_t,uint32_t now);
    void tick(uint32_t now);
    void transportFeedback(uint32_t now,unsigned retries,unsigned failures,uint16_t missing);
    void finishDeparted(uint32_t now,bool drained);
    unsigned sendInterval()const{return interval_;}
    unsigned backoffs()const{return pacing_.backoffs();}
    bool retry(uint32_t now);
    bool startWithConnected();
    unsigned target()const{return target_;}
    unsigned connected()const;
    unsigned known()const;
    unsigned completed()const;
    unsigned failed()const;
    uint16_t pollMask(bool boot)const;
    bool full()const{return target_ && completed()==target_;}
    bool delivered()const{return full();}
    bool collecting()const{return !startupReleased_;}
    int progress()const;
    const char* label()const;
    const Peer& peer(unsigned i)const{return peers_[i];}
    void beacon(uint8_t vendor[136],const char*,uint16_t stream,uint8_t snippet)const;
private:
    DownloadPackage package_{};
    Peer peers_[MAX_PLAYERS-1]{};
    unsigned target_=0,next_=0;
    uint32_t now_=0,lastSend_=0;
    uint32_t lastKeepalive_[2]{};
    int handoff_=-1;
    DownloadPacing pacing_{};
    unsigned interval_=4;
    bool startupReleased_=false,gameReleased_=false;
    void* context_=nullptr;
    Send send_=nullptr;
    void refresh();
    bool held(const Peer&)const;
    static bool unusedSend(void*,const uint8_t*,size_t){return false;}
};
}

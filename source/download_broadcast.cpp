#include "download_broadcast.hpp"
#include <algorithm>
#include <cstring>
namespace gp {
namespace {
using S=DownloadSender::State;
unsigned bits(uint16_t mask){unsigned n=0;for(;mask;mask>>=1)n+=mask&1;return n;}
// The bootstrap's transport counter changes on every transmission. It is
// shared across the radio, rather than used to split otherwise equal data.
void normalize(uint8_t* data,size_t n){
    if(n>4 && data[1]==17 && (data[2]==3 || data[2]==4))data[n-3]=0;
}

}
bool DownloadBroadcast::begin(const DownloadPackage& p,uint32_t now,unsigned guests,void* context,Send send){
    cancel();
    if(!guests || guests>=MAX_PLAYERS || !p.bootstrap || !send)return false;
    pacing_.reset(now);interval_=4;package_=p;target_=guests;now_=now;lastSend_=now-DOWNLOAD_SEND_INTERVAL_MS;context_=context;send_=send;state=S::Waiting;return true;
}
void DownloadBroadcast::cancel(){
    for(auto& p:peers_)p=Peer{};
    target_=next_=0;package_=DownloadPackage{};send_=nullptr;context_=nullptr;
    startupReleased_=gameReleased_=false;state=S::Off;error[0]=0;
    handoff_=-1;lastKeepalive_[0]=lastKeepalive_[1]=0;
    packets=sharedPackets=savedPackets=0;lastRecipients=0;pacing_.reset(0);interval_=4;
}
unsigned DownloadBroadcast::known()const{unsigned n=0;for(const auto& p:peers_)n+=p.known;return n;}
unsigned DownloadBroadcast::connected()const{unsigned n=0;for(const auto& p:peers_)n+=p.known && p.aid;return n;}
unsigned DownloadBroadcast::completed()const{unsigned n=0;for(const auto& p:peers_)n+=p.known && p.sender.delivered();return n;}
unsigned DownloadBroadcast::failed()const{unsigned n=0;for(const auto& p:peers_)n+=p.known && p.sender.state==S::Error;return n;}
uint16_t DownloadBroadcast::pollMask(bool boot)const{
    uint16_t mask=0;
    for(const auto& p:peers_)if(p.known && p.aid && p.sender.state!=S::Error &&
       p.sender.state!=S::Off && p.sender.state!=S::Waiting && p.sender.state!=S::GuestFinish &&
       p.sender.state!=S::Delivered && (!p.sender.stationReceiver())==boot)mask|=uint16_t(1u<<p.aid);
    return mask;
}
bool DownloadBroadcast::observe(unsigned aid,const uint8_t mac[6]){
    if(!target_ || aid<1 || aid>7 || !mac || (mac[0]&1))return false;
    uint8_t any=0;for(unsigned i=0;i<6;++i)any|=mac[i];if(!any)return false;
    Peer* found=nullptr;
    for(auto& p:peers_)if(p.known && !std::memcmp(p.mac,mac,6)){found=&p;break;}
    if(!found){
        if(known()>=target_)return false;
        for(auto& p:peers_)if(!p.known){found=&p;break;}
        if(!found)return false;
        found->known=true;std::memcpy(found->mac,mac,6);
        found->sender.begin(package_,now_,nullptr,unusedSend);
    }
    // Completed software scans for a different game ID. Never let an old
    // receiver association acknowledge another guest's transfer.
    if(found->sender.delivered())return false;
    for(auto& p:peers_)if(&p!=found && p.aid==aid)p.aid=0;
    found->aid=uint8_t(aid);return true;
}
void DownloadBroadcast::associations(uint16_t mask){
    for(auto& p:peers_)if(p.aid && !(mask&(1u<<p.aid)))p.aid=0;
}
void DownloadBroadcast::input(int aid,const uint8_t* data,size_t size,uint32_t now){
    for(auto& p:peers_)if(p.known && p.aid==aid){
        // A source-MAC-verified, well-formed port reply is liveness even when
        // its phase is ahead of the common wire stage. It cannot advance an
        // unarmed state machine or restart its independent progress deadline.
        if(data && size>=2 && size<=32 && size_t(data[0])*2+2==size)p.sender.received_=now;
        if(p.sender.state==S::Signature && data && size>=3 && data[2]==8 && !p.sender.signatureQueued_){
            ++p.sender.rejected;return; // No RSA ACK before an actual RSA send.
        }
        // Hold the RSA phase until the complete group has supplied its names.
        // Delayed name fragments prove liveness, never an unsent RSA ACK.
        if(!startupReleased_ && p.sender.state==S::Signature && data && size==10 &&
           data[0]==4 && (data[1]==0 || data[1]==1 || data[1]==0x80 || data[1]==0x81) && data[2]==7){
            p.sender.received_=now;return;
        }
        uint32_t progress=p.sender.progressAt_;
        p.sender.input(aid,data,size,now);
        if(p.sender.progressAt_!=progress)pacing_.progress(now);
        refresh();return;
    }
}
void DownloadBroadcast::transportFeedback(uint32_t now,unsigned retries,unsigned failures,uint16_t missing){
    if(!retries && !failures)return;
    for(const auto& p:peers_)if(p.known && p.aid && (missing&(1u<<p.aid)) &&
        (p.sender.state==S::BootData || p.sender.state==S::MenuData || p.sender.state==S::GuestData) &&
        now-p.sender.progressAt_>=120){pacing_.trouble(now);return;}
}
void DownloadBroadcast::finishDeparted(uint32_t now,bool drained){
    if(!drained)return;
    for(auto& p:peers_)if(p.known && !p.aid && p.sender.state==S::GuestFinish){
        p.sender.now_=now;p.sender.enter(S::Delivered);
    }
    refresh();
}
bool DownloadBroadcast::held(const Peer& p)const{
    // The signed manager's brief name/RSA/menu setup is handed off one
    // receiver at a time. Park other managers with idle polls; bulk startup
    // and game bytes still use a shared multicast packet.
    if(p.sender.stationReceiver() && p.sender.state>=S::Name && p.sender.state<=S::MenuData &&
       int(&p-peers_)!=handoff_)return true;
    return (!startupReleased_ && p.sender.state==S::Signature) ||
           (!gameReleased_ && p.sender.state==S::GuestLength);
}
bool DownloadBroadcast::startWithConnected(){
    if(startupReleased_ || !connected())return false;
    unsigned count=0;
    for(unsigned i=0;i<MAX_PLAYERS-1;++i)if(peers_[i].known && peers_[i].aid)peers_[count++]=peers_[i];
    for(unsigned i=count;i<MAX_PLAYERS-1;++i)peers_[i]=Peer{};
    target_=count;refresh();return true;
}
bool DownloadBroadcast::retry(uint32_t now){
    bool retried=false;
    for(auto& p:peers_)if(p.known && p.sender.state==S::Error){
        p.sender.begin(package_,now,nullptr,unusedSend);p.phases=0;retried=true;
    }
    if(retried){gameReleased_=false;refresh();}return retried;
}
void DownloadBroadcast::refresh(){
    const S phases[]={S::BootData,S::MenuData,S::GuestData,S::GuestFinish};
    for(auto& p:peers_)if(p.known)for(unsigned i=0;i<4;++i)
        if(p.sender.state==phases[i] && !(p.phases&(1u<<i))){
            p.phaseAt[i]=p.sender.readyAt_;p.phases|=uint8_t(1u<<i);
        }
    error[0]=0;
    if(!target_){state=S::Off;return;}
    state=full()?S::Delivered:S::Waiting;
    for(const auto& p:peers_)if(p.known){
        if(p.sender.state==S::Error){state=S::Error;std::memcpy(error,p.sender.error,sizeof(error));error[sizeof(error)-1]=0;return;}
        if(!p.sender.delivered() && p.sender.state!=S::Waiting)state=p.sender.state;
    }
}
void DownloadBroadcast::tick(uint32_t now){
    if(!target_ || !send_)return;
    now_=now;
    bool startupReady=known()==target_,gameReady=known()==target_;
    for(auto& p:peers_)if(p.known){
        if(held(p))p.sender.changed_=now; // Intentional group/user wait, with liveness checks intact.
        p.sender.advance(now,p.aid?uint16_t(1u<<p.aid):0);
        startupReady &= p.sender.state>=S::Signature;
        gameReady &= p.sender.state>=S::GuestLength;
    }
    if(startupReady)startupReleased_=true;
    if(gameReady)gameReleased_=true;
    bool launched=known()==target_;
    for(const auto& p:peers_)if(p.known)launched &= p.sender.stationReceiver();
    if(handoff_>=0){const auto& p=peers_[handoff_];
        if(!p.aid || p.sender.state<S::Name || p.sender.state>=S::Selection)handoff_=-1;
    }
    if(launched && handoff_<0)for(unsigned i=0;i<MAX_PLAYERS-1;++i){const auto& p=peers_[i];
        if(p.known && p.aid && p.sender.stationReceiver() && p.sender.state>=S::Name && p.sender.state<=S::MenuData){handoff_=int(i);break;}
    }
    refresh();
    if(now%1600<100 || now-lastSend_<DOWNLOAD_SEND_INTERVAL_MS)return;
    // Keep one wire stage/chunk for each firmware/station cohort. The stock
    // station may retain a size/sequence reply until the next stage starts;
    // letting a fast peer receive later data before every peer has accepted
    // the size can reset its port receiver or starve a lagging peer.
    auto eligible=[&](const Peer& p){return p.aid && p.sender.canSend() && p.sender.state!=S::GuestFinish &&
        (!held(p) || now-lastKeepalive_[p.sender.stationReceiver()?1:0]>=200);};
    int selected=-1;
    for(unsigned j=0;j<MAX_PLAYERS-1;++j){unsigned i=(next_+j)%(MAX_PLAYERS-1);
        if(eligible(peers_[i])){selected=int(i);break;}}
    if(selected<0)return;
    bool boot=!peers_[selected].sender.stationReceiver();
    auto key=[](const DownloadSender& sender)->uint32_t{
        if(sender.state==S::BootData)return uint32_t(sender.block_);
        if(sender.state==S::MenuData || sender.state==S::GuestData)
            return sender.position_*4+(sender.sequence_==0xfffe?0u:2u)+(sender.idleReplies_?0u:1u);
        if(sender.state==S::MenuLength || sender.state==S::GuestLength)return sender.idleReplies_?0u:1u;
        return 0u;
    };
    for(unsigned i=0;i<MAX_PLAYERS-1;++i)if(eligible(peers_[i]) && (!peers_[i].sender.stationReceiver())==boot){
        const auto& candidate=peers_[i].sender;const auto& chosen=peers_[selected].sender;
        if(candidate.state<chosen.state || (candidate.state==chosen.state && key(candidate)<key(chosen)))selected=int(i);
    }
    auto offer=[&](unsigned i,uint8_t* out){
        std::memset(out,0,512);auto& p=peers_[i];
        size_t n;
        if(!startupReleased_ && p.sender.state==S::Name){
            // Begin names as each firmware receiver arrives, rather than
            // keeping an early receiver on idle commands before its name.
            // Offer both request shapes; the RSA barrier still waits for all.
            // The signed station later always uses its reference short form.
            bool full=((now/500)&1)==0;
            out[0]=full?3:1;out[1]=17;out[2]=1;n=full?10:6;out[n-2]=2;
        }else if(held(p)){out[0]=out[1]=1;n=4;}
        else n=p.sender.packet(out);
        if(n)normalize(out,n);
        return n;
    };
    uint8_t out[512],other[512];size_t n=offer(unsigned(selected),out);if(!n)return;
    uint16_t recipients=0,slots=0,matching=0;
    for(unsigned i=0;i<MAX_PLAYERS-1;++i){auto& p=peers_[i];
        if(!p.aid || !p.sender.canSend() || (!p.sender.stationReceiver())!=boot)continue;
        size_t m=offer(i,other);
        if(m==n && !std::memcmp(out,other,n)){matching|=uint16_t(1u<<p.aid);slots|=uint16_t(1u<<i);}
    }
    recipients=matching;
    if(!recipients)return;
    const auto& sender=peers_[selected].sender;
    if(!held(peers_[selected]) && (sender.state==S::Name || sender.state==S::Signature ||
       sender.state==S::MenuLength || sender.state==S::GuestLength || sender.state==S::BootData ||
       sender.state==S::MenuData || sender.state==S::GuestData) &&
       now-sender.progressAt_>=250)pacing_.trouble(now);
    interval_=pacing_.interval(boot,n,recipients);
    if(!boot && target_>1)interval_=std::max(16u,interval_);
    if(now-lastSend_<interval_)return;
    const unsigned cohort=boot?0:1;
    uint16_t others=uint16_t(pollMask(boot)&~recipients);
    if(n>4 && others && now-lastKeepalive_[cohort]>=200){
        uint8_t idle[4]={1,1,0,0};uint16_t polls=others;
        if(!send_(context_,idle,sizeof(idle),polls,boot))return;
        for(auto& p:peers_)if(p.aid && (polls&(1u<<p.aid)))p.sender.queued(4,polls);
        lastKeepalive_[cohort]=lastSend_=now;lastRecipients=polls;++packets;
        if(bits(polls)>1)++sharedPackets;
        return;
    }
    if(n>4)write16(out+n-2,recipients);
    if(n>4 && out[1]==17 && (out[2]==3 || out[2]==4))out[n-3]=uint8_t(packets);
    if(!send_(context_,out,n,recipients,boot))return;
    for(unsigned i=0;i<MAX_PLAYERS-1;++i){
        if(slots&(1u<<i)){
            peers_[i].sender.queued(n,recipients);
            if(peers_[i].sender.state==S::Signature && out[1]==17 && out[2]==1)
                peers_[i].sender.replyArmed_=false;
        }
        // A different timing cohort was not polled by this frame. Its
        // outstanding reply still belongs to the command we last sent it.
        else if(peers_[i].aid && (recipients&(1u<<peers_[i].aid)))peers_[i].sender.replyArmed_=false;
    }
    ++packets;if(bits(recipients)>1)++sharedPackets;unsigned count=bits(matching);if(count>1)savedPackets+=count-1;
    if(n==4)lastKeepalive_[cohort]=now;
    lastRecipients=recipients;lastSend_=now;next_=(unsigned(selected)+1)%(MAX_PLAYERS-1);
}
int DownloadBroadcast::progress()const{
    if(!target_)return 0;
    unsigned total=0;
    for(const auto& p:peers_)if(p.known){
        auto s=p.sender.transferState();unsigned value=0;
        if(p.sender.delivered())value=100;
        else if(s<=S::BootFinish)value=unsigned(p.sender.progress())*35/100;
        else if(s<=S::MenuData)value=35+unsigned(p.sender.progress())*5/100;
        else if(s<=S::GuestLength)value=40;
        else value=40+unsigned(p.sender.progress())*59/100;
        total+=value;
    }
    return int(total/target_);
}
const char* DownloadBroadcast::label()const{
    if(!startupReleased_)return "Open DS Download Play on every guest.";
    if(failed())return "A guest needs a retry. Others continue.";
    if(full())return "Opening the game room";
    for(const auto& p:peers_)if(p.known && p.sender.state==S::Selection)return "Select Gartic Phone on every guest.";
    return "Sending shared data to the guests";
}
void DownloadBroadcast::beacon(uint8_t* out,const char* name,uint16_t stream,uint8_t snippet)const{
    DownloadSender descriptor;descriptor.package_=package_;descriptor.beacon(out,name,stream,snippet);
    uint16_t mask=1;for(const auto& p:peers_)if(p.aid)mask|=uint16_t(1u<<p.aid);
    // 0x1D is the WMB session number, not the player capacity. Preserve the
    // reference's 0/1 active indicator at 0x1E: putting a player count here
    // makes a signed station reject discovery as the count changes.
    out[29]=0;out[30]=mask!=1?1:0;
    if(snippet%10==5)out[38+0x236-5*98]=uint8_t(target_+1);
    uint32_t sum=0;for(unsigned i=34;i<136;i+=2)sum+=read16(out+i);
    write16(out+32,uint16_t(~(sum+(sum>>16))));
}
}

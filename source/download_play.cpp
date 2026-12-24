#include "download_play.hpp"
#include "station_codec.hpp"
#include <algorithm>
#include <cstring>
#include <new>
namespace gp {
namespace {
uint16_t crc16(const uint8_t* p,size_t n) { uint16_t c=0xffff;while(n--){c^=*p++;for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xa001:0);}return c; }
void big16(uint8_t* p,uint16_t v){p[0]=uint8_t(v>>8);p[1]=uint8_t(v);}
bool cpuRange(const uint8_t* p,size_t n,int off){uint32_t at=read32(p+off),len=read32(p+off+12),ram=read32(p+off+8),entry=read32(p+off+4)&~1u;return len && at>=0x200 && uint64_t(at)+len<=n && entry>=ram && uint64_t(entry)<uint64_t(ram)+len;}
}
bool DownloadPackage::parse(const uint8_t* p,size_t n) {
    *this=DownloadPackage{};
    if(!p || n<64 || n>DOWNLOAD_LIMIT || std::memcmp(p,"GPDPB001",8) || read32(p+8)!=1 ||
       read32(p+12)!=DOWNLOAD_BUILD || read32(p+36)!=3 || crc32(p,40)!=read32(p+40))return false;
    uint32_t b=read32(p+16),m=read32(p+20),g=read32(p+24),i=read32(p+28);
    if(b<0x200 || m<16 || (m&1) || g<20 || (g&1) || i!=544 || uint64_t(64)+b+m+g+i!=n || crc32(p+64,n-64)!=read32(p+32))return false;
    const uint8_t* boot=p+64;const uint8_t* game=boot+b+m;
    uint32_t rsa=read32(boot+0x80);
    if(!cpuRange(boot,b,0x20)||!cpuRange(boot,b,0x30)||uint64_t(rsa)+0x88>b ||
       std::memcmp(boot+rsa,"ac\1\0",4)||crc16(boot,0x15e)!=read16(boot+0x15e))return false;
    auto validGuest=[](const uint8_t* game,size_t g){
        if(g<512 || read32(game+0x20)!=0x180 || read32(game+0x28)!=0x02332c40 || read32(game+0x2c)!=0x100 ||
           crc16(game,0x15e)!=read16(game+0x15e))return false;
        uint32_t code=read32(game+0x1c0),length=read32(game+0x1c8),ram=read32(game+0x1c4),entry=read32(game+0x24)&~1u;
        if(code<0x200 || !length || uint64_t(code)+length>g || ram<0x02000000 ||
           uint64_t(ram)+length>0x02332c40 || entry<ram || uint64_t(entry)>=uint64_t(ram)+length ||
           read32(game+0x38)!=0x02380000 || uint64_t(read32(game+0x38))+read32(game+0x3c)>0x023e0000 ||
           !cpuRange(game,g,0x30))return false;
        return true;
    };
    if(stationCompressed(game,g)){
        size_t expanded=stationExpandedSize(game,g);
        if(expanded<512 || expanded>DOWNLOAD_LIMIT)return false;
        auto* raw=new(std::nothrow) uint8_t[expanded];if(!raw)return false;
        bool valid=unpackStation(game,g,raw,expanded) && validGuest(raw,expanded);
        delete[] raw;if(!valid)return false;
    }else if(!validGuest(game,g))return false;
    bootstrap=boot;bootSize=b;menu=boot+b;menuSize=m;guest=game;guestSize=g;icon=game+g;
    return codeBlocks()<0xfffe;
}
unsigned DownloadPackage::codeBlocks() const {
    return bootstrap ? unsigned((read32(bootstrap+0x2c)+WMB_BLOCK-1)/WMB_BLOCK+
        (read32(bootstrap+0x3c)+WMB_BLOCK-1)/WMB_BLOCK) : 0;
}
bool DownloadPackage::codeBlock(unsigned index,uint8_t out[WMB_BLOCK]) const {
    if(!bootstrap || index>=codeBlocks())return false;
    unsigned first=unsigned((read32(bootstrap+0x2c)+WMB_BLOCK-1)/WMB_BLOCK);
    int o=index<first?0x20:0x30;if(index>=first)index-=first;
    size_t len=read32(bootstrap+o+12),at=index*WMB_BLOCK;
    std::memset(out,0,WMB_BLOCK);
    if(at+WMB_BLOCK>len && at>=WMB_BLOCK)std::memcpy(out,bootstrap+read32(bootstrap+o)+at-WMB_BLOCK,WMB_BLOCK);
    std::memcpy(out,bootstrap+read32(bootstrap+o)+at,std::min(WMB_BLOCK,len-at));return true;
}
GuestBoot decodeGuestBoot(const uint8_t* p){
    GuestBoot b;if(!p||std::memcmp(p,"GPDSBT04",8)||read32(p+12)!=DOWNLOAD_BUILD||
       !read32(p+8)||p[23]!=3||p[22]<1||p[22]>13||crc32(p,24)!=read32(p+24))return b;
    b.nonce=read32(p+8);b.build=read32(p+12);std::memcpy(b.mac,p+16,6);b.channel=p[22];
    uint8_t any=0;for(auto c:b.mac)any|=c;b.valid=any && !(b.mac[0]&1);return b;
}
bool patchGuestBoot(uint8_t* p,size_t n,const uint8_t mac[6],uint32_t nonce) {
    uint8_t* record=nullptr;
    if(!p||!mac||!nonce)return false;
    for(size_t i=0;i+32<=n;++i)if(!std::memcmp(p+i,"GPDSBT04",8)&&read32(p+i+12)==DOWNLOAD_BUILD&&p[i+23]==3){
        if(record)return false;
        record=p+i;
    }
    if(!record)return false;
    write32(record+8,nonce);std::memcpy(record+16,mac,6);record[22]=1;
    write32(record+24,crc32(record,24));return decodeGuestBoot(record).valid;
}
DownloadPayload::Result DownloadPayload::load(const uint8_t* data,size_t size) {
    reset();
    if(!size)return Result::Missing;
    DownloadPackage parsed;
    if(!parsed.parse(data,size))return Result::Invalid;
    guest_=new(std::nothrow) uint8_t[parsed.guestSize];
    if(!guest_)return Result::OutOfMemory;
    std::memcpy(guest_,parsed.guest,parsed.guestSize);
    parsed.guest=guest_;package_=parsed;return Result::Ready;
}
bool DownloadPayload::bind(const uint8_t mac[6],uint32_t nonce) {
    return patchGuestBoot(guest_,package_.guestSize,mac,nonce);
}
void DownloadPayload::reset() {
    delete[] guest_;guest_=nullptr;package_=DownloadPackage{};
}
void DownloadBatch::reset(){*this=DownloadBatch{};}
bool DownloadBatch::begin(unsigned guests){
    reset();if(!guests || guests>=MAX_PLAYERS)return false;
    target_=uint8_t(guests);return true;
}
bool DownloadBatch::observe(const uint8_t mac[6]){
    if(!mac || !target_ || full() || (mac[0]&1))return false;
    uint8_t any=0;for(unsigned i=0;i<6;++i)any|=mac[i];if(!any)return false;
    if(active_)return !std::memcmp(receiver_,mac,6);
    for(unsigned i=0;i<completed_;++i)if(!std::memcmp(delivered_[i],mac,6))return false;
    std::memcpy(receiver_,mac,6);active_=true;return true;
}
bool DownloadBatch::complete(){
    if(!active_ || full())return false;
    std::memcpy(delivered_[completed_++],receiver_,6);retry();return true;
}
void DownloadBatch::retry(){active_=false;std::memset(receiver_,0,6);}
void DownloadSender::fail(const char* message){
    std::strncpy(error,message,sizeof(error)-1);error[sizeof(error)-1]=0;enter(State::Error);
}
void DownloadSender::enter(State s){if(s==State::Error)failedAt_=state;else idleReplies_=0;if(s==State::Name)fullNameRequest_=false;if(s==State::Signature)signatureQueued_=false;if(s==State::MenuLength || s==State::GuestLength)sizeQueued_=false;if(s==State::BootFinish)bootFinalQueued_=false;state=s;changed_=readyAt_=progressAt_=now_;repeat_=0;replyArmed_=false;}
void DownloadSender::begin(const DownloadPackage& p,uint32_t now,void* c,Send send){
    package_=p;now_=changed_=received_=readyAt_=progressAt_=now;lastSend_=now-DOWNLOAD_SEND_INTERVAL_MS;context_=c;send_=send;
    endpoint=nameMask_=packetSequence_=0;block_=sequence_=0;position_=acknowledged_=repeat_=rejected=replies=0;
    lastReplyCode=lastReplyPort=lastReplyFlags=lastReplySize=0;lastSentBlock=lastRequestedBlock=0;idleReplies_=0;failedAt_=State::Off;
    std::memset(receiverName_,0,sizeof(receiverName_));waitDisconnect_=false;station_=false;guestTerminatorQueued_=false;bootFinalQueued_=false;fullNameRequest_=false;error[0]=0;
    signatureQueued_=sizeQueued_=false;
    state=p.bootstrap&&send?State::Waiting:State::Error;
    if(state==State::Error)std::strcpy(error,"Download files are not ready.");
}
void DownloadSender::cancel(){state=State::Off;endpoint=0;send_=nullptr;guestTerminatorQueued_=false;bootFinalQueued_=false;}
bool DownloadSender::waitingReply() const {return state!=State::Waiting&&state!=State::Off&&state!=State::Error&&state!=State::Delivered;}
void DownloadSender::advance(uint32_t now,uint16_t clients){
    now_=now;
    uint16_t guests=clients&0xfffe;
    if(state==State::Waiting){
        if(waitDisconnect_){if(!guests || now-changed_>=3000)waitDisconnect_=false;else return;}
        if(guests){for(int i=1;i<16;++i)if(guests&(1<<i)){endpoint=uint8_t(i);break;}
            nameMask_=0;std::memset(receiverName_,0,sizeof(receiverName_));received_=now;enter(State::Name);}
        else if(station_ && now-changed_>60000){
            fail("Startup did not reconnect. Restart Download Play, then Retry.");return;
        }
    }
    // The stock receiver can boot the signed station and leave before its
    // FinalReply reaches us. BootFinish proves GotAll was received; also
    // require a successfully queued Final while that exact peer was present.
    // This only waits for the station to reconnect, never marks game delivery.
    if(state==State::BootFinish && bootFinalQueued_ && endpoint &&
       !(guests&(1u<<endpoint))){
        received_=now;waitDisconnect_=true;station_=true;endpoint=0;enter(State::Waiting);
    }
    // Download Station may launch the guest after the first terminator and
    // close its old association without 32 further replies. Only accept that
    // leave after all guest bytes were acknowledged and a terminator was
    // queued while this receiver was still associated. Check before timeouts:
    // the receiver can have booted while the host's main loop was delayed.
    if(state==State::GuestData && package_.guestSize && position_==package_.guestSize &&
       guestTerminatorQueued_ && endpoint && !(guests&(1u<<endpoint))){
        received_=now;enter(State::GuestFinish);
    }
    if(waitingReply() && now-received_>15000){std::strcpy(error,"No valid reply received. Cancel and retry.");enter(State::Error);return;}
    // Choosing a game is a user action, not stalled transfer progress. Keep
    // the silence timeout above, but allow a connected receiver to read the
    // menu and confirmation for as long as needed.
    if(waitingReply() && state!=State::Selection && now-changed_>60000){std::strcpy(error,"Download stalled. Retry.");enter(State::Error);return;}
    if(state==State::Name && !station_ && !nameMask_ && now-changed_>=1000)fullNameRequest_=true;
    if(state==State::SignatureWait && now-changed_>=1000){block_=0;enter(State::BootData);}
    if(state==State::GuestFinish && now-changed_>=3000){enter(State::Delivered);return;}
    return;
}
bool DownloadSender::canSend()const{
    return state!=State::Off && state!=State::Waiting && state!=State::Error && state!=State::Delivered &&
           now_%1600>=100 && now_-lastSend_>=(station_?DOWNLOAD_SEND_INTERVAL_MS:DOWNLOAD_BOOT_SEND_INTERVAL_MS);
}
void DownloadSender::queued(size_t n,uint16_t clients){
    if(state==State::BootFinish && n==6 && endpoint && (clients&(1u<<endpoint)))bootFinalQueued_=true;
    if(state==State::Signature && n==234)signatureQueued_=true;
    if((state==State::MenuLength || state==State::GuestLength) && n==10)sizeQueued_=true;
    if(state==State::BootData)lastSentBlock=block_;
    if(state==State::GuestData && position_==package_.guestSize && n==8 &&
       endpoint && (clients&(1u<<endpoint)))guestTerminatorQueued_=true;
    lastSend_=now_;packetSequence_++;replyArmed_=n>4;
}
void DownloadSender::tick(uint32_t now,uint16_t clients){
    advance(now,clients);
    if(!canSend())return;
    uint8_t out[512]{};size_t n=packet(out);
    if(n && send_(context_,out,n))queued(n,clients);
}

void DownloadSender::input(int peer,const uint8_t* p,size_t n,uint32_t now){
    if(peer!=endpoint||!p||n<2||n>32||size_t(p[0])*2+2!=n||!waitingReply()){++rejected;return;}now_=now;
    ++replies;
    unsigned port=p[1]&15;
    lastReplyFlags=p[1];lastReplySize=uint8_t(n);
    // WMB firmware uses flags 00/01/80/81 for its bootstrap replies.
    // Download Station's later port-based acknowledgements retain their
    // original interpretation and cannot use port zero to ACK game chunks.
    if((p[1]==0 || p[1]==0x80) && state>=State::Name && state<=State::BootFinish)port=1;
    lastReplyPort=uint8_t(port);
    // Short dummy replies mean the receiver is alive, but must not acknowledge
    // a menu/game chunk. The independent progress deadline still detects stalls.
    if(port==1 && n==2){received_=now;return;}
    if(port==1 && n>=10){
        uint8_t op=p[2];
        if(op)lastReplyCode=op;
        if(state==State::Name && op==7 && p[3]<5){
            unsigned seq=p[3];if(!(nameMask_&(1u<<seq)))changed_=progressAt_=now;
            nameMask_|=uint8_t(1u<<seq);
            if(seq){unsigned at=(seq-1)*3;for(unsigned i=0;i<3 && at+i<10;++i)receiverName_[at+i]=char(p[4+i*2]);}
            received_=now;
            if(nameMask_==31){station_=true;for(char c:receiverName_)if(c!=' ')station_=false;enter(State::Signature);}
        }else if(state==State::Signature && op==8 && signatureQueued_){received_=now;enter(station_?State::MenuWait:State::SignatureWait);}
        else if(state==State::SignatureWait){received_=now;}
        else if(state==State::BootData && op==9){
            unsigned next=read16(p+5);if(next>package_.codeBlocks()){++rejected;return;}
            received_=now;lastRequestedBlock=block_=uint16_t(next);if(next>acknowledged_)changed_=progressAt_=now;
            acknowledged_=std::max(acknowledged_,next);
        }else if(state==State::BootData && op==10 && replyArmed_){
            // GotAll is authoritative. A delayed old block request can change
            // our current target before this reply arrives. Its leftover data
            // bytes are not a block number and must not gate completion.
            received_=now;acknowledged_=package_.codeBlocks()+1;enter(State::BootFinish);
        }else if(state==State::BootFinish && (op==9 || op==10)){
            // Old requests and duplicate GotAll replies are normal while the
            // receiver waits for our final command. Continue sending Final.
            received_=now;
        }else if(state==State::BootFinish && op==11){received_=now;waitDisconnect_=true;station_=true;endpoint=0;enter(State::Waiting);}
        else if(state>=State::MenuWait && state<=State::GuestFinish){
            // The station's normal port-1 reply is a transport acknowledgement;
            // its eight data bytes may retain an old bootstrap opcode. Match
            // the reference's port check and ignore those leftover bytes.
            received_=now;
            if(idleReplies_){--idleReplies_;changed_=progressAt_=now;}
            else if((state==State::MenuData||state==State::GuestData) && replyArmed_ && now-lastSend_<250){
                replyArmed_=false;
                size_t total=state==State::MenuData?package_.menuSize:package_.guestSize;
                size_t width=state==State::MenuData?30:126;
                // The reference repeats the first, last and terminator chunks
                // 32 times. Intermediate chunks require two separate sends.
                unsigned repeats=(sequence_==0xfffe||!position_||total-position_<=width)?32:2;
                progressAt_=now;
                if(++repeat_>=repeats){
                    changed_=now;
                    if(sequence_==0xfffe){sequence_=0;repeat_=0;return;}
                    if(position_==total){enter(state==State::MenuData?State::Selection:State::GuestFinish);}
                    else {position_+=uint32_t(std::min<size_t>(width,total-position_));sequence_++;repeat_=0;replyArmed_=false;
                        if(position_==total)idleReplies_=5;}
                }
            }
        }else if(op==0){received_=now;}
        else {++rejected;return;}
    }else if(port==13 && (state==State::MenuWait || (station_ && state==State::Signature && signatureQueued_)) && n>=10 && !std::memcmp(p+2,"demomenu",8)){
        received_=now;enter(State::MenuLength);idleReplies_=10;
    }else if(port==14 && state==State::MenuLength && sizeQueued_){received_=now;position_=0;sequence_=0;enter(State::MenuData);idleReplies_=60;}
    else if(port==13 && state==State::Selection && n>=10 && !std::memcmp(p+2,"file.nds",8)){
        received_=now;enter(State::GuestLength);idleReplies_=10;
    }else if(port==15 && state==State::GuestLength && sizeQueued_){received_=now;position_=0;sequence_=0xfffe;enter(State::GuestData);idleReplies_=5;}
    else ++rejected;
}
size_t DownloadSender::packet(uint8_t* p){
    if(idleReplies_ || clockDifference(now_,readyAt_)<0){p[0]=1;p[1]=1;return 4;}
    if(state==State::MenuLength||state==State::GuestLength){
        // The Wii reference bswaps its native big-endian size before memcpy.
        // The resulting wire integer is little endian, like the DS.
        p[0]=2;p[1]=13;write32(p+2,state==State::MenuLength?package_.menuSize:package_.guestSize);
        p[6]=p[7]=state==State::MenuLength?0:1;p[8]=2;return 10;
    }
    if(state==State::MenuData||state==State::GuestData){
        bool game=state==State::GuestData;size_t width=game?126:30,total=game?package_.guestSize:package_.menuSize;
        size_t count=sequence_==0xfffe?30:std::min<size_t>(width,total-position_);
        p[0]=uint8_t(count/2+1);p[1]=uint8_t(game?31:30);write16(p+2,position_==total?0xffff:sequence_);
        if(sequence_!=0xfffe)std::memcpy(p+4,(game?package_.guest:package_.menu)+position_,count);
        big16(p+4+count,position_==total?0xffff:sequence_);p[6+count]=2;return count+8;
    }
    if(state==State::Selection||state==State::MenuWait||state==State::GuestFinish||state==State::SignatureWait){
        p[0]=1;p[1]=1;return 4;
    }
    p[1]=0x11;
    if(state==State::Name){
        // Keep the reference sender's short request for known receivers. A
        // receiver that gives no name fragments gets the complete six-byte
        // command body documented for WMB, with all five reserved bytes zero.
        if(fullNameRequest()){p[0]=3;p[2]=1;p[8]=2;return 10;}
        p[0]=1;p[2]=1;p[4]=2;return 6;
    }
    if(state==State::BootFinish){p[0]=1;p[2]=5;p[4]=2;return 6;}
    if(state==State::Signature){
        p[0]=0x73;p[2]=3;const uint8_t* h=package_.bootstrap;uint8_t* d=p+3;
        std::memcpy(d,h+0x24,4);std::memcpy(d+4,h+0x34,4);
        write32(d+12,0x027ffe00);write32(d+16,0x027ffe00);write32(d+20,0x160);
        std::memcpy(d+28,h+0x28,4);std::memcpy(d+32,h+0x28,8);
        write32(d+44,0x022c0000);std::memcpy(d+48,h+0x38,8);write32(d+56,1);
        std::memcpy(d+60,h+read32(h+0x80),0x88);p[231]=packetSequence_;p[232]=2;return 234;
    }
    if(state==State::BootData){
        p[2]=4;write16(p+5,block_);
        size_t count=block_?WMB_BLOCK:0x160;p[0]=uint8_t((count+WMB_DATA_OVERHEAD)/2);
        if(block_){if(!package_.codeBlock(block_-1,p+7))return 0;}
        else std::memcpy(p+7,package_.bootstrap,0x160);
        p[7+count]=packetSequence_;p[8+count]=2;return count+10;
    }
    return 0;
}
int DownloadSender::progress()const{
    if(state==State::Delivered)return 100;
    State s=transferState();
    if(s>=State::MenuWait && s<=State::GuestFinish){
        if(s==State::MenuData)return int(uint64_t(position_)*99/package_.menuSize);
        if(s==State::GuestData)return int(uint64_t(position_)*99/package_.guestSize);
        return s==State::GuestFinish?99:0;
    }
    return package_.codeBlocks()?std::min(99,int(acknowledged_*100/(package_.codeBlocks()+1))):0;
}
const char* DownloadSender::label()const{
    switch(state){
    case State::Waiting:return "Waiting for a receiver";
    case State::Name:return "Connecting receiver";
    case State::Signature:case State::SignatureWait:return "Starting signed download";
    case State::BootData:case State::BootFinish:return "Sending the startup program";
    case State::MenuWait:case State::MenuLength:case State::MenuData:return "Opening the receiver menu";
    case State::Selection:return "Select Gartic Phone on the guest";
    case State::GuestLength:case State::GuestData:return "Sending Gartic Phone";
    case State::GuestFinish:return "Switching to the game room";
    case State::Delivered:return "Opening the game room";
    case State::Error:return error;
    default:return "Download Play";
    }
}
const char* DownloadSender::stageLabel()const{
    switch(transferState()){
    case State::Waiting:return "Waiting for receiver";
    case State::Name:return "Receiver name";
    case State::Signature:case State::SignatureWait:return "Signature exchange";
    case State::BootData:return "Startup data";
    case State::BootFinish:return "Startup final command";
    case State::MenuWait:return "Startup reconnect";
    case State::MenuLength:return "Station menu size";
    case State::MenuData:return "Station menu data";
    case State::Selection:return "Game selection";
    case State::GuestLength:return "Guest game size";
    case State::GuestData:return position_==package_.guestSize?"Guest final command":"Guest game data";
    case State::GuestFinish:case State::Delivered:return "Guest startup";
    default:return "Download Play";
    }
}
void DownloadSender::beacon(uint8_t* p,const char* name,uint16_t stream,uint8_t snippet)const{
    // Match the protocol descriptor advertised by the signed Download Station
    // bootstrap we serve (and by the reference sender).
    std::memset(p,0,136);p[1]=9;p[2]=0xbf;write16(p+4,10);write32(p+8,0x08000001);
    write32(p+12,0x00400120);write16(p+16,stream);p[18]=112;p[19]=11;write16(p+20,WMB_CMD_BYTES);write16(p+22,8);
    uint8_t ad[0x358]{};if(package_.icon)std::memcpy(ad,package_.icon,544);
    size_t len=name?std::min(size_t(10),std::strlen(name)):0;ad[0x221]=uint8_t(len);
    for(size_t i=0;i<len;++i)write16(ad+0x222+i*2,uint8_t(name[i]));
    ad[0x236]=2;const char* title="Gartic Phone DS";for(size_t i=0;title[i];++i)write16(ad+0x238+i*2,uint8_t(title[i]));
    snippet%=10;write32(p+24,0x00400120);p[28]=snippet==9?2:0;p[30]=endpoint?1:0;p[31]=snippet;
    // No member list is serialized here. Preserve the reference's empty
    // terminal record rather than inserting a count/AID mask into its body.
    p[34]=snippet==9?0:snippet;p[35]=snippet==9?0:9;
    if(snippet==9)write16(p+36,1);
    else {size_t at=snippet*98,n=std::min(size_t(98),sizeof(ad)-at);write16(p+36,uint16_t(n));std::memcpy(p+38,ad+at,n);}
    uint32_t sum=0;for(int i=34;i<136;i+=2)sum+=read16(p+i);write16(p+32,uint16_t(~(sum+(sum>>16))));
}
}

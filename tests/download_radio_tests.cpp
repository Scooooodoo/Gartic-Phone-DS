// Feed hardware-sized IEEE packets through the real DSWiFi dispatcher and
// production Radio callback. Fake only initialization, copying and locks.
#include "radio.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>
#include "wii_fixture.hpp"
extern "C" {
#include "arm9/ntr/multiplayer.h"
#include "common/wifi_shared.h"
#include "common/mac_addresses.h"
#include "common/spinlock.h"
}
static Wifi_MainStruct shared;
extern "C" { volatile Wifi_MainStruct* WifiData=&shared; }
extern "C" const u16 wifi_reply_mac[]={0x0903,0x00bf,0x1000};
extern "C" const u16 wifi_cmd_mac[]={0x0903,0x00bf,0};
extern "C" const u16 wifi_ack_mac[]={0x0903,0x00bf,0x0300};
extern "C" const u16 wifi_broadcast_addr[]={0xffff,0xffff,0xffff};
static std::array<uint8_t,256> frame;
static size_t frameSize=0;
static int depth=0,copies=0;
static bool lifecycle=false,hardwareIdle=true,holdIdle=false,requestedHost=false;
static bool holdHostReady=false;
static std::vector<Wifi_AccessPoint> scanAPs;
static unsigned hostStarts=0,commands=0,replies=0;
static unsigned disableRequests=0,deinitRequests=0,initializations=0;
static bool hardwareDisabled=false;
static std::vector<uint8_t> lastCommand,lastReply;
static size_t configuredCommand=0,configuredReply=0;
static u16 lastPollMask=0;
static bool requestedClient=false,wiiTest=false,requestedIdle=false;
static int association=ASSOCSTATUS_DISCONNECTED;
static uint8_t signalLevel=0;
static Wifi_AccessPoint wiiAP{},connectedAP{};
extern "C" int enterCriticalSection(){return depth++;}
extern "C" void leaveCriticalSection(int old){assert(depth==old+1);depth=old;}
extern "C" u32 SLasm_Acquire(volatile u32* p,u32 owner){assert(depth&&!(*p));*p=owner;return SPINLOCK_OK;}
extern "C" u32 SLasm_Release(volatile u32* p,u32 owner){assert(depth&&*p==owner);*p=0;return SPINLOCK_OK;}
extern "C" bool Wifi_InitDefault(unsigned){++initializations;hardwareDisabled=false;if(wiiTest){hardwareIdle=false;requestedIdle=false;}return true;}
extern "C" void Wifi_DisableWifi(){++disableRequests;requestedHost=requestedClient=requestedIdle=false;hardwareDisabled=true;}
extern "C" bool Wifi_Deinit(){++deinitRequests;return hardwareDisabled;}
extern "C" void fifoSetValue32Handler(int,void (*)(u32,void*),void*){}
extern "C" int Wifi_MultiplayerHostMode(int clients,size_t command,size_t reply){
    configuredCommand=command;configuredReply=reply;
    if(lifecycle){
        assert(hardwareIdle && clients==7 && ((command==500 && reply==9) || (command==gp::PACKET_BYTES+1 && reply==gp::PACKET_BYTES)));
        ++hostStarts;requestedHost=true;hardwareIdle=false;
        shared.clients={};shared.clients.aid_mask=1;
        shared.curLibraryMode=DSWIFI_MULTIPLAYER_HOST;shared.curMaxClients=7;
    }
    return 0;
}
extern "C" void Wifi_Update(){if(!requestedHost&&!requestedClient&&!holdIdle && (!wiiTest||requestedIdle))hardwareIdle=true;}
extern "C" bool Wifi_LibraryModeReady(){return requestedHost||requestedClient;}
extern "C" bool Wifi_MultiplayerHostReady(){return !holdHostReady && (requestedHost || (!lifecycle && !wiiTest));}
extern "C" bool Wifi_DownloadPlayIdleReady(){return hardwareIdle;}
extern "C" void Wifi_IdleMode(){requestedHost=requestedClient=false;requestedIdle=true;hardwareDisabled=false;}
extern "C" int Wifi_DisconnectAP(){association=ASSOCSTATUS_DISCONNECTED;return 0;}
extern "C" void Wifi_SetChannel(int channel){assert(channel==1);}
extern "C" void Wifi_MultiplayerAllowNewClients(bool){}
extern "C" int Wifi_DownloadPlayBeacon(const u8*){return 0;}
extern "C" void Wifi_MultiplayerHostName(const void*,u8){}
extern "C" int Wifi_BeaconStart(const char*,u32){return 0;}
extern "C" void Wifi_ScanMode(){}
extern "C" int Wifi_GetNumAP(){return !scanAPs.empty()?int(scanAPs.size()):wiiTest?1:0;}
extern "C" int Wifi_GetAPData(int index,Wifi_AccessPoint* ap){if(!scanAPs.empty()){if(index<0 || index>=int(scanAPs.size()))return -1;*ap=scanAPs[size_t(index)];return 0;}if(!wiiTest || index)return -1;*ap=wiiAP;return 0;}
extern "C" int Wifi_AssocStatus(){return association;}
extern "C" int Wifi_MultiplayerClientMode(size_t size){assert(size==32 || size==gp::PACKET_BYTES);assert(hardwareIdle);requestedClient=true;hardwareIdle=false;shared.curLibraryMode=DSWIFI_MULTIPLAYER_CLIENT;return 0;}
extern "C" int Wifi_ConnectOpenAP(Wifi_AccessPoint* ap){connectedAP=*ap;std::memcpy(shared.curAp.bssid,ap->bssid,6);return 0;}
extern "C" int Wifi_ConnectNintendoAP(Wifi_AccessPoint* ap){
    connectedAP=*ap;std::memset(connectedAP.ssid,0,sizeof(connectedAP.ssid));
    std::memcpy(connectedAP.ssid,ap->nintendo.vendor+12,6);connectedAP.ssid_len=32;
    shared.curAp=connectedAP;return 0;
}
extern "C" void Wifi_GetConnectionInfo(Wifi_ConnectionInfo* info){
    *info={};info->ssid_len=shared.curAp.ssid_len;std::memcpy(info->ssid,shared.curAp.ssid,32);
    info->auth_level=shared.authlevel;info->retries=shared.authctr;info->mode=shared.curMode;info->channel=shared.curChannel;
    info->signal_level=signalLevel;
}
extern "C" int Wifi_GetData(int type,int size,unsigned char* out){
    // Radio must use ARM7's MP result, never the old scan-beacon maximum.
    assert(type==WIFIGETDATA_MACADDRESS && size==6);
    const uint8_t mac[6]={2,1,2,3,4,5};std::memcpy(out,mac,6);return 0;
}
extern "C" int Wifi_MultiplayerHostCmdTxFrame(const void* data,size_t size){++commands;const auto* p=static_cast<const uint8_t*>(data);lastCommand.assign(p,p+size);return 0;}
extern "C" int Wifi_MultiplayerClientReplyTxFrame(const void* data,size_t size){++replies;const auto* p=static_cast<const uint8_t*>(data);lastReply.assign(p,p+size);return 0;}
extern "C" int Wifi_MultiplayerClientReplyTxFrameNative(const void* data,size_t size){return Wifi_MultiplayerClientReplyTxFrame(data,size);}
extern "C" void Wifi_MultiplayerKickClientByAID(int aid){shared.clients.reqKickClientAIDMask|=u16(1u<<aid);}
extern "C" void Wifi_RxRawReadPacket(u32 base,u32 size,void* out){
    // The DS ABI uses 32-bit packet addresses. Map that address back into the
    // test buffer without dereferencing a truncated desktop pointer.
    uint32_t offset=base-uint32_t(uintptr_t(frame.data()));
    assert(offset+size<=frameSize);std::memcpy(out,frame.data()+offset,size);++copies;
}
static bool sent(void*,const uint8_t*,size_t,uint16_t,bool){return true;}
static gp::DownloadSender& sender(gp::Radio& radio){return const_cast<gp::DownloadBroadcast::Peer&>(radio.downloader.peer(0)).sender;}
extern "C" int Wifi_MultiplayerHostCmdTxFrameTo(const void* data,size_t size,u16 mask,u16 timing){
    lastPollMask=mask;assert(mask && !(mask&1));assert(timing==0x0106 || timing==0x016a);return Wifi_MultiplayerHostCmdTxFrame(data,size);
}
extern "C" int Wifi_DownloadPlayCmdTxFrameTo(const void* data,size_t size,u16 mask,u16 timing){
    if(shared.downloadTxPending || shared.txbufRead!=shared.txbufWrite)return -2;
    return Wifi_MultiplayerHostCmdTxFrameTo(data,size,mask,timing);
}
static void receive(const uint8_t* data,size_t length,size_t trailer=0,u16 control=TYPE_DATA_CF_ACK|FC_TO_DS,unsigned aid=1){
    frame.fill(0);frameSize=sizeof(IEEE_DataFrameHeader)+length+trailer;
    assert(frameSize<=frame.size());auto* ieee=reinterpret_cast<IEEE_DataFrameHeader*>(frame.data());
    ieee->frame_control=control;
    std::memcpy(ieee->addr_2,shared.clients.list[aid-1].macaddr,6);
    std::memcpy(ieee->addr_3,wifi_reply_mac,6);
    if(length)std::memcpy(frame.data()+sizeof(IEEE_DataFrameHeader),data,length);
    Wifi_MultiplayerHandlePacketFromClient(frame.data(),frameSize);
    assert(!depth&&!shared.clients.spinlock);
}
static void emptyAndFlagReplies(){
    gp::Radio radio;assert(radio.hostMode("Test",false,0));radio.mode=gp::Radio::Mode::Downloading;
    uint8_t bootstrap[512]{};gp::DownloadPackage package;package.bootstrap=bootstrap;
    assert(radio.downloader.begin(package,0,1,nullptr,sent));
    assert(radio.downloader.observe(1,reinterpret_cast<const uint8_t*>(shared.clients.list[0].macaddr)));radio.downloader.tick(200);
    receive(nullptr,0,0,TYPE_CF_ACK|FC_TO_DS);
    assert(radio.downloadReplies==1 && radio.downloadEmptyReplies==1 && !radio.downloadBadReplies);
    assert(sender(radio).nameParts()==0 && sender(radio).lastReplySize==2);
    // Repeated header-only replies keep the association alive but cannot
    // bypass the independent deadline for actual transfer progress.
    for(unsigned sequence=0;sequence<5;++sequence){
        uint8_t reply[10]={4,uint8_t(sequence&1?0x80:0),7,uint8_t(sequence)};
        if(sequence)for(int i=4;i<10;i+=2)reply[i]=' ';
        receive(reply,sizeof(reply));
    }
    assert(radio.downloader.state==gp::DownloadSender::State::Signature && sender(radio).nameParts()==5);
    radio.downloader.tick(220);uint8_t rsaReply[10]={4,0x80,8};receive(rsaReply,sizeof(rsaReply));
    assert(radio.downloader.state==gp::DownloadSender::State::MenuWait);
    assert(radio.downloadReplies==7 && !radio.downloadBadReplies && !sender(radio).rejected);
    std::puts("PASS actual Radio/ARM9: header-only CF-Ack is liveness only; zero/80 bootstrap flags complete the name and RSA exchange");
}
static void nameExchange(size_t trailer){
    Wifi_MultiplayerDownloadReceiverMode(true);
    gp::Radio radio;assert(radio.hostMode("Test",false,0));radio.mode=gp::Radio::Mode::Downloading;
    uint8_t bootstrap[512]{};gp::DownloadPackage package;package.bootstrap=bootstrap;
    assert(radio.downloader.begin(package,0,1,nullptr,sent));
    assert(radio.downloader.observe(1,reinterpret_cast<const uint8_t*>(shared.clients.list[0].macaddr)));radio.downloader.tick(200);
    assert(radio.downloader.state==gp::DownloadSender::State::Name);
    const uint8_t idle[4]={1,1,0,0};
    assert(gp::Radio::sendDownload(&radio,idle,sizeof(idle),2,!sender(radio).stationReceiver()));

    for(int sequence=0;sequence<5;++sequence){
        uint8_t reply[10]={4,1,7,uint8_t(sequence)};
        if(sequence)for(int at=4;at<10;at+=2)reply[at]=' ';
        receive(reply,sizeof(reply),trailer);
    }
    std::printf("Hardware name exchange, trailer %zu: state %d, rejected %u\n",
        trailer,int(radio.downloader.state),sender(radio).rejected);std::fflush(stdout);
    assert(radio.downloader.state==gp::DownloadSender::State::Signature);
    assert(sender(radio).nameParts()==5 && radio.downloadReplies==5 && !radio.downloadBadReplies);
    assert(sender(radio).stationReceiver());
    assert(gp::Radio::sendDownload(&radio,idle,sizeof(idle),2,!sender(radio).stationReceiver()));
    assert(shared.reqFlags & WFLAG_REQ_DOWNLOADPLAY_RX);
    radio.downloader.tick(220);uint8_t rsaReply[10]={4,1,8};receive(rsaReply,sizeof(rsaReply),trailer);
    assert(radio.downloader.state==gp::DownloadSender::State::MenuWait);
    uint8_t menuRequest[10]={4,13};std::memcpy(menuRequest+2,"demomenu",8);
    receive(menuRequest,sizeof(menuRequest),trailer);
    assert(radio.downloader.state==gp::DownloadSender::State::MenuLength);
    assert(sender(radio).idleRepliesRemaining()==10);
    uint8_t idleReply[10]={4,1,8};
    for(unsigned i=0;i<10;++i)receive(idleReply,sizeof(idleReply),trailer);
    radio.downloader.tick(240); // Arms length only after ten station replies.
    uint8_t lengthReply[10]={4,14};receive(lengthReply,sizeof(lengthReply),trailer);
    assert(radio.downloader.state==gp::DownloadSender::State::MenuData);
    assert(sender(radio).idleRepliesRemaining()==60);
    assert(radio.downloadReplies==18 && !radio.downloadBadReplies && !sender(radio).rejected);
}
static void rejectTruncatedReplies(){
    gp::Radio radio;assert(radio.hostMode("Test",false,0));radio.mode=gp::Radio::Mode::Downloading;
    uint8_t bootstrap[512]{};gp::DownloadPackage package;package.bootstrap=bootstrap;
    assert(radio.downloader.begin(package,0,1,nullptr,sent));
    assert(radio.downloader.observe(1,reinterpret_cast<const uint8_t*>(shared.clients.list[0].macaddr)));radio.downloader.tick(200);
    uint8_t reply[10]={4,1,7,0};receive(reply,6); // Count says ten, RX data has six.
    reply[0]=255;receive(reply,sizeof(reply));
    reply[0]=4;receive(reply,sizeof(reply),6); // An arbitrary excess is not an FCS.
    assert(radio.downloadBadReplies==3 && sender(radio).nameParts()==0);
    uint8_t shortDummy[2]={0,1};receive(shortDummy,sizeof(shortDummy));
    assert(sender(radio).replies==1 && !sender(radio).rejected);
    assert(radio.downloader.state==gp::DownloadSender::State::Name);
}
static void associate(unsigned receiver,unsigned aid){
    auto& client=shared.clients.list[aid-1];client.state=WIFI_CLIENT_ASSOCIATED;
    client.association_id=aid;shared.clients.aid_mask|=u16(1u<<aid);
    const uint8_t mac[6]={2,0,0,0,0,uint8_t(receiver)};std::memcpy(client.macaddr,mac,6);
}
static void mixedFirmwareReplies(){
    lifecycle=false;gp::Radio radio;assert(radio.hostMode("Mixed",false,0));radio.mode=gp::Radio::Mode::Downloading;
    Wifi_MultiplayerDownloadReceiverMode(true);shared.curLibraryMode=DSWIFI_MULTIPLAYER_HOST;shared.curMaxClients=7;
    shared.clients={};shared.clients.aid_mask=1;
    uint8_t bootstrap[1024]{};gp::DownloadPackage package;package.bootstrap=bootstrap;gp::write32(bootstrap+0x80,512);
    assert(radio.downloader.begin(package,0,4,nullptr,sent));
    for(unsigned aid=1;aid<=4;++aid){associate(aid,aid);assert(radio.observeDownloadReceiver(aid));}
    radio.downloader.tick(200);
    const uint8_t flags[]={0,0x81,1,0x80};
    for(unsigned fragment=0;fragment<5;++fragment)for(unsigned aid=1;aid<=4;++aid){
        uint8_t reply[10]={4,flags[aid-1],7,uint8_t(fragment)};
        if(fragment)for(unsigned j=4;j<10;j+=2)reply[j]=uint8_t('A'+aid);
        receive(reply,sizeof(reply),aid%2?0:4,TYPE_DATA_CF_ACK|FC_TO_DS,aid);
    }
    radio.downloader.tick(220);
    for(unsigned aid=1;aid<=4;++aid){uint8_t reply[10]={4,flags[aid-1],8};receive(reply,sizeof(reply),0,TYPE_DATA_CF_ACK|FC_TO_DS,aid);}
    for(unsigned i=0;i<4;++i)assert(radio.downloader.peer(i).sender.state==gp::DownloadSender::State::SignatureWait);
    assert(radio.downloader.pollMask(true)==0x1e && !radio.downloader.pollMask(false));
    assert(!radio.downloadBadReplies && radio.downloadReplies==24);
    std::puts("PASS actual Radio/ARM9: four mixed firmware reply forms share one host, correct per-MAC routing and signature ACKs");
}
static void batchLifecycle(){
    lifecycle=true;hardwareIdle=true;holdIdle=false;requestedHost=false;hostStarts=0;
    gp::Radio radio;uint32_t now=10;
    assert(radio.startDownload("Test",now,0x12345678,7));
    assert(!hostStarts && radio.mode==gp::Radio::Mode::DownloadStopping);
    radio.tick(++now);assert(hostStarts==1 && radio.mode==gp::Radio::Mode::DownloadStarting);
    radio.tick(++now);assert(radio.mode==gp::Radio::Mode::Downloading);
    const auto& package=radio.downloadPayload_.package();const uint8_t* guest=package.guest;
    std::vector<uint8_t> original(guest,guest+package.guestSize);
    for(unsigned aid=1;aid<=7;++aid)associate(aid,aid);
    radio.tick(++now);assert(radio.downloader.known()==7 && radio.downloader.connected()==7);
    const uint8_t targeted[6]={1,17,1,0,2,0};
    assert(gp::Radio::sendDownload(&radio,targeted,sizeof(targeted),2,true));
    assert(lastPollMask==2 && lastCommand[4]==2); // Physical and payload recipients must agree.
    unsigned sentBefore=radio.downloadSent,busyBefore=radio.downloadBusy;
    shared.downloadTxPending=2;
    assert(!gp::Radio::sendDownload(&radio,targeted,sizeof(targeted),2,true));
    assert(radio.downloadSent==sentBefore && radio.downloadBusy==busyBefore+1);
    shared.downloadTxPending=0;
    auto& leaving=const_cast<gp::DownloadBroadcast::Peer&>(radio.downloader.peer(0)).sender;
    leaving.state=gp::DownloadSender::State::Waiting;
    assert(radio.downloader.pollMask(true)==0xfc); // FinalReply peer must be allowed to leave and boot.
    leaving.state=gp::DownloadSender::State::Name;
    const uint8_t extra[6]={2,0,0,0,0,99};assert(!radio.downloader.observe(1,extra));
    assert(!radio.canFinishDownload());
    // Only inject terminal protocol outcomes at this real radio lifecycle
    // boundary. Separate wire tests reconstruct all files for all seven peers.
    for(unsigned i=0;i<7;++i){
        auto& peer=const_cast<gp::DownloadBroadcast::Peer&>(radio.downloader.peer(i));
        if(i==2){peer.sender.fail("Lost receiver");radio.tick(++now);
            assert(radio.downloader.failed()==1 && radio.downloader.completed()==2);
            assert(radio.retryDownload(++now));assert(radio.downloader.completed()==2 && hostStarts==1);
        }
        peer.sender.state=gp::DownloadSender::State::Delivered;radio.tick(++now);
        assert(radio.downloader.completed()==i+1 && radio.canFinishDownload());
        assert(package.guest==guest && std::equal(original.begin(),original.end(),guest));
    }
    assert(radio.downloader.full() && hostStarts==1);
    shared.downloadTxPending=2;assert(!radio.finishDownload());
    assert(radio.mode==gp::Radio::Mode::Downloading && radio.downloadPayload_.package().guest);
    shared.downloadTxPending=0;shared.txbufWrite=4;assert(!radio.finishDownload());
    shared.txbufRead=4;
    holdIdle=true;assert(radio.finishDownload());assert(!radio.downloadPayload_.package().guest);
    radio.tick(++now);assert(radio.mode==gp::Radio::Mode::DownloadStopping);
    holdIdle=false;radio.tick(++now);assert(radio.downloadStopped());
    assert(!(shared.reqFlags&(WFLAG_REQ_DOWNLOADPLAY_RX|WFLAG_REQ_DOWNLOADPLAY_BOOT)));
    assert(radio.downloader.completed()==7);radio.stop();assert(!radio.downloader.target());
    std::puts("PASS actual Radio: seven concurrent MAC identities on one AP, isolated retry, shared immutable guest/token, confirmed idle and cleanup before game-room startup");
    std::puts("PASS actual Radio: busy command credit cannot count as a send, and complete downloads retain their bound payload until radio drain");
}
static void restartAndMixedDiscovery(){
    lifecycle=true;wiiTest=false;hostStarts=0;requestedHost=requestedClient=false;hardwareIdle=false;holdIdle=true;holdHostReady=true;
    gp::Radio host;assert(host.hostMode("Restart",true,10));host.tick(11);assert(!hostStarts && host.mode==gp::Radio::Mode::HostIdleWait);
    holdIdle=false;host.tick(12);assert(hostStarts==1 && host.mode==gp::Radio::Mode::HostStarting);
    holdHostReady=false;host.tick(13);assert(host.mode==gp::Radio::Mode::Hosting);
    for(unsigned cycle=0;cycle<6;++cycle){
        holdIdle=true;host.stop();assert(host.hostMode("Restart",true,20+cycle*10));host.tick(21+cycle*10);
        assert(hostStarts==cycle+1 && host.mode==gp::Radio::Mode::HostIdleWait);
        holdIdle=false;host.tick(22+cycle*10);assert(hostStarts==cycle+2 && host.mode==gp::Radio::Mode::Hosting);
    }
    host.stop();lifecycle=false;requestedHost=requestedClient=false;hardwareIdle=true;
    scanAPs.resize(4);
    for(unsigned i=0;i<scanAPs.size();++i){auto& ap=scanAPs[i];ap={};ap.flags=WFLAG_APDATA_NINTENDO_TAG;ap.nintendo.allows_connections=true;ap.nintendo.game_id=i==0?gp::LOCAL_GAME_ID:i<3?gp::GUEST_GAME_ID:123;
        ap.bssid[0]=2;ap.bssid[5]=uint8_t(i+1);ap.nintendo.name_len=1;ap.nintendo.name[0]=uint16_t('A'+i);}
    gp::Radio installed;assert(installed.scan(false,100));installed.tick(101);installed.tick(601);
    assert(installed.mode==gp::Radio::Mode::Scanning && installed.roomCount==3);
    bool found=false;for(int i=0;i<installed.roomCount;++i)if(installed.rooms[i].ap.nintendo.game_id==gp::GUEST_GAME_ID){found=true;assert(installed.connect(i,602));break;}assert(found);
    association=ASSOCSTATUS_ASSOCIATED;installed.tick(603);assert(installed.mode==gp::Radio::Mode::Connected);
    association=ASSOCSTATUS_DISCONNECTED;installed.tick(604);assert(installed.mode==gp::Radio::Mode::Error);installed.stop();
    gp::GuestBoot boot;boot.valid=true;boot.mac[0]=2;boot.mac[5]=2;
    gp::Radio limited;limited.bindGuest(boot);assert(limited.scan(true,700));limited.tick(701);limited.tick(1201);
    assert(limited.roomCount==1 && limited.rooms[0].ap.bssid[5]==2);limited.stop();scanAPs.clear();requestedClient=false;hardwareIdle=true;
    puts("PASS actual Radio: waits for idle and completed host setup, six immediate rehosts, installed discovery of both room types, bound guest discovery and disconnect detection");
}
static void gameplayPolling(){
    lifecycle=false;gp::Radio radio;assert(radio.hostMode("Poll",false,0));
    radio.tick(0);
    assert(configuredCommand==gp::PACKET_BYTES+1 && configuredReply==gp::PACKET_BYTES);
    radio.mode=gp::Radio::Mode::Hosting;commands=0;
    radio.tick(32);assert(commands==0);radio.tick(33);
    assert(commands==1 && lastCommand==std::vector<uint8_t>{0});
    uint8_t packet[gp::PACKET_BYTES]{};for(unsigned i=0;i<sizeof(packet);++i)packet[i]=uint8_t(i);
    assert(gp::Radio::send(&radio,7,packet,sizeof(packet)));
    assert(lastCommand.size()==sizeof(packet)+1 && lastCommand[0]==7);
    assert(!std::memcmp(lastCommand.data()+1,packet,sizeof(packet)));
    unsigned sent=commands;radio.tick(65);assert(commands==sent);radio.tick(66);assert(commands==sent+1);
    radio.mode=gp::Radio::Mode::Connected;replies=0;
    assert(gp::Radio::send(&radio,0,packet,sizeof(packet)) && replies==1 && lastReply.size()==sizeof(packet));
    assert(!std::memcmp(lastReply.data(),packet,sizeof(packet)));
    shared.curLibraryMode=DSWIFI_MULTIPLAYER_CLIENT;shared.clients.curClientAID=7;
    assert(Wifi_MultiplayerGetOwnAID()==7);
    Wifi_MultiplayerFromHostSetPacketHandler(gp::Radio::fromHost);
    for(unsigned target: {0u,6u,7u,8u}){
        frame.fill(0);auto* h=reinterpret_cast<MultiplayerHostIeeeDataFrame*>(frame.data());
        h->ieee.frame_control=TYPE_DATA_CF_POLL|FC_FROM_DS;
        std::memcpy(h->ieee.addr_1,wifi_cmd_mac,6);std::memcpy(h->ieee.addr_3,shared.curAp.bssid,6);
        frameSize=sizeof(*h)+sizeof(packet)+1;frame[sizeof(*h)]=uint8_t(target);
        std::memcpy(frame.data()+sizeof(*h)+1,packet,sizeof(packet));
        unsigned before=radio.head_;Wifi_MultiplayerHandlePacketFromHost(frame.data(),frameSize);
        assert(radio.head_==before+(target==7));
    }
    assert(radio.head_==1 && radio.incoming_[0].peer==0 && radio.incoming_[0].size==sizeof(packet));
    assert(!std::memcmp(radio.incoming_[0].data,packet,sizeof(packet)));
    // Actual host dispatcher verifies the source MAC and AID of polled replies.
    radio.mode=gp::Radio::Mode::Hosting;shared.curLibraryMode=DSWIFI_MULTIPLAYER_HOST;shared.curMaxClients=7;
    assert(!Wifi_MultiplayerGetOwnAID());Wifi_MultiplayerDownloadReceiverMode(false);
    shared.clients.list[6].state=WIFI_CLIENT_ASSOCIATED;shared.clients.list[6].association_id=7;
    const u16 mac[]={0x0202,0x0403,0x0607};std::memcpy(shared.clients.list[6].macaddr,mac,6);
    frame.fill(0);auto* h=reinterpret_cast<MultiplayerClientIeeeDataFrame*>(frame.data());
    h->ieee.frame_control=TYPE_DATA_CF_ACK|FC_TO_DS;h->client_aid=7;
    std::memcpy(h->ieee.addr_3,wifi_reply_mac,6);std::memcpy(h->ieee.addr_2,mac,6);
    std::memcpy(frame.data()+sizeof(*h),packet,sizeof(packet));frameSize=sizeof(*h)+sizeof(packet);
    Wifi_MultiplayerHandlePacketFromClient(frame.data(),frameSize);
    assert(radio.head_==2 && radio.incoming_[1].peer==7);
    assert(!std::memcmp(radio.incoming_[1].data,packet,sizeof(packet)));
    std::puts("PASS actual Radio/ARM9: seven-client CMD/REPLY sizing, idle polls, targeted host packets, own-AID filtering and verified guest replies");
}
static void wiiImportRadio(){
    lifecycle=false;wiiTest=true;wiiAP={};wiiAP.channel=6;wiiAP.flags=WFLAG_APDATA_NINTENDO_TAG;
    wiiAP.bssid[0]=2;wiiAP.bssid[5]=8;
    auto& n=wiiAP.nintendo;n.vendor_size=44;auto* v=n.vendor;
    v[1]=9;v[2]=0xbf;v[8]=1;v[12]=0x12;v[13]=4;v[16]=0x56;v[17]=0x78;v[18]=20;v[24]='W';
    gp::Radio radio;assert(radio.startWii("Tester",0));assert(requestedIdle);radio.tick(1);
    assert(radio.mode==gp::Radio::Mode::WiiScanning && radio.roomCount==1 && !std::strcmp(radio.rooms[0].name,"W"));
    assert(!radio.rooms[0].ap.nintendo.allows_connections); // Native Wii has no private DSWiFi join flag.
    assert(radio.connectWii(0,2));assert(connectedAP.ssid_len==32);
    assert(!std::memcmp(connectedAP.ssid,v+12,6));for(unsigned i=6;i<32;++i)assert(!connectedAP.ssid[i]);
    signalLevel=1;association=ASSOCSTATUS_ASSOCIATED;shared.clients.curClientAID=7;radio.tick(3);
    assert(radio.mode==gp::Radio::Mode::WiiConnected && lastReply.size()==26 && lastReply[1]==4 && lastReply[4]==0xf0);
    assert(radio.wiiInfo.ssidSize==32 && radio.wiiInfo.joinGame==0x412 && radio.wiiInfo.joinStream==0x7856);
    assert(radio.wiiInfo.signalLevel==1);
    uint32_t signalTime=3;
    for(uint8_t level:{0,1,2,3,1,0}){
        signalLevel=level;radio.tick(++signalTime);assert(radio.wiiInfo.signalLevel==level);
    }
    auto fromWii=[&](unsigned seq,unsigned cmd){
        auto p=testWiiPacket(uint8_t(seq),uint8_t(cmd),128);frame.fill(0);auto* h=reinterpret_cast<MultiplayerHostIeeeDataFrame*>(frame.data());
        h->ieee.frame_control=TYPE_DATA_CF_POLL|FC_FROM_DS;std::memcpy(h->ieee.addr_1,wifi_cmd_mac,6);std::memcpy(h->ieee.addr_3,shared.curAp.bssid,6);
        frameSize=sizeof(*h)+p.size();std::memcpy(frame.data()+sizeof(*h),p.data(),p.size());
        Wifi_MultiplayerHandlePacketFromHost(frame.data(),frameSize);radio.tick(radio.changedAtNow_+10);
    };
    fromWii(2,0xd0);assert(lastReply==std::vector<uint8_t>({2,4,3,0,0xd0,0}));
    fromWii(4,0x10);fromWii(6,0x30);fromWii(8,0x50);radio.tick(518);
    assert(radio.wii.stage==gp::WiiMiiReceiver::Stage::Finishing && radio.mode==gp::Radio::Mode::WiiConnected);
    fromWii(10,0xd0);assert(lastReply==std::vector<uint8_t>({2,4,11,0,0xe0,0}));radio.tick(1000);
    assert(radio.wii.stage==gp::WiiMiiReceiver::Stage::Complete && radio.mode==gp::Radio::Mode::WiiConnected);
    // The real Radio path completes while the Wii is still associated.
    assert(association==ASSOCSTATUS_ASSOCIATED);radio.tick(20000);
    assert(radio.wii.stage==gp::WiiMiiReceiver::Stage::Complete);
    association=ASSOCSTATUS_DISCONNECTED;radio.tick(20001);
    assert(radio.wiiInfo.signalLevel==0);
    assert(radio.wii.stage==gp::WiiMiiReceiver::Stage::Complete && radio.wii.avatar.hair==71 && radio.wiiInfo.aid==7);
    radio.stop();assert(!radio.wiiActive_ && radio.mode==gp::Radio::Mode::Off);
    v[19]=1;assert(radio.startWii("Again",600));radio.tick(601);assert(radio.roomCount==1);radio.stop();
    v[12]=0x13;assert(radio.startWii("Other",700));radio.tick(701);assert(!radio.roomCount && radio.wiiInfo.beacons==1);radio.stop();
    wiiTest=false;association=ASSOCSTATUS_DISCONNECTED;
    puts("PASS actual Radio/ARM9 Wii path: 44-byte beacons of types 0/1, GGID isolation, native SSID, AID7 addressing, real host dispatcher, complete receipt and clean restart");
}
static void offlinePowerLifecycle(){
    lifecycle=false;wiiTest=false;hardwareIdle=true;holdIdle=false;
    requestedHost=requestedClient=false;
    gp::Radio radio;
    const unsigned firstInit=initializations;
    assert(radio.hostMode("Power",false,0));radio.tick(1);radio.tick(2);
    const unsigned beforeDisable=disableRequests,beforeDeinit=deinitRequests;
    radio.stop();assert(disableRequests==beforeDisable+1);
    radio.tick(251);assert(deinitRequests==beforeDeinit && radio.initialized_);
    radio.tick(252);assert(deinitRequests==beforeDeinit+1 && !radio.initialized_);
    radio.tick(1000);assert(deinitRequests==beforeDeinit+1);
    assert(radio.hostMode("Wake",true,1001));assert(initializations==firstInit+2);
    radio.tick(1002);radio.tick(1003);assert(radio.mode==gp::Radio::Mode::Hosting);
    // Rapid room/scan handoffs cancel shutdown before the grace period.
    radio.stop();assert(radio.scan(false,1004));
    radio.tick(1005);radio.tick(1505);
    assert(radio.mode==gp::Radio::Mode::Scanning && deinitRequests==beforeDeinit+1);
    radio.stop();radio.tick(1800);assert(!radio.initialized_);
    // An ARM7 that has not acknowledged disable must not be freed.
    assert(radio.hostMode("Slow",false,1801));radio.tick(1802);radio.stop();
    hardwareDisabled=false;radio.tick(2200);assert(radio.initialized_);
    hardwareDisabled=true;radio.tick(2201);assert(!radio.initialized_);
    puts("PASS offline power: delayed shutdown, restart/rehost/scan, cancelled teardown and ARM7 acknowledgment guard");
}
int main(){
    shared.curLibraryMode=DSWIFI_MULTIPLAYER_HOST;shared.curMaxClients=7;
    shared.clients.list[0].state=WIFI_CLIENT_ASSOCIATED;
    shared.clients.list[0].association_id=1;
    const u16 mac[]={0x0202,0x0403,0x0605};std::memcpy(shared.clients.list[0].macaddr,mac,6);
    Wifi_MultiplayerDownloadReceiverMode(true);
    nameExchange(0); // RX length excludes FCS: 24-byte IEEE header + 10-byte reply.
    nameExchange(2); // RX ring-buffer alignment padding.
    nameExchange(4); // Tolerate the observed emulator/legacy trailing bytes too.
    rejectTruncatedReplies();
    emptyAndFlagReplies();
    std::puts("PASS hardware-sized stock name replies reach the actual Radio/driver handshake without truncation");
    std::puts("PASS actual Radio changes from firmware timing to station timing after the station name, keeping stock reply filters");
    mixedFirmwareReplies();
    batchLifecycle();
    restartAndMixedDiscovery();
    gameplayPolling();
    wiiImportRadio();
    offlinePowerLifecycle();
}

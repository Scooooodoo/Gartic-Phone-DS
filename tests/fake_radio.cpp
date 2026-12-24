// UI integration uses the real App, Session, Transport and rasterizer, with
// an in-memory radio. This does not emulate DSWiFi or verify hardware drivers.
#include "fake_radio.hpp"
#include <cstdio>
#include <algorithm>
#include <array>
#include <cassert>
#include <deque>
#include <vector>

#ifndef __NDS__
TestPersonalData personal;
TestPersonalData* PersonalData=&personal;
#endif
namespace {
struct Peer { gp::Radio* radio=nullptr;gp::Session* session=nullptr; };
struct Packet { int to,from;uint32_t due;std::vector<uint8_t> data; };
std::array<Peer,gp::MAX_PLAYERS> peers;
std::array<uint32_t,gp::MAX_PLAYERS> offsets;
std::deque<Packet> packets;
uint32_t now=0;
size_t largest=0;
int downloads=0;
bool downloadsEnabled=false,guestHost=false;
gp::Radio* activeDownload=nullptr;
#ifndef GARTIC_GUEST
gp::Radio* activeWii=nullptr;
unsigned wiiPeers=1;
bool immediateWii=true;
#endif
uint32_t boundNonce=0;
int downloadFinishes=0,stopTicks=0;
unsigned connectionFailures=0,scanFailures=0;
int endpoint(const gp::Radio* radio) {
    for(int i=0;i<gp::MAX_PLAYERS;++i)if(peers[i].radio==radio)return i;
    return -1;
}
}
namespace fake {
#ifndef GARTIC_GUEST
gp::Radio& wiiRadio(){assert(activeWii);return *activeWii;}
void configureWii(unsigned count,bool immediate){assert(count<=12);wiiPeers=count;immediateWii=immediate;}
void announceWii(unsigned count){
    assert(activeWii && count<=12);wiiPeers=count;activeWii->roomCount=int(count);
    for(unsigned i=0;i<count;++i){activeWii->rooms[i]=gp::Radio::Room{};std::snprintf(activeWii->rooms[i].name,sizeof(activeWii->rooms[i].name),"Wii %u",i%12+1);}
}
void associateWii(uint32_t time){
    assert(activeWii && activeWii->mode==gp::Radio::Mode::WiiConnecting);
    activeWii->mode=gp::Radio::Mode::WiiConnected;activeWii->wiiInfo.signalLevel=3;
    const uint16_t name[]={'D','S'};activeWii->wii.begin(name,2,time);
}
#endif
void reset(){peers={};offsets={};packets.clear();now=0;largest=0;downloads=0;downloadsEnabled=guestHost=false;activeDownload=nullptr;boundNonce=0;downloadFinishes=stopTicks=0;connectionFailures=scanFailures=0;}
int downloadAttempts(){return downloads;}
void enableDownloads(){downloadsEnabled=true;}
void completeDownload(uint8_t device){
    assert(activeDownload);const uint8_t mac[6]={2,0,0,0,0,device};
    auto& host=activeDownload->downloader;
    assert(host.observe(device,mac));
    for(unsigned i=0;i<host.target();++i)if(host.peer(i).known && !std::memcmp(host.peer(i).mac,mac,6))
        const_cast<gp::DownloadBroadcast::Peer&>(host.peer(i)).sender.state=gp::DownloadSender::State::Delivered;
    host.tick(now);
}
void failDownload(uint8_t device){
    assert(activeDownload);auto& host=activeDownload->downloader;const uint8_t mac[6]={2,0,0,0,0,device};
    assert(host.observe(device,mac));
    for(unsigned i=0;i<host.target();++i)if(host.peer(i).known && !std::memcmp(host.peer(i).mac,mac,6))
        const_cast<gp::DownloadBroadcast::Peer&>(host.peer(i)).sender.fail("Fixture lost receiver");
    host.tick(now);
}
void failConnections(unsigned count){connectionFailures=count;}
void failScans(unsigned count){scanFailures=count;}
gp::Radio& downloadRadio(){assert(activeDownload);return *activeDownload;}
uint32_t downloadNonce(){return boundNonce;}
int downloadFinishAttempts(){return downloadFinishes;}
bool hostUsesGuestRoom(){return guestHost;}
bool hasSession(int i){return i>=0 && i<gp::MAX_PLAYERS && peers[i].session;}
void setClockOffset(int endpoint,uint32_t offset){offsets.at(endpoint)=offset;}
void deliver(uint32_t frame) {
    now=frame;
    while(!packets.empty() && packets.front().due<=now) {
        Packet p=std::move(packets.front());packets.pop_front();
        if(peers[p.to].session)peers[p.to].session->input(p.from,p.data.data(),p.data.size(),now+offsets[p.to]);
    }
}
gp::Session& session(int i){assert(i>=0 && i<gp::MAX_PLAYERS && peers[i].session);return *peers[i].session;}
size_t largestObject(){return largest;}
void resetObjectMetric(){largest=0;}
}
namespace gp {
#ifndef GARTIC_GUEST
bool Radio::startWii(const char*,uint32_t){
    stop();activeWii=this;wiiActive_=true;mode=Mode::WiiScanning;fake::announceWii(wiiPeers);return true;
}
bool Radio::connectWii(int index,uint32_t now){
    if(index<0 || index>=roomCount || mode!=Mode::WiiScanning)return false;
    mode=Mode::WiiConnecting;if(immediateWii)fake::associateWii(now);return true;
}
#endif
bool Radio::startDownload(const char*,uint32_t time,uint32_t nonce,unsigned guests){
    ++downloads;
    if(!guests || guests>=MAX_PLAYERS)return false;
    if(!downloadsEnabled){std::strcpy(error,"Prepared download files are missing.");return false;}
    static uint8_t boot[512]{};DownloadPackage package;package.bootstrap=boot;
    assert(downloader.begin(package,time,guests,this,[](void*,const uint8_t*,size_t,uint16_t,bool){return false;}));
    activeDownload=this;boundNonce=nonce;mode=Mode::Downloading;return true;
}
bool Radio::finishDownload(){
    ++downloadFinishes;
    if(!canFinishDownload())return false;
    downloadRestart_=false;mode=Mode::DownloadStopping;stopTicks=3;return true;
}
bool Radio::canFinishDownload()const{return mode==Mode::Downloading && downloader.completed()>0;}
bool Radio::retryDownload(uint32_t now){return mode==Mode::Downloading && downloader.retry(now);}
bool Radio::idleReady()const{return true;}
void Radio::downloadMac(uint8_t out[6])const{std::memset(out,0,6);}
bool Radio::hostMode(const char*,bool guestRoom,uint32_t){peers[0].radio=this;guestHost=guestRoom;mode=Mode::Hosting;return true;}
bool Radio::scan(bool downloadOnly,uint32_t) {
    if(scanFailures){--scanFailures;mode=Mode::Error;std::strcpy(error,"Fixture scan setup failure");return false;}
    mode=Mode::Scanning;guestRoom_=downloadOnly;roomCount=peers[0].radio && peers[0].radio->mode==Mode::Hosting && (!downloadOnly || guestHost)?1:0;rooms[0]=Room{};rooms[0].ap.nintendo.game_id=guestHost?GUEST_GAME_ID:LOCAL_GAME_ID;std::strcpy(rooms[0].name,"TestHost");return true;
}
bool Radio::connect(int index,uint32_t) {
    if(index!=0 || !roomCount)return false;
    if(connectionFailures){--connectionFailures;mode=Mode::Error;std::strcpy(error,"Fixture association failure");return true;}
    for(int i=1;i<MAX_PLAYERS;++i)if(!peers[i].radio){peers[i].radio=this;offsets[i]=changedAtNow_-now;mode=Mode::Connected;return true;}
    return false;
}
void Radio::tick(uint32_t now){
    changedAtNow_=now;
#ifndef GARTIC_GUEST
    if(wiiActive_){wii.tick(now);wii.queued(now);if(wii.stage==WiiMiiReceiver::Stage::Error){mode=Mode::Error;std::snprintf(error,sizeof(error),"%s",wii.error);}return;}
#endif
    if(mode==Mode::DownloadStopping && !--stopTicks){mode=Mode::Off;}
    if(mode==Mode::Scanning){roomCount=peers[0].radio && peers[0].radio->mode==Mode::Hosting && (!guestRoom_ || guestHost)?1:0;rooms[0].ap.nintendo.game_id=guestHost?GUEST_GAME_ID:LOCAL_GAME_ID;}
}
void Radio::poll(Session& s,uint32_t){int i=endpoint(this);if(i>=0)peers[i].session=&s;}
void Radio::stop(){
    linkSignal=0;std::memset(clientSignals,0,sizeof(clientSignals));
    int i=endpoint(this);if(i>=0)peers[i]=Peer{};downloader.cancel();mode=Mode::Off;
#ifndef GARTIC_GUEST
    wiiActive_=false;wii=WiiMiiReceiver{};
#endif
}
uint16_t Radio::mask() const {uint16_t mask=1;for(int i=1;i<MAX_PLAYERS;++i)if(peers[i].radio)mask|=uint16_t(1u<<i);return mask;}
void Radio::allowJoining(bool){}
bool Radio::send(void* context,int peer,const uint8_t* data,size_t size) {
    int from=endpoint(static_cast<Radio*>(context)),to=from?0:peer;
    if(from<0 || to<0 || to>=MAX_PLAYERS || !peers[to].radio)return false;
    if(data[5]==1)largest=std::max(largest,size_t(read32(data+20)));
    packets.push_back(Packet{to,from,now+1,std::vector<uint8_t>(data,data+size)});return true;
}
}

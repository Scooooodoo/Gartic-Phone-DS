#include "radio.hpp"
#ifndef GARTIC_GUEST
#include <cstdio>
namespace gp {
namespace {
uint32_t little(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
bool miiBeacon(const Wifi_AccessPoint& ap){
    const auto& n=ap.nintendo;const auto* v=n.vendor;
    return (ap.flags&WFLAG_APDATA_NINTENDO_TAG) && n.vendor_size>=44 &&
        v[0]==0 && v[1]==9 && v[2]==0xbf && v[3]==0 &&
        v[8]==1 && v[9]==0 && (little(v+12)==0x412 || n.game_id==0x412) &&
        v[18]==20 && (v[19]&3)<=1 && ap.channel>=1 && ap.channel<=14;
}
}
bool Radio::startWii(const char* name,uint32_t now){
    stop();if(!initialize())return false;
    // INIT_ONLY leaves a fresh radio disabled. stop() ran before initialization,
    // so explicitly request idle before waiting for the idle acknowledgment.
    Wifi_IdleMode();
    wiiActive_=true;wiiInfo=WiiDiagnostics{};wiiRevision_=0;wiiLastSent_=now;
    std::snprintf(name_,sizeof(name_),"%s",name);
    Wifi_MultiplayerFromHostSetPacketHandler(fromHost);
    mode=Mode::WiiIdleWait;changedAt_=now;return true;
}
bool Radio::connectWii(int index,uint32_t now){
    if(!wiiActive_ || mode!=Mode::WiiScanning || index<0 || index>=roomCount)return false;
    auto ap=rooms[index].ap;
    if(!miiBeacon(ap))return false;
    wiiInfo.channel=ap.channel;wiiInfo.beaconType=ap.nintendo.vendor[19];
    // The driver constructs the native SSID after matching the latest beacon.
    // Wifi_ConnectOpenAP() discards a caller-supplied SSID in that rescan.
    if(Wifi_ConnectNintendoAP(&ap)<0){std::strcpy(error,"Could not connect to the Wii. Retry.");mode=Mode::Error;return false;}
    mode=Mode::WiiConnecting;changedAt_=now;return true;
}
void Radio::tickWii(uint32_t now){
    if(mode==Mode::WiiIdleWait && Wifi_DownloadPlayIdleReady()){
        Wifi_MultiplayerDownloadReceiverMode(false);
        if(Wifi_MultiplayerClientMode(32)<0){std::strcpy(error,"Wii wireless setup failed.");mode=Mode::Error;return;}
        mode=Mode::WiiScanStarting;changedAt_=now;
    }
    if(mode==Mode::WiiScanStarting && Wifi_LibraryModeReady()){
        Wifi_ScanMode();mode=Mode::WiiScanning;lastScan_=now-500;
    }
    if(mode==Mode::WiiScanning && now-lastScan_>=500){
        lastScan_=now;roomCount=0;wiiInfo.beacons=0;
        int n=Wifi_GetNumAP();
        for(int i=0;i<n;++i){
            Wifi_AccessPoint ap{};if(Wifi_GetAPData(i,&ap)<0 || !(ap.flags&WFLAG_APDATA_NINTENDO_TAG))continue;
            ++wiiInfo.beacons;wiiInfo.vendorSize=ap.nintendo.vendor_size;wiiInfo.lastGame=little(ap.nintendo.vendor+12);
            wiiInfo.beaconType=ap.nintendo.vendor[19];wiiInfo.channel=ap.channel;
            if(!miiBeacon(ap) || roomCount>=12)continue;
            auto& room=rooms[roomCount++];room=Room{};room.ap=ap;
            unsigned used=0;for(;used<10;++used){unsigned c=unsigned(ap.nintendo.vendor[24+used*2])|(unsigned(ap.nintendo.vendor[25+used*2])<<8);if(!c)break;room.name[used]=c>=32&&c<=126?char(c):'?';}
            room.name[used]=0;if(!used)std::strcpy(room.name,"Wii");
        }
    }
    if(mode==Mode::WiiConnecting || mode==Mode::WiiConnected){
        wiiInfo.association=Wifi_AssocStatus();
        wiiInfo.aid=uint8_t(Wifi_MultiplayerGetOwnAID());
        Wifi_ConnectionInfo info{};Wifi_GetConnectionInfo(&info);
        // ARM7 samples the actual parent game packets, not scan beacons.
        wiiInfo.signalLevel=wiiInfo.association==ASSOCSTATUS_ASSOCIATED?info.signal_level:0;
        wiiInfo.driverMode=info.mode;wiiInfo.authLevel=info.auth_level;wiiInfo.retries=info.retries;wiiInfo.ssidSize=info.ssid_len;
        wiiInfo.joinGame=little(info.ssid);wiiInfo.joinStream=uint16_t(info.ssid[4]|unsigned(info.ssid[5])<<8);
        if(mode==Mode::WiiConnecting && wiiInfo.association==ASSOCSTATUS_ASSOCIATED){
            uint16_t name[10]{};size_t n=std::strlen(name_);for(size_t i=0;i<n && i<10;++i)name[i]=uint8_t(name_[i]);
            wii.begin(name,n,now);mode=Mode::WiiConnected;wiiRevision_=0;wiiLastSent_=now-250;
        }else if(wiiInfo.association==ASSOCSTATUS_CANNOTCONNECT ||
                 (mode==Mode::WiiConnected && wiiInfo.association!=ASSOCSTATUS_ASSOCIATED) ||
                 (mode==Mode::WiiConnecting && now-changedAt_>20000)){
            if(mode==Mode::WiiConnected &&
               (wii.stage==WiiMiiReceiver::Stage::Complete || wii.disconnected())){
                if(wii.stage==WiiMiiReceiver::Stage::Error){std::snprintf(error,sizeof(error),"%s",wii.error);mode=Mode::Error;}
                return;
            }
            std::snprintf(error,sizeof(error),"Wii connection failed (auth %u, retry %u).",wiiInfo.authLevel,wiiInfo.retries);mode=Mode::Error;return;
        }
    }
    if(mode==Mode::WiiConnected){
        wii.tick(now);
        if(wii.stage==WiiMiiReceiver::Stage::Error){
            if(wii.lastCommand==0xe0)Wifi_IdleMode();
            std::snprintf(error,sizeof(error),"%s",wii.error);mode=Mode::Error;return;
        }
        if(wii.stage==WiiMiiReceiver::Stage::Complete)return;
        if(wiiRevision_!=wii.revision || now-wiiLastSent_>=250){
            alignas(4) uint8_t data[26];size_t size=wii.reply(data,sizeof(data));
            if(size && Wifi_MultiplayerClientReplyTxFrameNative(data,size)>=0){
                ++wiiInfo.sent;wiiRevision_=wii.revision;wiiLastSent_=now;wii.queued(now);
            }else ++wiiInfo.txFailures;
        }
    }
    if((mode==Mode::WiiIdleWait || mode==Mode::WiiScanStarting) && now-changedAt_>10000){
        std::strcpy(error,"Wii wireless setup timed out. Please retry.");mode=Mode::Error;
    }
}
void Radio::receiveWii(Wifi_MPPacketType type,int base,int length){
    if(mode!=Mode::WiiConnected || (type!=WIFI_MPTYPE_CMD && type!=WIFI_MPTYPE_DATA) || length<=0)return;
    if(length>1024){++wii.rejected;return;}
    alignas(4) uint8_t data[1024];Wifi_RxRawReadPacket(base,unsigned(length),data);
    wii.input(data,unsigned(length),Wifi_MultiplayerGetOwnAID(),changedAtNow_);
}
}
#endif

#pragma once
#include "session.hpp"
#include "download_broadcast.hpp"
#include <nds.h>
#include <dswifi9.h>
#ifndef GARTIC_GUEST
#include "wii_mii.hpp"
#endif

namespace gp {
class Radio {
public:
    enum class Mode { Off, HostStarting, Hosting, ScanStarting, Scanning, Connecting, Connected, DownloadStarting, Downloading, DownloadStopping, DownloadBetween, Error, WiiIdleWait, WiiScanStarting, WiiScanning, WiiConnecting, WiiConnected, HostIdleWait, ScanIdleWait };
    struct Room { Wifi_AccessPoint ap; char name[NAME_LIMIT + 1]{}; };
    Mode mode = Mode::Off;
    Room rooms[12]{};
    int roomCount = 0;
    char error[81]{};
    volatile uint32_t dropped = 0;
    uint32_t downloadSent=0,downloadReplies=0,downloadBadReplies=0;
    uint32_t downloadEmptyReplies=0,downloadBusy=0;
    uint32_t downloadPhaseAt[4]{};
    uint32_t downloadCmdStarted=0,downloadCmdCompleted=0,downloadCmdFailed=0;
    uint16_t downloadClientMask=0,downloadCmdStatus=0,downloadCmdMissing=0;
#ifdef GP_NATIVE_TRACE
    volatile uint32_t callbacks = 0, dataCallbacks = 0, receivedPackets = 0;
    uint32_t lastMagic = 0;
    int lastSend = -9;
#endif
    DownloadBroadcast downloader;
#ifndef GARTIC_GUEST
    WiiMiiReceiver wii;
    struct WiiDiagnostics {
        uint32_t beacons=0,lastGame=0,sent=0,txFailures=0;
        uint8_t beaconType=0,channel=0,vendorSize=0,aid=0;
        int association=0;
        uint8_t driverMode=0,authLevel=0,retries=0,ssidSize=0;
        uint32_t joinGame=0;
        uint16_t joinStream=0;
        uint8_t signalLevel=0;
    } wiiInfo;
    bool startWii(const char* name,uint32_t now);
    bool connectWii(int index,uint32_t now);
#endif
    bool startDownload(const char* name,uint32_t now,uint32_t nonce,unsigned guests=1);
    bool finishDownload();
    bool retryDownload(uint32_t now);
    bool canFinishDownload() const;
    bool idleReady() const;
    bool downloadRetrying() const { return downloadRestart_; }
    bool downloadStopped() const { return mode==Mode::Off; }
    void downloadMac(uint8_t out[6]) const;
    void bindGuest(const GuestBoot& boot) { guestBoot_=boot; }
    bool hostMode(const char* name, bool guestRoom, uint32_t now);
    bool scan(bool guestRoom, uint32_t now);
    bool connect(int index, uint32_t now);
    void tick(uint32_t now);
    void poll(Session& session, uint32_t now);
    void stop();
    uint16_t mask() const;
    // Host RX levels are diagnostics; lobby indicators use Session guest reports.
    uint8_t linkSignal=0,clientSignals[ENDPOINTS]{};
    unsigned signalLevel()const{return mode==Mode::Connected?linkSignal:0;}
    unsigned clientSignalLevel(int aid)const{return mode==Mode::Hosting && aid>0 && aid<ENDPOINTS?clientSignals[aid]:0;}
    void allowJoining(bool allow);
    static bool send(void* context, int peer, const uint8_t* data, size_t size);
private:
    struct Incoming { alignas(4) uint8_t data[PACKET_BYTES]; uint16_t size; uint8_t peer; } incoming_[64]{};
    volatile unsigned head_ = 0, tail_ = 0;
    bool initialized_ = false, guestRoom_ = false;
#ifndef GARTIC_GUEST
    bool wiiActive_=false;
    uint32_t wiiRevision_=0,wiiLastSent_=0;
    void tickWii(uint32_t now);
    void receiveWii(Wifi_MPPacketType type,int base,int length);
#endif
    uint32_t changedAt_ = 0, lastScan_ = 0;
    uint32_t offAt_=0;
    DownloadPayload downloadPayload_;
    GuestBoot guestBoot_{};
    uint16_t downloadStream_=1;
    uint32_t lastBeacon_=0, changedAtNow_=0;
    uint8_t beaconSnippet_=0;
    uint32_t downloadCmdBaseline_[3]{};
    uint32_t downloadLastRetries_=0,downloadLastFailures_=0;
    bool downloadRestart_=false;
    unsigned downloadTarget_=0;
    static bool sendDownload(void*,const uint8_t*,size_t,uint16_t,bool);
    bool observeDownloadReceiver(int aid);
    char name_[NAME_LIMIT + 1]{};
    bool initialize();
    void enqueue(int peer, int base, int length);
    static void fromHost(Wifi_MPPacketType type, int base, int length);
    static void fromClient(Wifi_MPPacketType type, int aid, int base, int length);
    static Radio* instance_;
    static void signalUpdate(uint32_t value,void* context);
};
} // namespace gp

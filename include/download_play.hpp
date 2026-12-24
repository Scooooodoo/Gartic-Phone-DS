#pragma once
#include "core.hpp"
#include "clock.hpp"
#include <cstddef>
#include <cstdint>
namespace gp {
constexpr uint32_t DOWNLOAD_BUILD = 0x00080c00;
constexpr unsigned DOWNLOAD_SEND_INTERVAL_MS=2;
constexpr unsigned DOWNLOAD_BOOT_SEND_INTERVAL_MS=4;
constexpr size_t DOWNLOAD_LIMIT = 1400*1024, WMB_BLOCK = 490;
// WMB command budget excludes the port header and recipient footer. It includes
// opcode(1), reserved(2), block number(2) and packet sequence(1).
constexpr size_t WMB_DATA_OVERHEAD = 6, WMB_CMD_BYTES = WMB_BLOCK + WMB_DATA_OVERHEAD;
struct DownloadPackage {
    const uint8_t *bootstrap=nullptr, *menu=nullptr, *guest=nullptr, *icon=nullptr;
    uint32_t bootSize=0, menuSize=0, guestSize=0;
    bool parse(const uint8_t* data,size_t size);
    bool codeBlock(unsigned index,uint8_t out[WMB_BLOCK]) const;
    unsigned codeBlocks() const;
};
struct GuestBoot {
    uint32_t nonce=0, build=0;
    uint8_t mac[6]{},channel=1;
    bool valid=false;
};
GuestBoot decodeGuestBoot(const uint8_t* record);
bool patchGuestBoot(uint8_t* guest,size_t length,const uint8_t mac[6],uint32_t nonce);
// Keep the bundled startup/menu/icon immutable. Only the guest needs a RAM
// copy for the host-specific boot record, and that copy is freed before play.
class DownloadPayload {
public:
    enum class Result { Ready, Missing, Invalid, OutOfMemory };
    DownloadPayload() = default;
    ~DownloadPayload() { reset(); }
    DownloadPayload(const DownloadPayload&) = delete;
    DownloadPayload& operator=(const DownloadPayload&) = delete;
    Result load(const uint8_t* data,size_t size);
    bool bind(const uint8_t mac[6],uint32_t nonce);
    void reset();
    const DownloadPackage& package() const { return package_; }
private:
    DownloadPackage package_{};
    uint8_t* guest_=nullptr;
};
// Select one physical receiver across its signed-program reconnect. AIDs are
// reused between downloads, so count distinct hardware MACs.
class DownloadBatch {
public:
    bool begin(unsigned guests);
    void reset();
    bool observe(const uint8_t mac[6]);
    bool complete();
    void retry();
    unsigned target() const { return target_; }
    unsigned completed() const { return completed_; }
    bool full() const { return target_ && completed_>=target_; }
    bool active() const { return active_; }
private:
    uint8_t target_=0,completed_=0;
    uint8_t delivered_[MAX_PLAYERS-1][6]{},receiver_[6]{};
    bool active_=false;
};
class DownloadSender {
public:
    enum class State { Off, Waiting, Name, Signature, SignatureWait, BootData, BootFinish,
        MenuWait, MenuLength, MenuData, Selection, GuestLength, GuestData, GuestFinish, Delivered, Error };
    using Send = bool(*)(void*,const uint8_t*,size_t);
    State state=State::Off;
    char error[81]{};
    uint8_t endpoint=0;
    unsigned rejected=0,replies=0;
    uint8_t lastReplyCode=0,lastReplyPort=0;
    uint8_t lastReplyFlags=0,lastReplySize=0;
    uint16_t lastSentBlock=0,lastRequestedBlock=0;
    void begin(const DownloadPackage& package,uint32_t now,void* context,Send send);
    void tick(uint32_t now,uint16_t clients);
    void input(int peer,const uint8_t* data,size_t size,uint32_t now);
    void cancel();
    void fail(const char* message);
    void beacon(uint8_t vendor[136],const char* name,uint16_t stream,uint8_t snippet) const;
    int progress() const;
    bool delivered() const { return state==State::Delivered; }
    unsigned nameParts() const { unsigned n=0;for(unsigned bits=nameMask_;bits;bits>>=1)n+=bits&1;return n; }
    bool fullNameRequest() const { return fullNameRequest_; }
    bool stationReceiver() const { return station_; }
    unsigned bootstrapBlocks() const { return package_.codeBlocks(); }
    unsigned stationBytes() const { return position_; }
    unsigned stationSize() const {
        State s=transferState();
        return s>=State::MenuWait && s<=State::Selection?package_.menuSize:package_.guestSize;
    }
    unsigned idleRepliesRemaining() const { return idleReplies_; }
    State transferState() const { return state==State::Error?failedAt_:state; }
    const char* stageLabel() const;
    const char* label() const;
private:
    friend class DownloadBroadcast;
    DownloadPackage package_{};
    Send send_=nullptr;void* context_=nullptr;
    uint32_t now_=0,changed_=0,received_=0,lastSend_=0,readyAt_=0,progressAt_=0;
    uint32_t position_=0;
    uint16_t block_=0,sequence_=0;
    uint8_t nameMask_=0,packetSequence_=0;
    unsigned acknowledged_=0,repeat_=0,idleReplies_=0;
    char receiverName_[10]{};
    bool waitDisconnect_=false,station_=false,replyArmed_=false,guestTerminatorQueued_=false,bootFinalQueued_=false;
    bool fullNameRequest_=false;
    bool signatureQueued_=false,sizeQueued_=false;
    State failedAt_=State::Off;
    void enter(State s);
    size_t packet(uint8_t out[512]);
    bool waitingReply() const;
    void advance(uint32_t now,uint16_t clients);
    bool canSend() const;
    void queued(size_t size,uint16_t clients);
};
}

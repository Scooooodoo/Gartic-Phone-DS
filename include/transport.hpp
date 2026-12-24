#pragma once
#include "core.hpp"

namespace gp {
// Leave room for the IEEE header, client AID and FCS in a 256-byte MP slot.
constexpr int HEADER_BYTES = 32, CHUNK_BYTES = 160, PACKET_BYTES = HEADER_BYTES + CHUNK_BYTES;
constexpr int OBJECT_BYTES = IMAGE_BYTES + 32, CHUNKS = (OBJECT_BYTES + CHUNK_BYTES - 1) / CHUNK_BYTES;
constexpr int ENDPOINTS = 16;
constexpr uint8_t PROTOCOL_VERSION = 10;
using SendPacket = bool (*)(void*, int, const uint8_t*, size_t);
using ReceiveObject = void (*)(void*, int, const uint8_t*, size_t);

class Transport {
public:
    Transport()=default;
    ~Transport();
    Transport(const Transport&)=delete;
    Transport& operator=(const Transport&)=delete;
    void reset();
    void setCallbacks(void* context, SendPacket send, ReceiveObject receive);
    void setSession(uint32_t id) { session_ = id; }
    void setPeerSession(int peer,uint32_t id){if(peer>=0 && peer<ENDPOINTS)peers_[peer].session=id;}
    uint32_t session() const { return session_; }
    bool queue(int peer, const uint8_t* data, size_t size, uint32_t now);
    void input(int peer, const uint8_t* data, size_t size, uint32_t now);
    static bool initialObject(const uint8_t* packet,size_t size,const uint8_t*& body,size_t& length);
    void tick(uint32_t now);
    void setPacketBudget(int budget) { packetBudget_=budget<1?1:budget>4?4:budget; }
    bool busy(int peer) const;
    void cancel(int peer);
    void forget(int peer);
    bool timedOut(int peer, uint32_t now) const;
    uint32_t lastSeen(int peer) const;
    uint32_t receivedSession(int peer) const;
    bool memoryFailed()const{return memoryFailed_;}
    int progress(int peer) const;
    int receiveProgress(int peer) const;
    uint32_t retransmissions = 0, rejected = 0;
private:
    struct Tx {
        uint8_t* data=nullptr;
        uint8_t ack[(CHUNKS + 7) / 8]{};
        uint32_t sentAt[CHUNKS]{};
        uint32_t session = 0, crc = 0, length = 0, progressAt = 0;
        uint16_t id = 0, count = 0;
        bool active = false;
    };
    struct Rx {
        uint8_t* data=nullptr;
        uint8_t got[(CHUNKS + 7) / 8]{}, ackPending[(CHUNKS + 7) / 8]{};
        uint32_t session = 0, crc = 0, length = 0;
        uint16_t id = 0, count = 0;
        bool valid = false, delivered = false, completePending = false, resetPending = false;
    };
    struct Peer { Tx tx; Rx rx; uint16_t nextId = 0; uint32_t seen = 0,session=0; } peers_[ENDPOINTS]{};
    void* context_ = nullptr;
    SendPacket send_ = nullptr;
    ReceiveObject receive_ = nullptr;
    uint32_t session_ = 0;
    int cursor_ = 0;
    int packetBudget_=4;
    bool memoryFailed_=false;
    bool emit(int peer, uint8_t type, uint32_t session, uint16_t id, uint16_t fragment,
              uint16_t count, uint32_t length, uint32_t crc, const uint8_t* body, size_t size);
    bool service(int peer, uint32_t now);
};
} // namespace gp

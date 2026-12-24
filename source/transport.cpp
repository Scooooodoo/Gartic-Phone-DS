#include "transport.hpp"
#include <algorithm>
#include <new>

namespace gp {
namespace {
constexpr uint32_t MAGIC = 0x53445047;
constexpr uint8_t DATA = 1, ACK = 2, COMPLETE = 3, RESET = 4;
bool has(const uint8_t* bits, int i) { return (bits[i / 8] >> (i % 8)) & 1; }
void put(uint8_t* bits, int i) { bits[i / 8] |= uint8_t(1u << (i % 8)); }
void drop(uint8_t* bits, int i) { bits[i / 8] &= uint8_t(~(1u << (i % 8))); }
bool all(const uint8_t* bits, int count) { for (int i = 0; i < count; ++i) if (!has(bits, i)) return false; return true; }
}
Transport::~Transport(){for(auto& p:peers_){delete[] p.tx.data;delete[] p.rx.data;}}
void Transport::reset() {
    for (auto& p : peers_) {delete[] p.tx.data;delete[] p.rx.data;p=Peer{};}
    session_ = 0; retransmissions = rejected = 0; cursor_ = 0;
    memoryFailed_=false;
}
void Transport::setCallbacks(void* context, SendPacket send, ReceiveObject receive) { context_ = context; send_ = send; receive_ = receive; }
bool Transport::busy(int peer) const { return peer >= 0 && peer < ENDPOINTS && peers_[peer].tx.active; }
void Transport::cancel(int peer) { if (peer >= 0 && peer < ENDPOINTS) {auto& tx=peers_[peer].tx;tx.active=false;delete[] tx.data;tx.data=nullptr;} }
void Transport::forget(int peer) {
    if (peer < 0 || peer >= ENDPOINTS) return;
    Peer& p = peers_[peer];auto next=p.nextId;delete[] p.tx.data;delete[] p.rx.data;p=Peer{};p.nextId=next;
}
uint32_t Transport::lastSeen(int peer) const { return peer >= 0 && peer < ENDPOINTS ? peers_[peer].seen : 0; }
uint32_t Transport::receivedSession(int peer) const { return peer >= 0 && peer < ENDPOINTS ? peers_[peer].rx.session : 0; }
bool Transport::timedOut(int peer, uint32_t now) const { return busy(peer) && now - peers_[peer].tx.progressAt > 25000; }
int Transport::progress(int peer) const {
    if (!busy(peer)) return 100;
    const Tx& tx = peers_[peer].tx; int n = 0;
    for (int i = 0; i < tx.count; ++i) n += has(tx.ack, i);
    return n * 100 / tx.count;
}
int Transport::receiveProgress(int peer) const {
    if (peer < 0 || peer >= ENDPOINTS) return 0;
    const Rx& rx = peers_[peer].rx;
    if (!rx.valid || rx.delivered || !rx.count) return 0;
    int n = 0; for (int i = 0; i < rx.count; ++i) n += has(rx.got, i);
    return n * 100 / rx.count;
}
bool Transport::queue(int peer, const uint8_t* data, size_t size, uint32_t now) {
    if (peer < 0 || peer >= ENDPOINTS || !data || !size || size > OBJECT_BYTES || busy(peer)) return false;
    Peer& p = peers_[peer]; Tx& tx = p.tx;
    delete[] tx.data;tx.data=new(std::nothrow) uint8_t[size];
    if(!tx.data){memoryFailed_=true;return false;}
    std::memcpy(tx.data, data, size); std::memset(tx.ack, 0, sizeof(tx.ack)); std::memset(tx.sentAt, 0, sizeof(tx.sentAt));
    tx.id = ++p.nextId; if (!tx.id) tx.id = ++p.nextId;
    tx.session = p.session?p.session:session_; tx.crc = crc32(data, size); tx.length = uint32_t(size);
    tx.count = uint16_t((size + CHUNK_BYTES - 1) / CHUNK_BYTES); tx.progressAt = now; tx.active = true;
    return true;
}
bool Transport::emit(int peer, uint8_t type, uint32_t session, uint16_t id, uint16_t fragment,
                     uint16_t count, uint32_t length, uint32_t crc, const uint8_t* body, size_t size) {
    alignas(4) uint8_t packet[PACKET_BYTES]{};
    write32(packet, MAGIC); packet[4] = PROTOCOL_VERSION; packet[5] = type; write32(packet + 8, session);
    write16(packet + 12, id); write16(packet + 14, fragment); write16(packet + 16, count);
    write16(packet + 18, uint16_t(size)); write32(packet + 20, length); write32(packet + 24, crc);
    if (size) std::memcpy(packet + HEADER_BYTES, body, size);
    write32(packet + 28, crc32(packet, HEADER_BYTES + size));
    return send_ && send_(context_, peer, packet, HEADER_BYTES + size);
}
bool Transport::initialObject(const uint8_t* packet,size_t size,const uint8_t*& body,size_t& length){
    if(!packet || size<HEADER_BYTES || size>PACKET_BYTES || read32(packet)!=MAGIC || packet[4]!=PROTOCOL_VERSION ||
       packet[5]!=DATA || read32(packet+8) || !read16(packet+12) || read16(packet+14) || read16(packet+16)!=1)return false;
    length=read16(packet+18);
    if(!length || length>CHUNK_BYTES || size!=HEADER_BYTES+length || read32(packet+20)!=length)return false;
    uint8_t checked[PACKET_BYTES];std::memcpy(checked,packet,size);std::memset(checked+28,0,4);
    if(crc32(checked,size)!=read32(packet+28) || crc32(packet+HEADER_BYTES,length)!=read32(packet+24))return false;
    body=packet+HEADER_BYTES;return true;
}
void Transport::input(int peer, const uint8_t* packet, size_t size, uint32_t now) {
    if (peer < 0 || peer >= ENDPOINTS || !packet || size < HEADER_BYTES || size > PACKET_BYTES || read32(packet) != MAGIC || packet[4] != PROTOCOL_VERSION) { ++rejected; return; }
    // Reject damage before acknowledging a fragment, including damage to ACKs.
    uint8_t checked[PACKET_BYTES];
    std::memcpy(checked, packet, size); std::memset(checked + 28, 0, 4);
    if (crc32(checked, size) != read32(packet + 28)) { ++rejected; return; }
    const uint8_t type = packet[5]; const uint32_t session = read32(packet + 8), length = read32(packet + 20), crc = read32(packet + 24);
    const uint16_t id = read16(packet + 12), fragment = read16(packet + 14), count = read16(packet + 16), bytes = read16(packet + 18);
    if (size != size_t(HEADER_BYTES + bytes) || !id || !length || length > OBJECT_BYTES || count != (length + CHUNK_BYTES - 1) / CHUNK_BYTES) { ++rejected; return; }
    Peer& p = peers_[peer]; Tx& tx = p.tx; Rx& rx = p.rx;
    if (type == ACK || type == COMPLETE || type == RESET) {
        if (bytes || !tx.active || tx.id != id || tx.session != session || tx.crc != crc || tx.length != length || tx.count != count) { ++rejected; return; }
        p.seen = now;
        if (type == ACK && fragment < count) { if (!has(tx.ack, fragment)) tx.progressAt = now; put(tx.ack, fragment); }
        else if (type == COMPLETE && fragment == 0xFFFF) { tx.active = false; tx.progressAt = now;delete[] tx.data;tx.data=nullptr; }
        else if (type == RESET && fragment == 0xFFFF) { std::memset(tx.ack, 0, sizeof(tx.ack)); std::memset(tx.sentAt, 0, sizeof(tx.sentAt)); tx.progressAt = now; }
        else ++rejected;
        return;
    }
    if (type != DATA || fragment >= count || bytes != std::min(uint32_t(CHUNK_BYTES), length - uint32_t(fragment) * CHUNK_BYTES)) { ++rejected; return; }
    // A client initially accepts the session assigned by its associated host.
    // Session zero is only allowed for the first HELLO while a peer is new.
    const uint32_t expectedSession=p.session?p.session:session_;
    if (expectedSession && session != expectedSession && !(session == 0 && (!rx.valid || rx.session == 0))) { ++rejected; return; }
    p.seen = now;
    if (!rx.valid || rx.id != id || rx.session != session) {
        if (rx.valid && rx.session == session && int16_t(id - rx.id) <= 0) { ++rejected; return; }
        delete[] rx.data;rx.data=new(std::nothrow) uint8_t[length];
        if(!rx.data){rx.valid=false;memoryFailed_=true;return;}
        rx.id = id; rx.session = session; rx.count = count; rx.length = length; rx.crc = crc;
        std::memset(rx.got, 0, sizeof(rx.got)); std::memset(rx.ackPending, 0, sizeof(rx.ackPending));
        rx.valid = true; rx.delivered = rx.completePending = rx.resetPending = false;
    }
    if (rx.count != count || rx.length != length || rx.crc != crc) { ++rejected; return; }
    if (rx.delivered) { rx.completePending = true; return; }
    put(rx.ackPending, fragment);
    if (!has(rx.got, fragment)) { std::memcpy(rx.data + fragment * CHUNK_BYTES, packet + HEADER_BYTES, bytes); put(rx.got, fragment); }
    if (!all(rx.got, count)) return;
    if (crc32(rx.data, rx.length) != rx.crc) {
        std::memset(rx.got, 0, sizeof(rx.got)); std::memset(rx.ackPending, 0, sizeof(rx.ackPending)); rx.resetPending = true; return;
    }
    rx.delivered = true; rx.completePending = true;
    // COMPLETE acknowledges the whole object. Trailing per-fragment ACKs
    // waste radio slots and arrive after the sender has closed the transfer.
    std::memset(rx.ackPending,0,sizeof(rx.ackPending));
    if (receive_) receive_(context_, peer, rx.data, rx.length);
    delete[] rx.data;rx.data=nullptr;
}
bool Transport::service(int peer, uint32_t now) {
    Peer& p = peers_[peer]; Rx& rx = p.rx; Tx& tx = p.tx;
    if (rx.valid && rx.resetPending) {
        if (emit(peer, RESET, rx.session, rx.id, 0xFFFF, rx.count, rx.length, rx.crc, nullptr, 0)) { rx.resetPending = false; return true; }
        return false;
    }
    if (rx.valid && rx.completePending) {
        if (emit(peer, COMPLETE, rx.session, rx.id, 0xFFFF, rx.count, rx.length, rx.crc, nullptr, 0)) { rx.completePending = false; return true; }
        return false;
    }
    if (rx.valid) for (int i = 0; i < rx.count; ++i) if (has(rx.ackPending, i)) {
        if (emit(peer, ACK, rx.session, rx.id, uint16_t(i), rx.count, rx.length, rx.crc, nullptr, 0)) { drop(rx.ackPending, i); return true; }
        return false;
    }
    if (!tx.active) return false;
    int first = 0; while (first < tx.count && has(tx.ack, first)) ++first;
    if (first == tx.count) first = tx.count - 1; // Re-request a lost final COMPLETE.
    for (int i = first; i < tx.count && i < first + 4; ++i) {
        bool finalProbe = all(tx.ack, tx.count) && i == tx.count - 1;
        if (has(tx.ack, i) && !finalProbe) continue;
        if (tx.sentAt[i] && now - tx.sentAt[i] < 250) continue;
        size_t size = std::min(uint32_t(CHUNK_BYTES), tx.length - uint32_t(i) * CHUNK_BYTES);
        if (emit(peer, DATA, tx.session, tx.id, uint16_t(i), tx.count, tx.length, tx.crc, tx.data + i * CHUNK_BYTES, size)) {
            if (tx.sentAt[i]) ++retransmissions;
            tx.sentAt[i] = now ? now : 1; return true;
        }
        return false;
    }
    return false;
}
void Transport::tick(uint32_t now) {
    int sent = 0, searched = 0;
    while (sent < packetBudget_ && searched < ENDPOINTS * 4) {
        int peer = cursor_; cursor_ = (cursor_ + 1) % ENDPOINTS; ++searched;
        if (service(peer, now)) ++sent;
    }
}
} // namespace gp

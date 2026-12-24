#include "session.hpp"
#include "download_play.hpp"
#include "session_messages.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace gp {
namespace {
using namespace sessionwire;
void copyName(char* out, const char* in) {
    std::memset(out, 0, NAME_LIMIT + 1);
    int n = 0; if (in) for (; in[n] && n < NAME_LIMIT; ++n) out[n] = in[n] >= 32 && in[n] <= 126 ? in[n] : '?';
    out[n] = 0; if (!n) std::strcpy(out, "Player");
}
bool everyone(const bool* flags, int count) { for (int i = 0; i < count; ++i) if (!flags[i]) return false; return true; }
}
Session::~Session() { if(archive_){archive_->release();}delete chat_; }
void Session::attach(void* context, SendPacket sender) {
    senderContext_ = context; sender_ = sender;
    transport.setCallbacks(this, sendThunk, receiveThunk);
}
bool Session::sendThunk(void* context, int peer, const uint8_t* data, size_t size) {
    Session* self = static_cast<Session*>(context);
    return self->sender_ && self->sender_(self->senderContext_, peer, data, size);
}
void Session::resetMembers() {
    if(archive_){archive_->release();}archive_=nullptr;resetModes();
    delete chat_;chat_=nullptr;chatFailed_=reactionFailed_=false;std::memset(peerChatIdentity_,0,sizeof(peerChatIdentity_));
    for (auto& p : players) p = Player{};
    std::memset(photoHave_,0,sizeof(photoHave_));std::memset(photoRequested_,0,sizeof(photoRequested_));
    std::memset(photoAcknowledged_,0,sizeof(photoAcknowledged_));std::memset(photoSentAt_,0,sizeof(photoSentAt_));
    for(auto& sending:photoSending_)sending=-1;
    photoAckPending_=0;photoUploadPending_=false;
    if(!localPhotoId_){localPhoto_=presetPhoto(0);localPhotoId_=photoHash(localPhoto_);}
    std::memset(sentLobby_, 0, sizeof(sentLobby_)); std::memset(missingSince_, 0, sizeof(missingSince_));
    localSignal_=0;lastReportedSignal_=255;lastSignalReport_=0;
    std::memset(assigned_, 0, sizeof(assigned_)); std::memset(acknowledged_, 0, sizeof(acknowledged_));
    std::memset(commitPending_, 0, sizeof(commitPending_)); std::memset(acceptPending_, 0, sizeof(acceptPending_));
    count = stage = chain = submittedMask = 0; match = 0; error[0] = 0;
    readyDirty_ = taskReadyPending_ = revealReadyPending_ = false;
    cacheReadyPending_ = displayNeedsAck_ = roundStarted_ = roundTimed_ = false;
    leavePending_ = false;
    std::memset(cacheStarted_, 0, sizeof(cacheStarted_)); std::memset(cacheInFlight_, 0, sizeof(cacheInFlight_));
    std::memset(cacheNext_, 0, sizeof(cacheNext_)); cachedEntries_ = 0;
    std::memset(lastStatus_,0,sizeof(lastStatus_)); std::memset(lastHostHeartbeat_,0,sizeof(lastHostHeartbeat_));
    for(auto& reply:clockReplies_)reply=ClockReply{};
    requiredDownloadNonce_=downloadNonce_=0;
    clientConnection_=0;
    std::memset(peerConnection_,0,sizeof(peerConnection_));std::memset(retiredConnection_,0,sizeof(retiredConnection_));std::memset(retiredCursor_,0,sizeof(retiredCursor_));
    clock_.reset(); clockProbeId_=0; clockProbePending_=clockAckPending_=false;
    clockSent_=nextClockProbe_=0; synchronizedMask_=0;
    previous.kind = EntryKind::None; lastHeartbeat_ = 0; ++revision;
}
void Session::beginHost(uint32_t sessionId, const char* name, uint32_t now) {
    resetMembers(); host = true; slot = 0; state = State::Lobby; phase_ = Phase::Lobby;
    now_ = startedAt_ = now; lobbyRevision_ = 1; transport.reset(); transport.setSession(sessionId ? sessionId : 1);
    copyName(name_, name); players[0].active = players[0].ready = true; copyName(players[0].name, name_); players[0].photoId=localPhotoId_;photos_[0]=localPhoto_;photoHave_[0]=true;count = 1;
}
void Session::beginClient(const char* name, uint32_t now) {
    resetMembers(); host = false; slot = 255; state = State::Joining; phase_ = Phase::Lobby;
    now_ = startedAt_ = now; nextClockProbe_=nextHello_=now; transport.reset(); copyName(name_, name);
    if(!++connectionCounter_)++connectionCounter_;
    uint8_t identity[12];write32(identity,now);write32(identity+4,connectionCounter_);write32(identity+8,uint32_t(std::rand())^localPhotoId_);
    clientConnection_=crc32(identity,sizeof(identity));if(!clientConnection_)clientConnection_=connectionCounter_;
    if(!chatIdentity_)chatIdentity_=clientConnection_;
}
bool Session::acceptsHello(const uint8_t* data,size_t size)const{
    if(!data || (size!=sessionwire::HELLO_BYTES && size!=sessionwire::HELLO_BYTES+8) || data[0]!=sessionwire::Hello ||
       !read32(data+NAME_LIMIT+2) || data[NAME_LIMIT+6]>1 || !read32(data+sessionwire::HELLO_TAG))return false;
    const bool limited=data[NAME_LIMIT+6]!=0;
    if(!limited)return size==sessionwire::HELLO_BYTES;
    if(requiredDownloadNonce_)return size==sessionwire::HELLO_BYTES+8 && read32(data+sessionwire::HELLO_BYTES)==requiredDownloadNonce_ && read32(data+sessionwire::HELLO_BYTES+4)==DOWNLOAD_BUILD;
    return size==sessionwire::HELLO_BYTES || (read32(data+sessionwire::HELLO_BYTES) && read32(data+sessionwire::HELLO_BYTES+4)==DOWNLOAD_BUILD);
}
void Session::receiveThunk(void* self, int peer, const uint8_t* data, size_t size) { static_cast<Session*>(self)->received(peer, data, size); }
void Session::input(int peer, const uint8_t* data, size_t size, uint32_t now) {
    now_ = now;
    if(host && peer>0 && peer<ENDPOINTS && phase_==Phase::Lobby){
        const uint8_t* hello=nullptr;size_t length=0;
        if(Transport::initialObject(data,size,hello,length) && acceptsHello(hello,length)){
            uint32_t connection=read32(hello+sessionwire::HELLO_TAG);
            for(auto retired:retiredConnection_[peer])if(connection==retired)return;
            if(connection==peerConnection_[peer]){
                if(findSlot(peer)<0 || transport.receivedSession(peer)!=0)return;
            }else{
                if(peerConnection_[peer])retiredConnection_[peer][retiredCursor_[peer]++%4]=peerConnection_[peer];
                peerConnection_[peer]=connection;transport.forget(peer);
                uint8_t binding[8];write32(binding,transport.session());write32(binding+4,connection);
                uint32_t wireSession=crc32(binding,sizeof(binding));transport.setPeerSession(peer,wireSession?wireSession:1);
                int old=findSlot(peer);if(old>=0){clearPhotoPeer(old);players[old]=Player{};changeLobby();}
                clockReplies_[peer]=ClockReply{};
                if(chat_){chat_->next[peer]=0;chat_->lastRequest[peer]=0;chat_->ackPending&=uint16_t(~(1u<<peer));
                    chat_->reactionSent[peer]=0;chat_->reactionLastRequest[peer]=0;chat_->reactionAckPending&=uint16_t(~(1u<<peer));}
            }
        }
    }
    // After Leave, delayed packets from the previous connection can arrive
    // at the now-empty endpoint. Do not let their assigned session populate
    // Transport's receive state before the new client's session-zero Hello.
    if(host && peer>0 && findSlot(peer)<0 && data && size>=HEADER_BYTES && read32(data+8)!=0)return;
    transport.input(peer, data, size, now);
}
bool Session::send(int peer, size_t size) { return transport.queue(peer, message_, size, now_); }
int Session::findSlot(int endpoint) const { for (int i = 1; i < MAX_PLAYERS; ++i) if (players[i].active && players[i].endpoint == endpoint) return i; return -1; }
void Session::changeLobby() {
    ++lobbyRevision_; count = 0; for (const auto& p : players) count += p.active;
    ++revision;
}
void Session::makeLobby(int targetSlot) {
    message_[0] = Lobby; message_[1] = uint8_t(targetSlot); write16(message_ + 2, uint16_t(lobbyRevision_));
    write16(message_ + 4, match); message_[6] = count; message_[7] = 1;
    for(int i=1;i<MAX_PLAYERS;++i)if(players[i].active && playerSynchronized(i))message_[7]|=uint8_t(1u<<i);
    write16(message_ + 8, settings.textSeconds); write16(message_ + 10, settings.drawingSeconds);
    write32(message_+12,peerConnection_[players[targetSlot].endpoint]);
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        int o = LOBBY_HEADER_BYTES + i * PLAYER_BYTES; message_[o] = players[i].active; message_[o + 1] = uint8_t(players[i].ready)|(players[i].limited?0x80:0);
        std::memcpy(message_ + o + 2, players[i].name, NAME_LIMIT + 1);
        write32(message_+o+NAME_LIMIT+3,players[i].photoId);
    }
}
bool Session::canStart() const {
    if (!host || state != State::Lobby || phase_ != Phase::Lobby || count < 2 || count > MAX_PLAYERS) return false;
    for (int i=0;i<MAX_PLAYERS;++i) if (players[i].active && (!players[i].ready || !playerSynchronized(i) || !playerPhotosReady(i))) return false;
    return true;
}
bool Session::start() {
    if(phase_==Phase::LoadMode){
        if(!host || state!=State::LoadingMode || !hasSelectedProgram())return false;
        for(int i=0;i<MAX_PLAYERS;++i)if(players[i].active && (!(modeReadyMask_&(1u<<i)) || !playerSynchronized(i) || !playerPhotosReady(i)))return false;
    }else if(!canStart())return false;
    if(!modeProgram_.matches(gameMode_,count,settings) && !buildModeProgram(gameMode_,count,settings,modeProgram_)){abort("The game mode is not available.");return false;}
    int next = 0; for (int i = 0; i < MAX_PLAYERS; ++i) if (players[i].active) {photos_[next]=photos_[i];photoHave_[next]=true;players[next++]=players[i];}
    for(int i=next;i<MAX_PLAYERS;++i)photoHave_[i]=false;
    for(auto& ack:photoAcknowledged_)ack=uint8_t((1u<<next)-1);
    for (int i = next; i < MAX_PLAYERS; ++i) players[i] = Player{};
    count = uint8_t(next); ++match; if (!match) ++match;
    ++lobbyRevision_; // Publish compacted slots and names before assigning tasks.
    if (!archive_) archive_ = new(std::nothrow) Archive;
    if (!archive_) { abort("Not enough memory to start."); return false; }
    resetArchive(); stage = 0;playbackPreference_=true; prepareStage(); return true;
}
void Session::setReady(bool ready) {
    if (host || state != State::Lobby || slot >= MAX_PLAYERS) return;
    players[slot].ready = ready; readyDirty_ = true; ++revision;
}
unsigned Session::playerSignalLevel(int player) const {
    if(!host || state==State::Offline || state==State::Error || player<=0 || player>=MAX_PLAYERS)return 0;
    const auto& p=players[player];
    return p.active && !missingSince_[player] && p.signal<=3 && now_-p.signalAt<SIGNAL_EXPIRY_MS?p.signal:0;
}
bool Session::serviceSignalClient() {
    // Use exactly the guest's displayed ARM7 reading. A report replaces the
    // idle heartbeat and never interrupts an object already being transferred.
    if(!clock_.ready() || slot>=MAX_PLAYERS || !players[slot].active)return false;
    uint32_t elapsed=now_-lastSignalReport_;
    if(lastReportedSignal_!=255 && elapsed<2000 && (localSignal_==lastReportedSignal_ || elapsed<250))return false;
    message_[0]=SignalReport;write32(message_+1,clientConnection_);
    write32(message_+5,hostTime());message_[9]=localSignal_;
    if(!send(0,10))return false;
    lastReportedSignal_=localSignal_;lastSignalReport_=lastHeartbeat_=now_;return true;
}
bool Session::setSettings(uint16_t textSeconds, uint16_t drawingSeconds) {
    if (!host || state != State::Lobby || phase_ != Phase::Lobby || !validDuration(textSeconds) || !validDuration(drawingSeconds)) return false;
    settings = RoundSettings{textSeconds, drawingSeconds}; changeLobby(); return true;
}
bool Session::setPhoto(const MiiPhoto& photo){
    if(!validPhotoPixels(photo.pixels) || (state!=State::Offline && state!=State::Joining && !(host && state==State::Lobby)))return false;
    localPhoto_=photo;localPhotoId_=photoHash(photo);
    if(host && state==State::Lobby){players[0].photoId=localPhotoId_;photos_[0]=photo;photoHave_[0]=true;for(auto& ack:photoAcknowledged_)ack&=~1u;changeLobby();}
    return true;
}
const MiiPhoto& Session::playerPhoto(int player)const{return player>=0 && player<MAX_PLAYERS && photoHave_[player]?photos_[player]:presetPhoto(0);}
bool Session::useCachedPhoto(int player){
    uint32_t id=players[player].photoId;if(!id)return false;
    if(id==localPhotoId_){photos_[player]=localPhoto_;photoHave_[player]=true;return true;}
    for(int i=0;i<MAX_PLAYERS;++i)if(i!=player && photoHave_[i] && players[i].photoId==id){photos_[player]=photos_[i];photoHave_[player]=true;return true;}
    for(unsigned i=0;i<6;++i)if(presetPhotoId(i)==id){photos_[player]=presetPhoto(i);photoHave_[player]=true;return true;}
    return false;
}
void Session::clearPhotoPeer(int player){
    photoHave_[player]=photoRequested_[player]=false;photoAcknowledged_[player]=0;photoSending_[player]=-1;photoSentAt_[player]=0;
    for(auto& ack:photoAcknowledged_)ack&=uint8_t(~(1u<<player));
}
bool Session::photosReady()const{
    for(int i=0;i<MAX_PLAYERS;++i)if(players[i].active && !photoHave_[i])return false;
    return true;
}
bool Session::playerPhotosReady(int player)const{
    if(player<0 || player>=MAX_PLAYERS || !players[player].active || !photosReady())return false;
    if(!host || player==0)return true;
    for(int i=0;i<MAX_PLAYERS;++i)if(players[i].active && !(photoAcknowledged_[player]&(1u<<i)))return false;
    return true;
}
int Session::photoProgress(int player)const{
    if(player<0 || player>=MAX_PLAYERS || !players[player].active)return 0;
    int done=0,total=0;
    for(int i=0;i<MAX_PLAYERS;++i)if(players[i].active){++total;bool ready=photoHave_[i] && (!host || !player || (photoAcknowledged_[player]&(1u<<i)));if(ready)done+=100;}
    if(host && player && photoSending_[player]>=0)done+=std::min(99,transport.progress(players[player].endpoint));
    else if(!host && !photosReady())done+=std::min(99,transport.receiveProgress(0));
    return total?std::min(100,done/total):0;
}
bool Session::servicePhotoHost(int target){
    int peer=players[target].endpoint;
    if(!photoHave_[target] && !photoRequested_[target]){message_[0]=PhotoRequest;write32(message_+1,players[target].photoId);if(send(peer,5))photoRequested_[target]=true;return true;}
    for(int i=0;i<MAX_PLAYERS;++i)if(players[i].active && photoHave_[i] && !(photoAcknowledged_[target]&(1u<<i))){
        if(photoSending_[target]>=0 && now_-photoSentAt_[target]<2000)return false;
        message_[0]=PhotoData;message_[1]=uint8_t(i);write32(message_+2,players[i].photoId);size_t n=encodePhoto(message_+6,photos_[i]);
        if(send(peer,n+6)){photoSending_[target]=int8_t(i);photoSentAt_[target]=now_;}return true;
    }photoSending_[target]=-1;return false;
}
bool Session::playerSynchronized(int player) const {
    if(player<0 || player>=MAX_PLAYERS || !players[player].active)return false;
    if(host)return !player || clockReplies_[players[player].endpoint].confirmed;
    return player==slot ? clock_.ready() : (synchronizedMask_ & (1u<<player))!=0;
}
uint32_t Session::timeLeftMs() const {
    if (!roundStarted_ || !roundTimed_) return 0;
    int32_t left = clockDifference(deadline_,hostTime()); return left > 0 ? uint32_t(left) : 0;
}
void Session::setTask(int targetSlot) {
    chain = uint8_t(chainFor(targetSlot, stage, count)); previous.kind = EntryKind::None;
    uint8_t reference=currentRule().reference;if(reference!=NO_REFERENCE)archive_->view(chain,reference,previous);
    state = State::Preparing; ++taskSerial; ++revision;
}
void Session::prepareStage() {
    phase_ = Phase::Assign; submittedMask = 0;
    roundStarted_ = roundTimed_ = false;
    std::memset(assigned_, 0, sizeof(assigned_)); std::memset(acknowledged_, 0, sizeof(acknowledged_));
    std::memset(commitPending_, 0, sizeof(commitPending_));
    setTask(0); assigned_[0] = acknowledged_[0] = true;
}
void Session::beginCache() {
    phase_ = Phase::Cache; state = State::CachingResults; roundStarted_ = roundTimed_ = false;
    std::memset(cacheStarted_, 0, sizeof(cacheStarted_)); std::memset(cacheInFlight_, 0, sizeof(cacheInFlight_));
    std::memset(cacheNext_, 0, sizeof(cacheNext_)); std::memset(acknowledged_, 0, sizeof(acknowledged_));
    acknowledged_[0] = true; cachedEntries_ = uint8_t(count * rounds()); ++revision;
}
void Session::setReveal() { archive_->view(chain, stage, previous); state = State::Reveal; ++taskSerial; ++revision; }
void Session::prepareReveal(int newChain, int newStage) {
    chain = uint8_t(newChain); stage = uint8_t(newStage); phase_ = Phase::Reveal;
    std::memset(acknowledged_, 0, sizeof(acknowledged_));
    std::memset(commitPending_, 0, sizeof(commitPending_));
    revealEpoch_=now_+500;playback_=animatedResults() && playbackPreference_;playbackFrame_=255;
    setReveal(); acknowledged_[0] = true;
    for (int s = 1; s < count; ++s) commitPending_[s] = true;
}
size_t Session::encodeView(uint8_t kind, int targetSlot, int entryChain, int entryStage) {
    int targetStage = entryStage < 0 ? stage : entryStage;
    int targetChain = entryChain < 0 ? chainFor(targetSlot, targetStage, count) : entryChain;
    EntryKind entryKind = EntryKind::None;
    uint8_t author = 0; size_t length = 0; const uint8_t* payload = nullptr;
    uint8_t reference=modeProgram_.rule(unsigned(targetStage)).reference;
    if ((kind == Task && reference!=NO_REFERENCE) || kind == CacheEntry) {
        const Entry& entry = archive_->entry(targetChain, kind == Task ? reference : targetStage);
        entryKind = entry.kind; author = entry.author; length = entry.length;
        payload = entryKind == EntryKind::Image ? archive_->imageData(entry.imageIndex) : reinterpret_cast<const uint8_t*>(entry.text);
    }
    message_[0] = kind; write16(message_ + 1, match); message_[3] = uint8_t(targetStage); message_[4] = uint8_t(targetChain);
    message_[5] = count; message_[6] = uint8_t(targetSlot); message_[7] = uint8_t(entryKind); message_[8] = author;
    if (entryKind == EntryKind::Image) {
        size_t compressed = compressImage(payload, message_ + 11, IMAGE_BYTES);
        if (compressed) { length = compressed; message_[7] |= COMPRESSED_IMAGE; }
        else std::memcpy(message_ + 11, payload, length);
    } else if (length && payload) std::memcpy(message_ + 11, payload, length);
    write16(message_ + 9, uint16_t(length));
    return 11 + length;
}
bool Session::decodeView(const uint8_t* data, size_t size) {
    if (size < 11) return false;
    int n = data[5], s = data[3], c = data[4], target = data[6];
    EntryKind kind = EntryKind(data[7] & ~COMPRESSED_IMAGE); size_t length = read16(data + 9);
    bool compressed = (data[7] & COMPRESSED_IMAGE) != 0, cache = data[0] == CacheEntry;
    uint16_t id = read16(data + 1);
    if (n < 2 || n > MAX_PLAYERS || c >= n || target >= n || data[8] >= n || size != 11 + length) return false;
    if(!modeProgram_.matches(gameMode_,unsigned(n),settings)){
        if(gameMode_!=GameMode::Normal || !buildModeProgram(GameMode::Normal,unsigned(n),settings,modeProgram_))return false;
    }
    if(s>=int(rounds()))return false;
    uint8_t reference=modeProgram_.rule(unsigned(s)).reference;
    EntryKind expected=reference==NO_REFERENCE?EntryKind::None:modeProgram_.rule(reference).kind;
    if (data[0] == Task && (c != chainFor(target, s, n) || kind != expected)) return false;
    if (cache && (state != State::CachingResults || !archive_ || id != match || n != count || target != slot || c * int(rounds()) + s != cachedEntries_ || kind != modeProgram_.rule(unsigned(s)).kind)) return false;
    if ((kind == EntryKind::Image && (compressed ? !length || length >= IMAGE_BYTES : length != IMAGE_BYTES)) || (kind == EntryKind::Text && (!length || length > TEXT_LIMIT)) || (kind == EntryKind::None && length)) return false;
    if (compressed && kind != EntryKind::Image) return false;
    if (kind != EntryKind::None && kind != EntryKind::Text && kind != EntryKind::Image) return false;
    if (match && int16_t(id - match) < 0) return false;
    if (!id || (kind != EntryKind::None && data[8] != contributor(c, cache ? s : reference, n))) return false;
    if (kind == EntryKind::Text)
        for (size_t i = 0; i < length; ++i) if (data[11 + i] < 32 || data[11 + i] > 126) return false;
    previous.kind = kind; previous.author = data[8];
    if (kind == EntryKind::Image) {
        if (compressed) { if (!decompressImage(data + 11, length, previous.image)) return false; }
        else std::memcpy(previous.image, data + 11, IMAGE_BYTES);
    }
    else if (kind == EntryKind::Text) {
        std::memcpy(previous.text, data + 11, length); previous.text[length] = 0;
    }
    if (cache) {
        bool ok = kind == EntryKind::Image ? archive_->storeImage(c, s, data[8], previous.image, IMAGE_BYTES)
            : archive_->storeText(c, s, data[8], previous.text, length);
        if (!ok) return false;
        ++cachedEntries_; if (cachedEntries_ == count * rounds()) cacheReadyPending_ = true;
    } else {
        match = id; stage = uint8_t(s); chain = uint8_t(c); count = uint8_t(n); slot = uint8_t(target);
        roundStarted_ = roundTimed_ = false; ++taskSerial;
    }
    ++revision; return true;
}
bool Session::accept(int author, EntryKind kind, const uint8_t* data, size_t length) {
    if (!host || phase_ != Phase::Collect || author < 0 || author >= count || kind != taskKind()) return false;
    if (submittedMask & (1u << author)) { if (author) acceptPending_[author] = true; return true; }
    int c = chainFor(author, stage, count);
    if(!data || (kind==EntryKind::Image?length!=IMAGE_BYTES:!length || length>TEXT_LIMIT))return false;
    if(kind==EntryKind::Text)for(size_t i=0;i<length;++i)if(data[i]<32 || data[i]>126)return false;
    bool ok = kind == EntryKind::Image ? archive_->storeImage(c, stage, author, data, length)
        : archive_->storeText(c, stage, author, reinterpret_cast<const char*>(data), length);
    if (!ok) {abort("The entry could not be stored. Please start a new game.");return false;}
    submittedMask |= uint8_t(1u << author); if (author) acceptPending_[author] = true;
    else state = State::Waiting;
    ++revision; return true;
}
bool Session::submitText(const char* text) {
    if (state != State::Playing || taskKind() != EntryKind::Text || !text) return false;
    size_t length = std::strlen(text); if (length > TEXT_LIMIT) return false;
    bool nonspace = false; for (size_t i = 0; i < length; ++i) if (text[i] != ' ') nonspace = true;
    if (!nonspace) {
        if (!roundExpired()) return false;
        text = "(No response)"; length = std::strlen(text);
    }
    if (host) return accept(0, EntryKind::Text, reinterpret_cast<const uint8_t*>(text), length);
    if (transport.busy(0)) return false;
    message_[0] = Submission; write16(message_ + 1, match); message_[3] = stage; message_[4] = chain;
    message_[5] = uint8_t(EntryKind::Text); write16(message_ + 6, uint16_t(length)); std::memcpy(message_ + 8, text, length);
    if (!send(0, 8 + length)) return false;
    state = State::Sending; ++revision; return true;
}
bool Session::submitImage(const uint8_t* packed) {
    if (state != State::Playing || taskKind() != EntryKind::Image || !packed || previewingReference()) return false;
    if (host) return accept(0, EntryKind::Image, packed, IMAGE_BYTES);
    if (transport.busy(0)) return false;
    message_[0] = Submission; write16(message_ + 1, match); message_[3] = stage; message_[4] = chain;
    message_[5] = uint8_t(EntryKind::Image);
    size_t length = compressImage(packed, message_ + 8, IMAGE_BYTES);
    if (length) message_[5] |= COMPRESSED_IMAGE;
    else { length = IMAGE_BYTES; std::memcpy(message_ + 8, packed, IMAGE_BYTES); }
    write16(message_ + 6, uint16_t(length));
    if (!send(0, length + 8)) return false;
    state = State::Sending; ++revision; return true;
}
int Session::submittedCount() const { int total = 0; for (int i = 0; i < count; ++i) total += (submittedMask >> i) & 1; return total; }
bool Session::idleAll() const { for (int i = 1; i < count; ++i) if (players[i].active && transport.busy(players[i].endpoint)) return false; return true; }
bool Session::canNavigate() const {
    if (!host || state != State::Reveal || phase_ != Phase::Reveal) return false;
    for (int i = 1; i < count; ++i) if (commitPending_[i]) return false;
    return everyone(acknowledged_, count);
}
void Session::confirmRevealDisplayed() {
    if (!host && state == State::Reveal && displayNeedsAck_) {
        displayNeedsAck_ = false; revealReadyPending_ = true;
    }
}
int Session::resultProgress(int player) const {
    if (player < 0 || player >= count) return 0;
    if(host && state==State::Reveal)return 100; // CacheReady is a separate barrier from display readiness.
    int total = count * int(rounds());
    if (!host) return std::min(100, (int(cachedEntries_) * 100 + transport.receiveProgress(0)) / total);
    if (!player || acknowledged_[player]) return 100;
    int partial = cacheInFlight_[player] ? std::min(99, transport.progress(players[player].endpoint)) : 0;
    return std::min(99, (int(cacheNext_[player]) * 100 + partial) / total);
}
int Session::revealProgress(int player) const {
    if (player < 0 || player >= count) return 0;
    if (!player || acknowledged_[player]) return 100;
    return commitPending_[player] ? 0 : std::min(99, transport.progress(players[player].endpoint));
}
bool Session::navigate(int direction) {
    if (!canNavigate()) return false;
    int index = chain * int(rounds()) + stage + direction; if (index < 0 || index >= count * int(rounds())) return false;
    prepareReveal(index / int(rounds()), index % int(rounds())); return true;
}
void Session::returnLobby() {
    if (!canNavigate()) return;
    phase_ = Phase::Return; state = State::Lobby; submittedMask = 0;
    if(archive_){archive_->release();}archive_=nullptr;playback_=false;
    for (int i = 1; i < count; ++i) { players[i].ready = false; commitPending_[i] = true; }
    changeLobby();
}
void Session::abort(const char* reason, bool notifyHost) {
    if (!host) {
        leavePending_ = notifyHost && slot < MAX_PLAYERS && state != State::Offline;
        // A cancelled submission must not postpone the leave notification.
        transport.cancel(0);
    }
    std::snprintf(error, sizeof(error), "%s", reason ? reason : "The session ended.");
    state = State::Error; ++revision;
    if (host) {
        phase_ = Phase::Abort;
        for (int i = 1; i < MAX_PLAYERS; ++i) if (players[i].active) { transport.cancel(players[i].endpoint); commitPending_[i] = true; }
    }
}
void Session::received(int peer, const uint8_t* data, size_t size) {
    if (!size) return;
    Message kind = Message(data[0]);
    if(state==State::Error && kind!=Abort)return;
    if(receiveMode(peer,data,size) || receiveChat(peer,data,size))return;
    if (host) {
        int s = findSlot(peer);
        if (kind == Hello && acceptsHello(data,size) && phase_ == Phase::Lobby && peer > 0) {
            uint32_t photoId=read32(data+NAME_LIMIT+2);if(!photoId || data[NAME_LIMIT+6]>1)return;
            if (s < 0) for (int i = 1; i < MAX_PLAYERS; ++i) if (!players[i].active) { s = i; break; }
            if (s < 0) return;
            bool newMember = !players[s].active;
            bool changed=players[s].photoId!=photoId;
            if(newMember || changed){clearPhotoPeer(s);players[s].ready=false;}
            players[s].active = true; players[s].endpoint = uint8_t(peer); players[s].photoId=photoId;
            players[s].limited=data[NAME_LIMIT+6]!=0;
            if(!photoHave_[s])useCachedPhoto(s);
            photoRequested_[s]=false;
            for(int i=1;i<MAX_PLAYERS;++i)if(players[i].active){
                for(unsigned preset=0;preset<6;++preset)if(players[s].photoId==presetPhotoId(preset))photoAcknowledged_[i]|=uint8_t(1u<<s);
                if(photoHave_[s])photoAcknowledged_[s]|=uint8_t(1u<<s);
                for(unsigned preset=0;preset<6;++preset)if(players[i].photoId==presetPhotoId(preset))photoAcknowledged_[s]|=uint8_t(1u<<i);
                for(unsigned preset=0;preset<6;++preset)if(players[0].photoId==presetPhotoId(preset))photoAcknowledged_[s]|=1;
            }
            peerChatIdentity_[peer]=read32(data+HELLO_TAG+4);if(!peerChatIdentity_[peer])peerChatIdentity_[peer]=peerConnection_[peer];
            copyName(players[s].name, reinterpret_cast<const char*>(data + 1));
            if (newMember) {players[s].ready = false;clockReplies_[peer]=ClockReply{};}
            changeLobby(); return;
        }
        if (s < 0) return;
        if(kind==SignalReport){
            if(size!=10 || data[9]>3 || read32(data+1)!=peerConnection_[peer])return;
            int32_t age=clockDifference(now_,read32(data+5));
            // Do not revive an old reading after a delayed retransmission.
            // The clock fit permits at most a one-second round trip.
            if(age<-1000 || age>=int32_t(SIGNAL_EXPIRY_MS))return;
            if(players[s].signal!=data[9])++revision;
            players[s].signal=data[9];players[s].signalAt=age<0?now_:read32(data+5);return;
        }
        if(kind==PhotoUpload && phase_==Phase::Lobby && size>=21 && read32(data+1)==players[s].photoId && read32(data+17)==players[s].photoId && decodePhoto(data+5,size-5,photos_[s]) && photoHash(photos_[s])==players[s].photoId){
            photoHave_[s]=true;photoAcknowledged_[s]|=uint8_t(1u<<s);changeLobby();return;
        }
        if(kind==PhotoAck && size==6 && data[1]<MAX_PLAYERS && players[data[1]].active && photoHave_[data[1]] && read32(data+2)==players[data[1]].photoId){
            photoAcknowledged_[s]|=uint8_t(1u<<data[1]);if(photoSending_[s]==int8_t(data[1]))photoSending_[s]=-1;++revision;return;
        }
        if (kind == ClockProbe && size == 7 && read16(data+1)) {
            auto& reply=clockReplies_[peer]; reply.id=read16(data+1); reply.sent=read32(data+3); reply.received=now_; reply.pending=true;
        } else if(kind==ClockConfirmed && size==1 && clockReplies_[peer].id) {
            if(!clockReplies_[peer].confirmed) {clockReplies_[peer].confirmed=true;if(phase_==Phase::Lobby)changeLobby();}
        } else if (kind == Ready && size == 2 && (phase_ == Phase::Lobby || phase_ == Phase::Return)) {
            // This guest can already see its lobby while another guest's
            // reliable Return is still pending. Preserve an immediate Ready.
            players[s].ready = data[1] != 0; changeLobby();
        }
        else if ((kind == TaskReady || kind == RevealReady) && size == 5 && read16(data + 1) == match && data[3] == stage) {
            int expected = kind == TaskReady ? chainFor(s, stage, count) : chain;
            if (data[4] == expected && ((kind == TaskReady && phase_ == Phase::Assign) || (kind == RevealReady && phase_ == Phase::Reveal))) acknowledged_[s] = true;
        } else if (kind == CacheReady && size == 3 && read16(data + 1) == match && phase_ == Phase::Cache &&
                   unsigned(cacheNext_[s]) + unsigned(cacheInFlight_[s]) == count * rounds()) {
            acknowledged_[s] = true;
        } else if (kind == Submission && size >= 8 && read16(data + 1) == match && data[3] == stage && data[4] == chainFor(s, stage, count) && size == 8u + read16(data + 6)) {
            EntryKind entryKind = EntryKind(data[5] & ~COMPRESSED_IMAGE);
            if (data[5] & COMPRESSED_IMAGE) {
                if (entryKind == EntryKind::Image && decompressImage(data + 8, size - 8, message_)) accept(s, entryKind, message_, IMAGE_BYTES);
            } else accept(s, entryKind, data + 8, size - 8);
        } else if (kind == Leave && size == 1) {
            if (phase_ == Phase::Lobby) { clearPhotoPeer(s);players[s] = Player{}; clockReplies_[peer]=ClockReply{}; transport.cancel(peer); changeLobby(); }
            else if (phase_ != Phase::Abort) abort("A player left. Start a new game.");
        }
        return;
    }
    if (peer != 0) return;
    if (state == State::Error && kind != Abort) return;
    if(kind==ClockResponse && size==15 && clockProbePending_ && read16(data+1)==clockProbeId_ && read32(data+3)==clockSent_) {
        bool wasReady=clock_.ready();clockProbePending_=false;
        clock_.observe(clockSent_,read32(data+7),read32(data+11),now_);
        if(!wasReady && clock_.ready())clockAckPending_=true;
        nextClockProbe_=now_+(clock_.ready()?10000:100);++revision;return;
    }
    if(kind==PhotoRequest && state==State::Lobby && size==5 && read32(data+1)==localPhotoId_){photoUploadPending_=true;return;}
    if(kind==PhotoData && state==State::Lobby && size>=22 && data[1]<MAX_PLAYERS && players[data[1]].active && read32(data+2)==players[data[1]].photoId && read32(data+18)==players[data[1]].photoId){
        int player=data[1];if(decodePhoto(data+6,size-6,photos_[player]) && photoHash(photos_[player])==players[player].photoId){photoHave_[player]=true;photoAckPending_|=uint8_t(1u<<player);++revision;}return;
    }
    if (kind == Lobby && size == LOBBY_BYTES && data[1] > 0 && data[1] < MAX_PLAYERS && data[6] <= MAX_PLAYERS) {
        if (state != State::Joining && state != State::Lobby && state!=State::LoadingMode && state!=State::SelectingMode) return;
        if (!transport.receivedSession(0) || read32(data+12)!=clientConnection_) return;
        if (!validDuration(read16(data + 8)) || !validDuration(read16(data + 10))) return;
        for(int i=0;i<MAX_PLAYERS;++i)if(data[LOBBY_HEADER_BYTES+i*PLAYER_BYTES] && !read32(data+LOBBY_HEADER_BYTES+i*PLAYER_BYTES+NAME_LIMIT+3))return;
        transport.setSession(transport.receivedSession(0));
        slot = data[1]; count = data[6]; match = read16(data + 4);
        synchronizedMask_=data[7];
        settings = RoundSettings{read16(data + 8), read16(data + 10)};
        for (int i = 0; i < MAX_PLAYERS; ++i) {
            int o = LOBBY_HEADER_BYTES + i * PLAYER_BYTES; players[i].active = data[o] != 0;
            if (!(i == slot && readyDirty_)) players[i].ready = (data[o + 1]&1)!=0;
            players[i].limited=(data[o+1]&0x80)!=0;
            std::memcpy(players[i].name, data + o + 2, NAME_LIMIT + 1); players[i].name[NAME_LIMIT] = 0;
            uint32_t id=read32(data+o+NAME_LIMIT+3);
            if(players[i].photoId!=id || !players[i].active){photoHave_[i]=false;photoAckPending_&=uint8_t(~(1u<<i));}
            players[i].photoId=id;
            if(players[i].active && !photoHave_[i] && useCachedPhoto(i))photoAckPending_|=uint8_t(1u<<i);
        }
        state = State::Lobby; ++revision;
    } else if (kind == Task && (state == State::Lobby || state == State::Waiting || state == State::Sending) && decodeView(data, size)) {
        state = State::Preparing; submittedMask = 0; taskReadyPending_ = true;
    } else if (kind == Commit && size == 13 && read16(data + 1) == match && data[3] == stage && data[4] == chain && state == State::Preparing && clock_.ready()) {
        uint32_t start=read32(data+5),deadline=read32(data+9);
        uint32_t duration=roundDurationMs();
        if(deadline-start!=duration || clockDifference(start,hostTime())>5000)return;
        roundStarted_ = true; roundTimed_ = duration!=0;
        roundStart_=start;deadline_=deadline;++revision;
    } else if (kind == CacheBegin && size == 5 && read16(data + 1) == match && data[3] == count && data[4]==rounds() && (state == State::Waiting || state == State::Sending)) {
        if (!archive_) archive_ = new(std::nothrow) Archive;
        if (!archive_) { abort("Not enough memory for the reveal."); return; }
        resetArchive(); cachedEntries_ = 0; cacheReadyPending_ = false;
        roundStarted_ = roundTimed_ = false; state = State::CachingResults; ++revision;
    } else if (kind == CacheEntry && state == State::CachingResults) {
        if (!decodeView(data, size)) abort("A result could not be decoded.");
    } else if (kind == RevealCommit && size == 10 && read16(data + 1) == match && data[3] < rounds() && data[4] < count && data[9]<=1 &&
               (state == State::CachingResults || state == State::Reveal) && cachedEntries_ == count * rounds() && archive_) {
        if (!archive_->view(data[4], data[3], previous)) { abort("A result is missing."); return; }
        stage = data[3]; chain = data[4]; state = State::Reveal; displayNeedsAck_ = true;
        revealEpoch_=read32(data+5);playback_=animatedResults() && data[9];playbackFrame_=255;
        ++taskSerial; ++revision;
    } else if (kind == Accepted && size == 5 && read16(data + 1) == match && data[3] == stage && data[4] == chain && state == State::Sending) { state = State::Waiting; ++revision; }
    else if (kind == Status && size == 9 && read16(data + 1) == match && data[3] == stage && read32(data+5)==deadline_ &&
             (state == State::Playing || state == State::Sending || state == State::Waiting)) {
        submittedMask = data[4];
        ++revision;
    } else if (kind == Return && size == 3 && read16(data + 1) == match && slot < MAX_PLAYERS) {
        if(archive_){archive_->release();}archive_=nullptr;playback_=false;
        state = State::Lobby; players[slot].ready = false; submittedMask = 0;
        roundStarted_ = roundTimed_ = displayNeedsAck_ = revealReadyPending_ = cacheReadyPending_ = false; ++revision;
    }
    else if (kind == Abort && size > 1 && size <= 81) { char reason[81]{}; std::memcpy(reason, data + 1, size - 1); abort(reason, false); }
}
void Session::serviceHost() {
    for (int s = 1; s < MAX_PLAYERS; ++s) {
        if (!players[s].active) continue;
        int peer = players[s].endpoint;
        if(phase_==Phase::Cache && cacheInFlight_[s] && !transport.busy(peer)) {
            ++cacheNext_[s];cacheInFlight_[s]=false;
        }
        if(transport.busy(peer))continue;
        if (phase_ == Phase::Abort && commitPending_[s]) {
            message_[0] = Abort; size_t n = std::strlen(error); std::memcpy(message_ + 1, error, n);
            if (send(peer, n + 1)) commitPending_[s] = false;
        } else if(clockReplies_[peer].pending) {
            auto& reply=clockReplies_[peer]; message_[0]=ClockResponse;write16(message_+1,reply.id);
            write32(message_+3,reply.sent);write32(message_+7,reply.received);write32(message_+11,now_);
            if(send(peer,15))reply.pending=false;
        } else if (acceptPending_[s]) {
            message_[0] = Accepted; write16(message_ + 1, match); message_[3] = stage; message_[4] = uint8_t(chainFor(s, stage, count));
            if (send(peer, 5)) acceptPending_[s] = false;
        } else if (commitPending_[s]) {
            message_[0] = phase_ == Phase::Return ? Return : phase_ == Phase::Reveal ? RevealCommit : Commit;
            write16(message_ + 1, match); message_[3] = stage;
            message_[4] = phase_ == Phase::Reveal ? chain : uint8_t(chainFor(s, stage, count));
            write32(message_ + 5, roundStart_);write32(message_+9,deadline_);
            if(phase_==Phase::Reveal){write32(message_+5,revealEpoch_);message_[9]=playback_;}
            if (send(peer, phase_ == Phase::Return ? 3 : phase_ == Phase::Reveal ? 10 : 13)) commitPending_[s] = false;
        } else if ((phase_ == Phase::Lobby || phase_==Phase::SelectMode || phase_==Phase::LoadMode || (phase_ == Phase::Assign && stage == 0)) && sentLobby_[s] != uint16_t(lobbyRevision_)) {
            makeLobby(s); if (send(peer, LOBBY_BYTES)) sentLobby_[s] = uint16_t(lobbyRevision_);
        } else if (phase_==Phase::Lobby && servicePhotoHost(s)) {
        } else if(serviceModeHost(s)) {
        } else if (phase_ == Phase::Assign && !assigned_[s]) {
            size_t n = encodeView(Task, s);
            if (send(peer, n)) assigned_[s] = true;
        } else if (phase_ == Phase::Cache && !cacheStarted_[s]) {
            message_[0] = CacheBegin; write16(message_ + 1, match); message_[3] = count;message_[4]=uint8_t(rounds());
            if (send(peer, 5)) cacheStarted_[s] = true;
        } else if (phase_ == Phase::Cache && cacheNext_[s] < count * rounds()) {
            if (cacheNext_[s] < count * rounds()) {
                int index = cacheNext_[s]; size_t n = encodeView(CacheEntry, s, index / int(rounds()), index % int(rounds()));
                if (send(peer, n)) cacheInFlight_[s] = true;
            }
        } else if (phase_ == Phase::Collect && now_ - lastStatus_[s] >= 1000) {
            message_[0] = Status; write16(message_ + 1, match); message_[3] = stage; message_[4] = submittedMask;
            write32(message_ + 5, deadline_); if(send(peer,9))lastStatus_[s]=now_;
        } else if(serviceChatHost(s)) {
        } else if (now_-lastHostHeartbeat_[s]>=2000) { message_[0] = Heartbeat; if(send(peer,1))lastHostHeartbeat_[s]=now_; }
    }
    if (phase_ == Phase::Assign && everyone(acknowledged_, count)) {
        phase_ = Phase::Collect; state = State::Preparing;
        roundStarted_ = true;
        uint32_t duration=roundDurationMs();
        roundStart_=now_+1000;roundTimed_ = duration != 0; deadline_ = roundStart_ + duration;
        for (int s = 1; s < count; ++s) commitPending_[s] = true;
        ++revision;
    } else if (phase_ == Phase::Cache && everyone(acknowledged_, count)) {
        prepareReveal(0, 0);
    } else if (phase_ == Phase::Collect && submittedMask == uint8_t((1u << count) - 1)) {
        for (int s = 1; s < count; ++s) if (acceptPending_[s]) return;
        if (unsigned(stage + 1) < rounds()) { ++stage; prepareStage(); }
        else beginCache();
    } else if (phase_ == Phase::Return && idleAll()) {
        for (int s = 1; s < count; ++s) if (commitPending_[s]) return;
        phase_ = Phase::Lobby; changeLobby();
    }
    tickModes();
}
void Session::serviceClient() {
    if (transport.busy(0)) return;
    if (state == State::Error) {
        if (leavePending_) { message_[0] = Leave; if (send(0, 1)) leavePending_ = false; }
        return;
    }
    if (state == State::Joining) {
        // Leave airtime for the host's first lobby after our reliable Hello
        // completes. Seven guests repeating immediately can otherwise keep
        // the host's one-packet budget occupied entirely by acknowledgements.
        if(clockDifference(now_,nextHello_)<0)return;
        message_[0] = Hello; std::memcpy(message_ + 1, name_, NAME_LIMIT + 1);
        write32(message_+NAME_LIMIT+2,localPhotoId_);
        message_[NAME_LIMIT+6]=downloadNonce_?1:0;
        write32(message_+HELLO_TAG,clientConnection_);write32(message_+HELLO_TAG+4,chatIdentity_);
#ifdef GARTIC_GUEST
        message_[NAME_LIMIT+6]=1;
#endif
        if(downloadNonce_){write32(message_+HELLO_BYTES,downloadNonce_);write32(message_+HELLO_BYTES+4,DOWNLOAD_BUILD);}
        if(send(0, downloadNonce_?HELLO_BYTES+8:HELLO_BYTES))nextHello_=now_+1000;
    }
    else if (taskReadyPending_ || revealReadyPending_) {
        message_[0] = taskReadyPending_ ? TaskReady : RevealReady; write16(message_ + 1, match); message_[3] = stage; message_[4] = chain;
        if (send(0, 5)) taskReadyPending_ = revealReadyPending_ = false;
    } else if (cacheReadyPending_) {
        message_[0] = CacheReady; write16(message_ + 1, match);
        if (send(0, 3)) cacheReadyPending_ = false;
    } else if(clockAckPending_) {message_[0]=ClockConfirmed;if(send(0,1))clockAckPending_=false;}
    else if(serviceModeClient()){}
    else if(photoAckPending_){
        for(int i=0;i<MAX_PLAYERS;++i)if(photoAckPending_&(1u<<i)){message_[0]=PhotoAck;message_[1]=uint8_t(i);write32(message_+2,players[i].photoId);if(send(0,6))photoAckPending_&=uint8_t(~(1u<<i));break;}
    }else if(photoUploadPending_){message_[0]=PhotoUpload;write32(message_+1,localPhotoId_);size_t n=encodePhoto(message_+5,localPhoto_);if(send(0,n+5))photoUploadPending_=false;}
    else if (readyDirty_) { message_[0] = Ready; message_[1] = players[slot].ready; if (send(0, 2)) readyDirty_ = false; }
    else if(serviceSignalClient()){}
    else if(state!=State::Error && !clockProbePending_ && clockDifference(now_,nextClockProbe_)>=0) {
        message_[0]=ClockProbe; ++clockProbeId_;if(!clockProbeId_)++clockProbeId_;
        write16(message_+1,clockProbeId_);write32(message_+3,now_);
        if(send(0,7)){clockSent_=now_;clockProbePending_=true;}
    } else if(serviceChatClient()){}
    else if (state != State::Error && now_ - lastHeartbeat_ >= 2000) { message_[0] = Heartbeat; if (send(0, 1)) lastHeartbeat_ = now_; }
}
void Session::tick(uint32_t now, uint16_t physicalMask) {
    now_ = now;
    if (state == State::Offline) return;
    if(transport.memoryFailed() && state!=State::Error){abort("Not enough memory for a wireless transfer. Please rejoin.");return;}
    if(roundStarted_ && state==State::Preparing && clockDifference(hostTime(),roundStart_)>=0) {state=State::Playing;++revision;}
    if(clockProbePending_ && now-clockSent_>2500){clockProbePending_=false;nextClockProbe_=now;}
    if (host) {
        for (int s = 1; s < MAX_PLAYERS; ++s) if (players[s].active) {
            int peer = players[s].endpoint;
            if(!(physicalMask & (1u<<peer)))players[s].signal=255;
            bool lost = !(physicalMask & (1u << peer)) || (transport.lastSeen(peer) && now - transport.lastSeen(peer) > 20000) || transport.timedOut(peer, now);
            if (!lost) missingSince_[s] = 0;
            else if (!missingSince_[s]) missingSince_[s] = now ? now : 1;
            else if (now - missingSince_[s] > 3000) {
                if (phase_ == Phase::Lobby) { clearPhotoPeer(s);players[s] = Player{}; clockReplies_[peer]=ClockReply{}; transport.forget(peer); changeLobby(); }
                else if (phase_ != Phase::Abort) abort("A player disconnected. Start again.");
            }
        }
        serviceHost();
    } else {
        if (state != State::Error && now - (transport.lastSeen(0) ? transport.lastSeen(0) : startedAt_) > 20000) abort("The host disconnected.");
        if (transport.timedOut(0, now) && state != State::Error) abort("A transfer timed out. Please rejoin.");
        serviceClient();
        tickModes();
    }
    updateChatIcons();
    transport.tick(now);
}
} // namespace gp

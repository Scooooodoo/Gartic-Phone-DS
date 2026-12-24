#pragma once
#include "transport.hpp"
#include "clock.hpp"
#include "mii_photo.hpp"
#include "modes.hpp"
#include "chat.hpp"

namespace gp {
enum class State : uint8_t { Offline, Joining, Lobby, Preparing, Playing, Sending, Waiting, CachingResults, LoadingReveal, Reveal, Error, SelectingMode, LoadingMode };
struct Player { bool active = false, ready = false, limited=false; uint8_t endpoint = 0, signal=255; char name[NAME_LIMIT + 1]{}; uint32_t photoId=0, signalAt=0; };

class Session {
public:
    Transport transport;
    Player players[MAX_PLAYERS]{};
    View previous;
    bool host = false;
    State state = State::Offline;
    uint16_t match = 0;
    uint8_t slot = 0, stage = 0, chain = 0, count = 0, submittedMask = 0;
    char error[81]{};
    uint32_t taskSerial = 0, revision = 0;
    RoundSettings settings;
    Session() = default;
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    void beginHost(uint32_t sessionId, const char* name, uint32_t now);
    void attach(void* context, SendPacket sender);
    void beginClient(const char* name, uint32_t now);
    void close();
    void input(int peer, const uint8_t* data, size_t size, uint32_t now);
    void tick(uint32_t now, uint16_t physicalMask);
    void setReady(bool ready);
    void setLocalSignal(unsigned level) { localSignal_=level<=3?uint8_t(level):0; }
    unsigned playerSignalLevel(int player) const;
    bool setSettings(uint16_t textSeconds, uint16_t drawingSeconds);
    bool setPhoto(const MiiPhoto& photo);
    const MiiPhoto& playerPhoto(int player) const;
    bool photosReady() const;
    bool playerPhotosReady(int player) const;
    int photoProgress(int player) const;
    bool timedRound() const { return roundTimed_; }
    // now arguments are monotonic milliseconds, independent of frame rate.
    uint32_t timeLeftMs() const;
    int timeLeftSeconds() const { return int((timeLeftMs() + 999) / 1000); }
    bool roundExpired() const { return roundStarted_ && roundTimed_ && !timeLeftMs(); }
    bool clockSynchronized() const { return host || clock_.ready(); }
    bool playerSynchronized(int player) const;
    bool waitingForStart() const { return roundStarted_ && state==State::Preparing; }
    uint32_t hostTime() const { return host ? now_ : clock_.time(now_); }
    void requireDownloadGuest(uint32_t nonce) { requiredDownloadNonce_=nonce; }
    void setDownloadGuest(uint32_t nonce) { downloadNonce_=nonce; }
    bool canStart() const;
    bool start();
    bool beginModeSelection(ModeChoice choice);
    bool chooseMode(GameMode mode);
    bool voteMode(GameMode mode);
    bool cancelModeSelection();
    GameMode gameMode()const{return gameMode_;}
    ModeChoice modeChoice()const{return modeChoice_;}
    unsigned rounds()const{return modeProgram_.valid()?modeProgram_.rounds():count;}
    EntryKind taskKind()const{return modeProgram_.valid()?modeProgram_.rule(stage).kind:outputKind(stage);}
    RoundRule currentRule()const{return modeProgram_.valid()?modeProgram_.rule(stage):RoundRule{outputKind(stage),stage?uint8_t(stage-1):NO_REFERENCE,0,uint16_t(outputKind(stage)==EntryKind::Text?settings.textSeconds:settings.drawingSeconds),0};}
    uint32_t roundDurationMs()const{return modeProgram_.valid()?modeProgram_.durationMs(stage):uint32_t(taskKind()==EntryKind::Text?settings.textSeconds:settings.drawingSeconds)*1000;}
    const char* taskInstruction()const{return modeProgram_.valid()?modeProgram_.instruction(stage):"Write and draw with the other players.";}
    bool previewingReference()const;
    bool referenceVisible()const{return !(currentRule().flags&MemoryReference) || previewingReference();}
    int previewSeconds()const;
    int votesFor(GameMode mode)const;
    int votesCast()const;
    int modeVote(int player)const{return player>=0 && player<MAX_PLAYERS?modeVotes_[player]:255;}
    int votingSeconds()const;
    int modeProgress(int player)const;
    bool hasSelectedProgram()const{return modeProgram_.matches(gameMode_,count,settings) && modeProgram_.hash()==modeHash_;}
    uint32_t modeBytesSent()const{return modeBytesSent_;}
    uint32_t modeBytesReceived()const{return modeBytesReceived_;}
    bool animatedResults()const{return modeProgram_.animated();}
    bool animationPlaying()const{return playback_;}
#ifndef GARTIC_GUEST
    unsigned animationFrameMs()const{return modeProgram_.frameMs();}
#endif
    unsigned displayedFrame()const;
    bool togglePlayback();
    bool submitText(const char* text);
    bool submitImage(const uint8_t* packed);
    bool canNavigate() const;
    bool navigate(int direction);
    void confirmRevealDisplayed();
    int resultProgress(int player) const;
    int revealProgress(int player) const;
    int resultsReceived() const { return cachedEntries_; }
    void returnLobby();
    void abort(const char* reason, bool notifyHost = true);
    int submittedCount() const;
    const Archive* archive() const { return archive_; }
    bool idleAll() const;
    bool chatAvailable()const{return state==State::Lobby || state==State::Reveal || state==State::LoadingReveal;}
    bool sendChat(const char* text);
    unsigned chatCount()const{return chat_?chat_->count:0;}
    const ChatMessage* chatMessage(unsigned index)const;
    const ChatMessage* chatById(uint32_t id)const;
    uint32_t chatSerial()const{return chat_?chat_->serial:0;}
    uint32_t chatRevision()const{return chat_?chat_->revision:0;}
    bool ownChat(const ChatMessage& message)const{return message.author==(host?0:chatIdentity_);}
    bool chatSending()const{return chat_ && chat_->outgoing[0];}
    bool chatFailed()const{return chatFailed_;}
    bool sendChatReaction(uint32_t message,ChatReaction reaction);
    ChatReaction ownReaction(const ChatMessage& message)const;
    bool reactionSending()const{return chat_ && chat_->reactionOutgoingMessage;}
    bool reactionFailed()const{return reactionFailed_;}
private:
    enum class Phase : uint8_t { Lobby, Assign, Collect, Cache, Reveal, Return, Abort, SelectMode, LoadMode } phase_ = Phase::Lobby;
    Archive* archive_ = nullptr;
    ChatRoom* chat_=nullptr;
    uint32_t chatIdentity_=0,peerChatIdentity_[ENDPOINTS]{};
    bool chatFailed_=false,reactionFailed_=false;
    bool applyChatReaction(uint32_t message,uint32_t author,ChatReaction reaction);
    bool receiveChatReaction(int peer,const uint8_t* data,size_t size);
    bool serviceReactionHost(int peer);
    bool serviceReactionClient();
    bool receiveChat(int peer,const uint8_t* data,size_t size);
    bool serviceChatHost(int player);
    bool serviceChatClient();
    bool appendChat(uint32_t id,uint32_t author,uint32_t photoId,uint16_t request,const char* name,const char* text);
    void updateChatIcons();
    uint32_t now_ = 0, lobbyRevision_ = 1, lastHeartbeat_ = 0, startedAt_ = 0, nextHello_ = 0;
    uint32_t deadline_ = 0, roundStart_ = 0;
    bool roundStarted_ = false, roundTimed_ = false;
    uint16_t sentLobby_[MAX_PLAYERS]{};
    bool assigned_[MAX_PLAYERS]{}, acknowledged_[MAX_PLAYERS]{}, commitPending_[MAX_PLAYERS]{}, acceptPending_[MAX_PLAYERS]{};
    uint32_t missingSince_[MAX_PLAYERS]{};
    uint32_t lastSignalReport_=0;
    uint8_t localSignal_=0,lastReportedSignal_=255;
    bool serviceSignalClient();
    uint32_t lastStatus_[MAX_PLAYERS]{}, lastHostHeartbeat_[MAX_PLAYERS]{};
    struct ClockReply { uint32_t sent=0, received=0; uint16_t id=0; bool pending=false, confirmed=false; } clockReplies_[ENDPOINTS]{};
    HostClock clock_;
    uint32_t requiredDownloadNonce_=0, downloadNonce_=0;
    uint32_t connectionCounter_=0,clientConnection_=0,peerConnection_[ENDPOINTS]{};
    uint32_t retiredConnection_[ENDPOINTS][4]{};
    uint8_t retiredCursor_[ENDPOINTS]{};
    bool acceptsHello(const uint8_t* data,size_t size)const;
    uint32_t clockSent_=0, nextClockProbe_=0;
    uint16_t clockProbeId_=0;
    uint8_t synchronizedMask_=0;
    bool clockProbePending_=false, clockAckPending_=false;
    bool readyDirty_ = false, taskReadyPending_ = false, revealReadyPending_ = false;
    bool cacheReadyPending_ = false, displayNeedsAck_ = false, leavePending_ = false;
    bool cacheStarted_[MAX_PLAYERS]{}, cacheInFlight_[MAX_PLAYERS]{};
    uint8_t cacheNext_[MAX_PLAYERS]{}, cachedEntries_ = 0;
    char name_[NAME_LIMIT + 1]{};
    MiiPhoto localPhoto_,photos_[MAX_PLAYERS];
    uint32_t localPhotoId_=0;
    bool photoHave_[MAX_PLAYERS]{},photoRequested_[MAX_PLAYERS]{};
    uint8_t photoAcknowledged_[MAX_PLAYERS]{},photoAckPending_=0;
    int8_t photoSending_[MAX_PLAYERS]{};
    uint32_t photoSentAt_[MAX_PLAYERS]{};
    bool photoUploadPending_=false;
    bool useCachedPhoto(int player);
    void clearPhotoPeer(int player);
    bool servicePhotoHost(int target);
    uint8_t message_[OBJECT_BYTES]{};
    ModeProgram modeProgram_;
    GameMode gameMode_=GameMode::Normal;
    ModeChoice modeChoice_=ModeChoice::HostChooses;
    uint16_t modeEpoch_=0,modeVersion_=0,modeSeenVersion_=0,sentMode_[MAX_PLAYERS]{};
    uint8_t modeVotes_[MAX_PLAYERS]{},modeReadyMask_=0;
    uint32_t voteDeadline_=0,modeLoadAt_=0,modeHash_=0,modeSentAt_[MAX_PLAYERS]{};
    uint32_t modeBytesSent_=0,modeBytesReceived_=0,nextModeRequest_=0;
    bool modeRequested_[MAX_PLAYERS]{},modeRequestPending_=false,modeReadyPending_=false,votePending_=false;
    uint8_t pendingVote_=255;
    uint32_t revealEpoch_=0;
    bool playback_=false,playbackPreference_=true;
    uint8_t playbackFrame_=255;
    void* senderContext_ = nullptr;
    SendPacket sender_ = nullptr;
    static bool sendThunk(void*, int, const uint8_t*, size_t);
    static void receiveThunk(void*, int, const uint8_t*, size_t);
    void received(int peer, const uint8_t* data, size_t size);
    bool send(int peer, size_t size);
    void prepareStage();
    void beginCache();
    void prepareReveal(int chain, int stage);
    void setTask(int targetSlot);
    void setReveal();
    size_t encodeView(uint8_t kind, int targetSlot, int entryChain = -1, int entryStage = -1);
    bool decodeView(const uint8_t* data, size_t size);
    void makeLobby(int targetSlot);
    void serviceHost();
    void serviceClient();
    int findSlot(int endpoint) const;
    void changeLobby();
    void resetMembers();
    void resetModes();
    void changeMode();
    void makeModeState();
    bool receiveMode(int peer,const uint8_t* data,size_t size);
    bool serviceModeHost(int target);
    bool serviceModeClient();
    void tickModes();
    void resetArchive();
    bool accept(int author, EntryKind kind, const uint8_t* data, size_t length);
};
} // namespace gp

#include "session.hpp"
#include "session_messages.hpp"
#include <algorithm>

namespace gp {
using namespace sessionwire;
void Session::close(){resetMembers();transport.reset();state=State::Offline;}
void Session::resetModes(){
    modeProgram_.clear();gameMode_=GameMode::Normal;modeChoice_=ModeChoice::HostChooses;
    modeEpoch_=modeVersion_=modeSeenVersion_=0;modeReadyMask_=0;
    voteDeadline_=modeLoadAt_=modeHash_=modeBytesSent_=modeBytesReceived_=nextModeRequest_=0;
    modeRequestPending_=modeReadyPending_=votePending_=playback_=false;playbackPreference_=true;
    pendingVote_=playbackFrame_=255;revealEpoch_=0;
    std::memset(modeVotes_,255,sizeof(modeVotes_));std::memset(sentMode_,0,sizeof(sentMode_));
    std::memset(modeRequested_,0,sizeof(modeRequested_));std::memset(modeSentAt_,0,sizeof(modeSentAt_));
}
void Session::changeMode(){++modeVersion_;if(!modeVersion_)++modeVersion_;++revision;}
bool Session::beginModeSelection(ModeChoice choice){
    if(!canStart() || unsigned(choice)>1)return false;
    ++modeEpoch_;if(!modeEpoch_)++modeEpoch_;modeChoice_=choice;
    phase_=Phase::SelectMode;state=State::SelectingMode;modeReadyMask_=0;modeHash_=0;
    std::memset(modeVotes_,255,sizeof(modeVotes_));std::memset(sentMode_,0,sizeof(sentMode_));
    std::memset(modeRequested_,0,sizeof(modeRequested_));std::memset(modeSentAt_,0,sizeof(modeSentAt_));
    voteDeadline_=now_+30000;changeMode();return true;
}
bool Session::chooseMode(GameMode mode){
    if(!host || phase_!=Phase::SelectMode || !validMode(unsigned(mode)))return false;
    if(!buildModeProgram(mode,count,settings,modeProgram_)){abort("This game mode could not be prepared.");return false;}
    gameMode_=mode;modeHash_=modeProgram_.hash();modeReadyMask_=1;
    phase_=Phase::LoadMode;state=State::LoadingMode;modeLoadAt_=now_;
    std::memset(modeRequested_,0,sizeof(modeRequested_));std::memset(modeSentAt_,0,sizeof(modeSentAt_));
    changeMode();return true;
}
bool Session::voteMode(GameMode mode){
    if(state!=State::SelectingMode || modeChoice_!=ModeChoice::Vote || !validMode(unsigned(mode)) || slot>=MAX_PLAYERS || !players[slot].active)return false;
    if(host){modeVotes_[slot]=uint8_t(mode);changeMode();}
    else {modeVotes_[slot]=pendingVote_=uint8_t(mode);votePending_=true;++revision;}
    return true;
}
bool Session::cancelModeSelection(){
    if(!host || (phase_!=Phase::SelectMode && phase_!=Phase::LoadMode))return false;
    phase_=Phase::Lobby;state=State::Lobby;gameMode_=GameMode::Normal;modeProgram_.clear();modeHash_=0;modeReadyMask_=0;
    std::memset(modeRequested_,0,sizeof(modeRequested_));changeMode();
    // Publish cancellation before accepting another selection or starting.
    for(int i=1;i<MAX_PLAYERS;++i)if(players[i].active){transport.cancel(players[i].endpoint);sentMode_[i]=0;
        if(chat_)chat_->reactionSent[players[i].endpoint]=0;}
    return true;
}
int Session::votesFor(GameMode mode)const{int n=0;for(int i=0;i<MAX_PLAYERS;++i)if(players[i].active && modeVotes_[i]==unsigned(mode))++n;return n;}
int Session::votesCast()const{int n=0;for(int i=0;i<MAX_PLAYERS;++i)if(players[i].active && modeVotes_[i]<MODE_COUNT)++n;return n;}
int Session::votingSeconds()const{int32_t remaining=clockDifference(voteDeadline_,hostTime());return remaining>0?int((uint32_t(remaining)+999)/1000):0;}
void Session::makeModeState(){
    std::memset(message_,0,MODE_STATE_BYTES);message_[0]=ModeState;write16(message_+1,modeEpoch_);
    message_[3]=phase_==Phase::SelectMode?1:phase_==Phase::LoadMode?2:0;
    message_[4]=uint8_t(modeChoice_);message_[5]=uint8_t(gameMode_);message_[6]=count;message_[7]=modeReadyMask_;
    write32(message_+8,voteDeadline_);write32(message_+12,modeHash_);
    std::memcpy(message_+16,modeVotes_,MAX_PLAYERS);write16(message_+24,modeVersion_);
}
bool Session::receiveMode(int peer,const uint8_t* data,size_t size){
    const auto kind=Message(data[0]);
    if(kind<ModeState || kind>ModeReady)return false;
    if(host){
        int s=findSlot(peer);if(s<0 || size<3 || read16(data+1)!=modeEpoch_)return true;
        if(kind==VoteCast && size==4 && phase_==Phase::SelectMode && modeChoice_==ModeChoice::Vote && validMode(data[3]) && clockDifference(now_,voteDeadline_)<=0){modeVotes_[s]=data[3];changeMode();}
        else if(kind==ModeRequest && size==8 && phase_==Phase::LoadMode && data[3]==unsigned(gameMode_) && read32(data+4)==modeHash_){modeRequested_[s]=true;}
        else if(kind==ModeReady && size==8 && phase_==Phase::LoadMode && data[3]==unsigned(gameMode_) && read32(data+4)==modeHash_){
            if(!(modeReadyMask_&(1u<<s))){modeReadyMask_|=uint8_t(1u<<s);changeMode();}modeRequested_[s]=false;
        }
        return true;
    }
    if(peer!=0 || (state!=State::Lobby && state!=State::SelectingMode && state!=State::LoadingMode))return true;
    if(kind==ModeState && size==MODE_STATE_BYTES && read16(data+1) && data[3]<=2 && data[4]<=1 && validMode(data[5]) && data[6]==count){
        uint16_t epoch=read16(data+1),version=read16(data+24);
        if((modeEpoch_ && int16_t(epoch-modeEpoch_)<0) || (epoch==modeEpoch_ && modeSeenVersion_ && int16_t(version-modeSeenVersion_)<0))return true;
        for(unsigned i=0;i<MAX_PLAYERS;++i)if(data[16+i]!=255 && !validMode(data[16+i]))return true;
        if(data[3]==2 && !read32(data+12))return true;
        const bool newLoad=epoch!=modeEpoch_ || state!=State::LoadingMode || gameMode_!=GameMode(data[5]) || modeHash_!=read32(data+12);
        if(epoch!=modeEpoch_){votePending_=false;pendingVote_=255;modeRequestPending_=modeReadyPending_=false;nextModeRequest_=0;}
        modeEpoch_=epoch;modeSeenVersion_=version;modeChoice_=ModeChoice(data[4]);gameMode_=GameMode(data[5]);modeReadyMask_=data[7];
        voteDeadline_=read32(data+8);modeHash_=read32(data+12);
        std::memcpy(modeVotes_,data+16,MAX_PLAYERS);
        if(votePending_ && slot<MAX_PLAYERS)modeVotes_[slot]=pendingVote_;
        state=data[3]==1?State::SelectingMode:data[3]==2?State::LoadingMode:State::Lobby;
        if(state==State::LoadingMode){
            bool limited=players[slot].limited;
            if(!hasSelectedProgram() && (!limited || gameMode_==GameMode::Normal))buildModeProgram(gameMode_,count,settings,modeProgram_);
            if(hasSelectedProgram())modeReadyPending_=true;
            else if(newLoad){modeRequestPending_=true;nextModeRequest_=now_;}
        }else {modeRequestPending_=modeReadyPending_=false;}
        ++revision;
    }else if(kind==ModePayload && size==8+MODE_PROGRAM_BYTES && state==State::LoadingMode && read16(data+1)==modeEpoch_ && data[3]==unsigned(gameMode_) && read32(data+4)==modeHash_){
        ModeProgram received;
        if(received.load(data+8,MODE_PROGRAM_BYTES) && received.matches(gameMode_,count,settings) && received.hash()==modeHash_){
            modeProgram_=received;modeReadyPending_=true;modeRequestPending_=false;modeBytesReceived_+=MODE_PROGRAM_BYTES;++revision;
        }else{modeRequestPending_=true;nextModeRequest_=now_+1000;}
    }
    return true;
}
bool Session::serviceModeHost(int target){
    int peer=players[target].endpoint;
    if(modeEpoch_ && sentMode_[target]!=modeVersion_ && (phase_==Phase::SelectMode || phase_==Phase::LoadMode || phase_==Phase::Lobby)){
        makeModeState();if(send(peer,MODE_STATE_BYTES))sentMode_[target]=modeVersion_;return true;
    }
    if(phase_==Phase::LoadMode && modeRequested_[target] && !(modeReadyMask_&(1u<<target))){
        // Readiness updates for other players must not cause duplicate loads.
        // Transport already retries the current object until it is complete.
        if(modeSentAt_[target] && now_-modeSentAt_[target]<2500)return false;
        message_[0]=ModePayload;write16(message_+1,modeEpoch_);message_[3]=uint8_t(gameMode_);write32(message_+4,modeHash_);
        std::memcpy(message_+8,modeProgram_.bytes(),MODE_PROGRAM_BYTES);
        if(send(peer,8+MODE_PROGRAM_BYTES)){modeRequested_[target]=false;modeSentAt_[target]=now_?now_:1;modeBytesSent_+=MODE_PROGRAM_BYTES;}
        return true;
    }
    return false;
}
bool Session::serviceModeClient(){
    if(votePending_ && state==State::SelectingMode){message_[0]=VoteCast;write16(message_+1,modeEpoch_);message_[3]=pendingVote_;if(send(0,4))votePending_=false;return true;}
    if(state!=State::LoadingMode)return false;
    if(modeReadyPending_){message_[0]=ModeReady;write16(message_+1,modeEpoch_);message_[3]=uint8_t(gameMode_);write32(message_+4,modeHash_);if(send(0,8))modeReadyPending_=false;return true;}
    if(!hasSelectedProgram() && clockDifference(now_,nextModeRequest_)>=0){
        message_[0]=ModeRequest;write16(message_+1,modeEpoch_);message_[3]=uint8_t(gameMode_);write32(message_+4,modeHash_);
        if(send(0,8)){modeRequestPending_=false;nextModeRequest_=now_+2500;}return true;
    }
    return false;
}
int Session::modeProgress(int player)const{
    if(player<0 || player>=MAX_PLAYERS || !players[player].active)return 0;
    if(!player || (modeReadyMask_&(1u<<player)))return 100;
    if(!host)return player==slot?(hasSelectedProgram()?100:std::min(99,transport.receiveProgress(0))):0;
    return modeSentAt_[player]?std::min(99,transport.progress(players[player].endpoint)):0;
}
void Session::tickModes(){
    if(host && phase_==Phase::SelectMode && modeChoice_==ModeChoice::Vote && (votesCast()==count || clockDifference(now_,voteDeadline_)>=0)){
        unsigned winner=0;int best=-1;
        for(unsigned i=0;i<MODE_COUNT;++i){int votes=votesFor(GameMode(i));if(votes>best){best=votes;winner=i;}}
        if(validMode(modeVotes_[0]) && votesFor(GameMode(modeVotes_[0]))==best)winner=modeVotes_[0];
        chooseMode(GameMode(winner));
    }
    if(host && phase_==Phase::LoadMode){
        bool ready=true;for(int i=0;i<MAX_PLAYERS;++i)if(players[i].active && !(modeReadyMask_&(1u<<i)))ready=false;
        if(ready)start();
        else if(now_-modeLoadAt_>45000)abort("The mode could not reach every console. Please rejoin.");
    }
    if(state==State::Reveal && animatedResults() && playback_ && archive_){
        unsigned frame=displayedFrame();if(frame!=playbackFrame_ && archive_->view(chain,int(frame),previous)){playbackFrame_=uint8_t(frame);++revision;}
    }
}
void Session::resetArchive(){EntryKind kinds[MAX_ROUNDS]{};for(unsigned i=0;i<rounds();++i)kinds[i]=modeProgram_.rule(i).kind;archive_->reset(count,int(rounds()),kinds);}
bool Session::previewingReference()const{return (currentRule().flags&MemoryReference) && roundStarted_ && clockDifference(hostTime(),roundStart_+currentRule().previewMs)<0;}
int Session::previewSeconds()const{int32_t left=clockDifference(roundStart_+currentRule().previewMs,hostTime());return previewingReference() && left>0?int((uint32_t(left)+999)/1000):0;}
unsigned Session::displayedFrame()const{
    if(!playback_ || !animatedResults() || !rounds())return stage;
    int32_t elapsed=clockDifference(hostTime(),revealEpoch_);
    return (unsigned(stage)+(elapsed>0?unsigned(elapsed)/modeProgram_.frameMs():0))%rounds();
}
bool Session::togglePlayback(){
    if(!canNavigate() || !animatedResults())return false;
    unsigned frame=displayedFrame();playbackPreference_=!playbackPreference_;
    prepareReveal(chain,int(frame));return true;
}
}

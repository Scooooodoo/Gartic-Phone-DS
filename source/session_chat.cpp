#include "session.hpp"
#include "session_messages.hpp"
#include <algorithm>
#include <cstring>
#include <new>
namespace gp {
namespace {
bool validText(const uint8_t* text,unsigned size){
    if(!size || size>CHAT_LIMIT)return false;
    bool visible=false;
    for(unsigned i=0;i<size;++i){if(text[i]<32 || text[i]>126)return false;visible|=text[i]!=' ';}
    return visible;
}
}
const ChatMessage* Session::chatMessage(unsigned index)const{
    return chat_ && index<chat_->count?&chat_->messages[(chat_->first+index)%CHAT_HISTORY]:nullptr;
}
const ChatMessage* Session::chatById(uint32_t id)const{
    if(id)for(unsigned i=0;i<chatCount();++i)if(chatMessage(i)->id==id)return chatMessage(i);
    return nullptr;
}
ChatReaction Session::ownReaction(const ChatMessage& message)const{
    const uint32_t author=host?0:chatIdentity_;
    for(unsigned i=0;i<MAX_PLAYERS;++i)if(message.reactions[i]!=ChatReaction::None && message.reactionAuthors[i]==author)return message.reactions[i];
    return ChatReaction::None;
}
bool Session::applyChatReaction(uint32_t id,uint32_t author,ChatReaction reaction){
    auto* message=const_cast<ChatMessage*>(chatById(id));
    if(!message || unsigned(reaction)>CHAT_REACTIONS)return false;
    int at=-1,free=-1;
    for(unsigned i=0;i<MAX_PLAYERS;++i){
        if(message->reactions[i]==ChatReaction::None){if(free<0)free=int(i);}
        else if(message->reactionAuthors[i]==author){at=int(i);break;}
    }
    if(at<0 && reaction==ChatReaction::None)return true;
    if(at<0)at=free;
    // A room can have successive guests. Reclaim a departed guest's position
    // only when all eight reaction positions are occupied.
    if(at<0)for(unsigned i=0;i<MAX_PLAYERS;++i){
        const uint32_t identity=message->reactionAuthors[i];bool active=identity==0;
        for(unsigned p=1;p<MAX_PLAYERS;++p)if(players[p].active && peerChatIdentity_[players[p].endpoint]==identity)active=true;
        if(!active){at=int(i);break;}
    }
    if(at<0)return false;
    if(message->reactionAuthors[at]==author && message->reactions[at]==reaction)return true;
    message->reactionAuthors[at]=author;message->reactions[at]=reaction;
    unsigned used=0;
    for(unsigned i=0;i<MAX_PLAYERS;++i)if(message->reactions[i]!=ChatReaction::None){
        message->reactionAuthors[used]=message->reactionAuthors[i];message->reactions[used++]=message->reactions[i];
    }
    for(unsigned i=used;i<MAX_PLAYERS;++i){message->reactionAuthors[i]=0;message->reactions[i]=ChatReaction::None;}
    if(!++chat_->reactionSerial)++chat_->reactionSerial;
    message->reactionVersion=chat_->reactionSerial;++chat_->revision;++revision;return true;
}
bool Session::sendChatReaction(uint32_t message,ChatReaction reaction){
    if(!chatAvailable() || slot>=MAX_PLAYERS || !players[slot].active || !chatById(message) || unsigned(reaction)>CHAT_REACTIONS || reactionSending())return false;
    reactionFailed_=false;
    if(host)return applyChatReaction(message,0,reaction);
    if(!++chat_->reactionOutgoingId)++chat_->reactionOutgoingId;
    chat_->reactionOutgoingMessage=message;chat_->reactionOutgoing=reaction;chat_->reactionQueued=false;++revision;return true;
}
bool Session::receiveChatReaction(int peer,const uint8_t* data,size_t size){
    using namespace sessionwire;
    if(data[0]!=ReactionRequest && data[0]!=ReactionState && data[0]!=ReactionAck)return false;
    if(host){
        if(data[0]!=ReactionRequest || findSlot(peer)<1 || size!=8 || !read16(data+1) || !read32(data+3) || data[7]>CHAT_REACTIONS || !chat_)return true;
        const uint16_t request=read16(data+1);
        if(request!=chat_->reactionLastRequest[peer]){
            if(chat_->reactionLastRequest[peer] && int16_t(request-chat_->reactionLastRequest[peer])<=0)return true;
            const bool accepted=applyChatReaction(read32(data+3),peerChatIdentity_[peer],ChatReaction(data[7]));
            chat_->reactionLastRequest[peer]=request;
            if(accepted)chat_->reactionAckAccepted|=uint16_t(1u<<peer);else chat_->reactionAckAccepted&=uint16_t(~(1u<<peer));
        }
        chat_->reactionAck[peer]=request;chat_->reactionAckPending|=uint16_t(1u<<peer);
    }else if(peer==0 && chat_){
        if(data[0]==ReactionAck && size==4 && read16(data+1)==chat_->reactionOutgoingId && data[3]<=1){
            chat_->reactionOutgoingMessage=0;chat_->reactionQueued=false;reactionFailed_=!data[3];++revision;
        }else if(data[0]==ReactionState && size>=10 && data[9]<=MAX_PLAYERS && size==10u+5u*data[9] && read32(data+1) && read32(data+5)){
            auto* message=const_cast<ChatMessage*>(chatById(read32(data+1)));const uint32_t version=read32(data+5);
            if(!message || (message->reactionVersion && int32_t(version-message->reactionVersion)<=0))return true;
            for(unsigned i=0;i<data[9];++i){const unsigned at=10+i*5;
                if(!data[at+4] || data[at+4]>CHAT_REACTIONS)return true;
                for(unsigned j=0;j<i;++j)if(read32(data+10+j*5)==read32(data+at))return true;
            }
            std::fill_n(message->reactions,MAX_PLAYERS,ChatReaction::None);
            std::fill_n(message->reactionAuthors,MAX_PLAYERS,0u);
            for(unsigned i=0;i<data[9];++i){message->reactionAuthors[i]=read32(data+10+i*5);message->reactions[i]=ChatReaction(data[14+i*5]);}
            message->reactionVersion=version;++chat_->revision;++revision;
        }
    }
    return true;
}
bool Session::serviceReactionHost(int peer){
    if(!chat_)return false;
    using namespace sessionwire;
    if(chat_->reactionAckPending&(1u<<peer)){
        message_[0]=ReactionAck;write16(message_+1,chat_->reactionAck[peer]);message_[3]=(chat_->reactionAckAccepted>>peer)&1;
        if(send(peer,4))chat_->reactionAckPending&=uint16_t(~(1u<<peer));
        return true;
    }
    if(!chatAvailable())return false;
    const ChatMessage* next=nullptr;
    for(unsigned i=0;i<chatCount();++i){const auto* entry=chatMessage(i);
        if(!entry->reactionVersion || (chat_->reactionSent[peer] && int32_t(entry->reactionVersion-chat_->reactionSent[peer])<=0))continue;
        if(!next || int32_t(entry->reactionVersion-next->reactionVersion)<0)next=entry;
    }
    if(!next)return false;
    message_[0]=ReactionState;write32(message_+1,next->id);write32(message_+5,next->reactionVersion);unsigned count=0;
    for(unsigned i=0;i<MAX_PLAYERS;++i)if(next->reactions[i]!=ChatReaction::None){
        write32(message_+10+count*5,next->reactionAuthors[i]);message_[14+count*5]=uint8_t(next->reactions[i]);++count;
    }
    message_[9]=uint8_t(count);
    if(send(peer,10+count*5))chat_->reactionSent[peer]=next->reactionVersion;
    return true;
}
bool Session::serviceReactionClient(){
    if(!reactionSending() || !chatAvailable() || (chat_->reactionQueued && now_-chat_->reactionRequestAt<3000))return false;
    message_[0]=sessionwire::ReactionRequest;write16(message_+1,chat_->reactionOutgoingId);write32(message_+3,chat_->reactionOutgoingMessage);message_[7]=uint8_t(chat_->reactionOutgoing);
    if(send(0,8)){chat_->reactionQueued=true;chat_->reactionRequestAt=now_;}
    return true;
}
bool Session::appendChat(uint32_t id,uint32_t author,uint32_t photoId,uint16_t request,const char* name,const char* text){
    if(!chat_)chat_=new(std::nothrow) ChatRoom;
    if(!chat_)return false;
    unsigned at=(chat_->first+chat_->count)%CHAT_HISTORY;
    if(chat_->count==CHAT_HISTORY){at=chat_->first;chat_->first=uint8_t((chat_->first+1)%CHAT_HISTORY);}
    else ++chat_->count;
    auto& entry=chat_->messages[at];entry=ChatMessage{};entry.id=id;entry.author=author;entry.photoId=photoId;entry.request=request;
    std::strncpy(entry.name,name,NAME_LIMIT);entry.name[NAME_LIMIT]=0;
    std::strncpy(entry.text,text,CHAT_LIMIT);entry.text[CHAT_LIMIT]=0;chat_->serial=id;++chat_->revision;++revision;
    updateChatIcons();return true;
}
bool Session::sendChat(const char* text){
    if(!chatAvailable() || !text || slot>=MAX_PLAYERS || !players[slot].active)return false;
    size_t n=0;while(n<=CHAT_LIMIT && text[n])++n;
    if(!validText(reinterpret_cast<const uint8_t*>(text),unsigned(n)))return false;
    if(!chat_)chat_=new(std::nothrow) ChatRoom;
    if(!chat_ || chat_->outgoing[0])return false;
    chatFailed_=false;
    if(host){uint32_t id=chat_->serial+1;if(!id)id=1;return appendChat(id,0,players[0].photoId,0,players[0].name,text);}
    if(!++chat_->outgoingId)++chat_->outgoingId;
    std::memcpy(chat_->outgoing,text,n+1);chat_->queued=false;return true;
}
bool Session::receiveChat(int peer,const uint8_t* data,size_t size){
    if(receiveChatReaction(peer,data,size))return true;
    using namespace sessionwire;
    if(data[0]!=ChatRequest && data[0]!=ChatEntry && data[0]!=ChatAck)return false;
    if(host){
        int s=findSlot(peer);
        if(data[0]!=ChatRequest || s<1 || size<5 || size!=4u+data[3] || !read16(data+1) || !validText(data+4,data[3]))return true;
        if(!chat_)chat_=new(std::nothrow) ChatRoom;
        if(!chat_){uint8_t no[]={ChatAck,data[1],data[2],0};transport.queue(peer,no,sizeof(no),now_);return true;}
        uint16_t request=read16(data+1);bool accepted=true;
        if(request!=chat_->lastRequest[peer]){
            if(chat_->lastRequest[peer] && int16_t(request-chat_->lastRequest[peer])<=0)return true;
            char text[CHAT_LIMIT+1]{};std::memcpy(text,data+4,data[3]);
            uint32_t id=chat_->serial+1;if(!id)id=1;
            accepted=appendChat(id,peerChatIdentity_[peer],players[s].photoId,request,players[s].name,text);
            if(accepted)chat_->lastRequest[peer]=request;
        }
        chat_->ack[peer]=request;chat_->ackPending|=uint16_t(1u<<peer);
        if(accepted)chat_->ackAccepted|=uint16_t(1u<<peer);else chat_->ackAccepted&=uint16_t(~(1u<<peer));
    }else if(peer==0){
        if(data[0]==ChatAck && size==4 && chat_ && read16(data+1)==chat_->outgoingId && data[3]<=1){
            chat_->outgoing[0]=0;chat_->queued=false;chatFailed_=!data[3];++revision;
        }else if(data[0]==ChatEntry && size>=28 && size==27u+data[26] && read32(data+1) && read32(data+9) && validText(data+27,data[26])){
            uint32_t id=read32(data+1);if(chat_ && chat_->serial && int32_t(id-chat_->serial)<=0)return true;
            char name[NAME_LIMIT+1]{},text[CHAT_LIMIT+1]{};
            for(unsigned i=0;i<NAME_LIMIT;++i){if(!data[15+i])break;if(data[15+i]<32 || data[15+i]>126)return true;name[i]=char(data[15+i]);}
            if(!name[0])return true;
            std::memcpy(text,data+27,data[26]);appendChat(id,read32(data+5),read32(data+9),read16(data+13),name,text);
        }
    }
    return true;
}
bool Session::serviceChatHost(int player){
    if(!chat_)return false;
    using namespace sessionwire;int peer=players[player].endpoint;
    if(chat_->ackPending&(1u<<peer)){
        message_[0]=ChatAck;write16(message_+1,chat_->ack[peer]);message_[3]=(chat_->ackAccepted>>peer)&1;
        if(send(peer,4))chat_->ackPending&=uint16_t(~(1u<<peer));
        return true;
    }
    if(!chatAvailable() || !chat_->count)return serviceReactionHost(peer);
    const auto* oldest=chatMessage(0);uint32_t next=chat_->next[peer];
    if(!next || int32_t(next-oldest->id)<0)next=oldest->id;
    for(unsigned i=0;i<chat_->count;++i){const auto& entry=*chatMessage(i);if(int32_t(entry.id-next)<0)continue;
        message_[0]=ChatEntry;write32(message_+1,entry.id);write32(message_+5,entry.author);write32(message_+9,entry.photoId);write16(message_+13,entry.request);
        std::memcpy(message_+15,entry.name,NAME_LIMIT+1);size_t n=std::strlen(entry.text);message_[26]=uint8_t(n);std::memcpy(message_+27,entry.text,n);
        if(send(peer,27+n))chat_->next[peer]=entry.id+1;
        return true;
    }
    return serviceReactionHost(peer);
}
bool Session::serviceChatClient(){
    if(!chat_ || !chatAvailable() || !chat_->outgoing[0] || (chat_->queued && now_-chat_->requestAt<3000))return serviceReactionClient();
    message_[0]=sessionwire::ChatRequest;write16(message_+1,chat_->outgoingId);
    size_t n=std::strlen(chat_->outgoing);message_[3]=uint8_t(n);std::memcpy(message_+4,chat_->outgoing,n);
    if(send(0,4+n)){chat_->queued=true;chat_->requestAt=now_;}
    return true;
}
void Session::updateChatIcons(){
    if(!chat_)return;
    for(unsigned i=0;i<chat_->count;++i){auto& entry=chat_->messages[(chat_->first+i)%CHAT_HISTORY];if(entry.iconReady)continue;
        const MiiPhoto* photo=nullptr;
        for(unsigned p=0;p<MAX_PLAYERS;++p)if(photoHave_[p] && players[p].photoId==entry.photoId){photo=&photos_[p];break;}
        if(!photo)for(unsigned p=0;p<6;++p)if(presetPhotoId(p)==entry.photoId){photo=&presetPhoto(p);break;}
        if(!photo)continue;
        const auto r=photoHeadRegion(*photo);unsigned extent=std::max(r.width,r.height);if(!extent)continue;
        const unsigned width=CHAT_ICON*r.width/extent,height=CHAT_ICON*r.height/extent;if(!width || !height)continue;
        const unsigned left=CHAT_ICON/2-width/2,top=CHAT_ICON/2-height/2;
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x)
            entry.icon[(top+y)*CHAT_ICON+left+x]=photo->pixels[(r.y+(2*y+1)*r.height/(2*height))*MII_PHOTO_WIDTH+r.x+(2*x+1)*r.width/(2*width)];
        entry.iconReady=true;
    }
}
}

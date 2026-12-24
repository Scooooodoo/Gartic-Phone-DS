#pragma once
#include "core.hpp"
namespace gp {
constexpr unsigned CHAT_LIMIT=96,CHAT_HISTORY=16,CHAT_ICON=14;
// Append values to retain the existing on-wire reaction IDs.
enum class ChatReaction : uint8_t { None, ThumbsUp, ThumbsDown, Haha, Heart, MiddleFinger };
constexpr unsigned CHAT_REACTIONS=unsigned(ChatReaction::MiddleFinger);
struct ChatMessage {
    uint32_t id=0,author=0,photoId=0;
    uint16_t request=0;
    char name[NAME_LIMIT+1]{},text[CHAT_LIMIT+1]{};
    uint8_t icon[CHAT_ICON*CHAT_ICON]{};
    bool iconReady=false;
    uint32_t reactionVersion=0,reactionAuthors[MAX_PLAYERS]{};
    ChatReaction reactions[MAX_PLAYERS]{};
};
inline unsigned reactionCount(const ChatMessage& message,ChatReaction reaction){
    unsigned count=0;for(auto value:message.reactions)count+=value==reaction;return count;
}
inline bool hasReactions(const ChatMessage& message){for(auto value:message.reactions)if(value!=ChatReaction::None)return true;return false;}
struct ChatRoom {
    ChatMessage messages[CHAT_HISTORY];
    uint32_t serial=0,next[16]{},requestAt=0;
    uint16_t lastRequest[16]{},ack[16]{},outgoingId=0;
    uint16_t ackPending=0,ackAccepted=0;
    char outgoing[CHAT_LIMIT+1]{};
    uint8_t count=0,first=0;
    bool queued=false;
    uint32_t revision=0,reactionSerial=0,reactionSent[16]{},reactionRequestAt=0,reactionOutgoingMessage=0;
    uint16_t reactionLastRequest[16]{},reactionAck[16]{},reactionOutgoingId=0;
    uint16_t reactionAckPending=0,reactionAckAccepted=0;
    ChatReaction reactionOutgoing=ChatReaction::None;
    bool reactionQueued=false;
};
}

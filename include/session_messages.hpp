#pragma once
#include "core.hpp"
namespace gp::sessionwire {
enum Message : uint8_t { Hello=1,Lobby=2,Ready=3,Task=4,TaskReady=5,Commit=6,
    Submission=7,Accepted=8,Status=9,RevealReady=11,RevealCommit=12,Return=13,
    Abort=14,Heartbeat=15,Leave=16,CacheBegin=17,CacheEntry=18,CacheReady=19,
    ClockProbe=20,ClockResponse=21,ClockConfirmed=22,PhotoRequest=23,PhotoUpload=24,
    PhotoData=25,PhotoAck=26,ModeState=27,VoteCast=28,ModeRequest=29,ModePayload=30,ModeReady=31,ChatRequest=32,ChatEntry=33,ChatAck=34,SignalReport=35,
    ReactionRequest=36,ReactionState=37,ReactionAck=38 };
constexpr uint32_t SIGNAL_EXPIRY_MS=6000;
constexpr uint8_t COMPRESSED_IMAGE=0x80;
constexpr size_t HELLO_TAG=NAME_LIMIT+7,HELLO_BYTES=HELLO_TAG+8,PLAYER_BYTES=NAME_LIMIT+7;
constexpr size_t LOBBY_HEADER_BYTES=16,LOBBY_BYTES=LOBBY_HEADER_BYTES+MAX_PLAYERS*PLAYER_BYTES,MODE_STATE_BYTES=28;
}

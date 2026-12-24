// Run the actual vendored ARM9 multiplayer dispatcher with simulated locks.
// This tests framing and lock release; it does not emulate the WiFi hardware.
#include <stdio.h>
#include <nds.h>
#include <dswifi9.h>
#include "arm9/ntr/multiplayer.h"
#include "common/wifi_shared.h"
#include "common/ieee_defs.h"
#include "common/mac_addresses.h"
#include "common/spinlock.h"
static Wifi_MainStruct shared;
volatile Wifi_MainStruct *WifiData=&shared;
const u16 wifi_reply_mac[]={0x0903,0x00bf,0x1000};
const u16 wifi_cmd_mac[]={0x0903,0x00bf,0};
const u16 wifi_ack_mac[]={0x0903,0x00bf,0x0300};
const u16 wifi_broadcast_addr[]={0xffff,0xffff,0xffff};
static int depth=0,calls=0,peer=0,length=0;
static u32 base=0;
int enterCriticalSection(void){int old=depth;depth++;return old;}
void leaveCriticalSection(int old){assert(depth==old+1);depth=old;}
u32 SLasm_Acquire(volatile u32* p,u32 owner){assert(depth && !*p);*p=owner;return SPINLOCK_OK;}
u32 SLasm_Release(volatile u32* p,u32 owner){assert(depth && *p==owner);*p=0;return SPINLOCK_OK;}
static void received(Wifi_MPPacketType type,int aid,int address,int size){
    assert(type==WIFI_MPTYPE_REPLY);calls++;peer=aid;base=(u32)address;length=size;
}
static void unlocked(void){assert(depth==0 && !shared.clients.spinlock);}
int main(void){
    shared.curLibraryMode=DSWIFI_MULTIPLAYER_HOST;shared.curMaxClients=1;
    shared.clients.list[0].state=WIFI_CLIENT_ASSOCIATED;
    shared.clients.list[0].association_id=1;
    shared.cmdStarted=7;shared.cmdCompleted=6;shared.cmdFailed=2;
    shared.cmdLastStatus=1;shared.cmdLastMissing=0;
    u32 command_stats[5];Wifi_MultiplayerGetCommandStats(command_stats);
    assert(command_stats[0]==7 && command_stats[1]==6 && command_stats[2]==2);
    assert(command_stats[3]==1 && command_stats[4]==0);
    u16 mac[]={0x0202,0x0403,0x0605};
    memcpy(shared.clients.list[0].macaddr,mac,6);
    u16 out[3];
    for(int aid=-1;aid<=16;++aid){
        assert(Wifi_MultiplayerClientGetMacFromAID(aid,out)==(aid==1));unlocked();
        assert(Wifi_MultiplayerClientMatchesMacAndAID(aid,mac)==(aid==1));unlocked();
    }
    assert(!Wifi_MultiplayerClientMatchesMacAndAID(1,NULL));unlocked();
    _Alignas(4) u8 packet[38]={0};
    IEEE_DataFrameHeader* ieee=(void*)packet;
    ieee->frame_control=TYPE_DATA_CF_ACK|FC_TO_DS;
    memcpy(ieee->addr_2,mac,6);memcpy(ieee->addr_3,wifi_reply_mac,6);
    packet[24]=4;packet[25]=1;packet[26]=7; // Stock response omits SDK AID byte.
    Wifi_MultiplayerFromClientSetPacketHandler(received);
    Wifi_MultiplayerDownloadReceiverMode(true);
    assert(shared.reqFlags & WFLAG_REQ_DOWNLOADPLAY_RX);unlocked();
    assert(shared.reqFlags & WFLAG_REQ_DOWNLOADPLAY_BOOT);
    Wifi_MultiplayerDownloadReceiverBootTiming(false);
    assert((shared.reqFlags & WFLAG_REQ_DOWNLOADPLAY_RX) && !(shared.reqFlags & WFLAG_REQ_DOWNLOADPLAY_BOOT));unlocked();
    Wifi_MultiplayerDownloadReceiverBootTiming(true);
    assert(shared.reqFlags & WFLAG_REQ_DOWNLOADPLAY_BOOT);unlocked();
    Wifi_MultiplayerHandlePacketFromClient(packet,sizeof(packet));
    assert(calls==1 && peer==1 && base==(u32)(uintptr_t)(packet+24) && length==14);unlocked();
    ieee->frame_control=TYPE_CF_ACK|FC_TO_DS;
    Wifi_MultiplayerHandlePacketFromClient(packet,24);
    assert(calls==2 && length==0 && peer==1);unlocked();
    // Ignore unrelated, truncated and payload-carrying empty frame types.
    packet[10]^=1;Wifi_MultiplayerHandlePacketFromClient(packet,24);assert(calls==2);unlocked();
    packet[10]^=1;
    Wifi_MultiplayerHandlePacketFromClient(packet,23);assert(calls==2);unlocked();
    Wifi_MultiplayerHandlePacketFromClient(packet,26);assert(calls==2);unlocked();
    ieee->frame_control=TYPE_DATA_CF_ACK|FC_TO_DS;
    packet[10]^=1;Wifi_MultiplayerHandlePacketFromClient(packet,sizeof(packet));assert(calls==2);unlocked();
    packet[10]^=1;shared.clients.list[0].state=WIFI_CLIENT_DISCONNECTED;
    Wifi_MultiplayerHandlePacketFromClient(packet,sizeof(packet));assert(calls==2);unlocked();
    shared.clients.list[0].state=WIFI_CLIENT_ASSOCIATED;
    Wifi_MultiplayerDownloadReceiverMode(false);
    assert(!(shared.reqFlags & WFLAG_REQ_DOWNLOADPLAY_RX));unlocked();
    assert(!(shared.reqFlags & WFLAG_REQ_DOWNLOADPLAY_BOOT));
    Wifi_MultiplayerDownloadReceiverBootTiming(true);
    assert(!(shared.reqFlags & WFLAG_REQ_DOWNLOADPLAY_BOOT));unlocked();
    ieee->frame_control=TYPE_CF_ACK|FC_TO_DS;
    Wifi_MultiplayerHandlePacketFromClient(packet,24);assert(calls==2);unlocked();
    ieee->frame_control=TYPE_DATA_CF_ACK|FC_TO_DS;
    Wifi_MultiplayerHandlePacketFromClient(packet,sizeof(packet));assert(calls==2);unlocked(); // Invalid SDK AID=4.
    packet[24]=1;Wifi_MultiplayerHandlePacketFromClient(packet,sizeof(packet));
    assert(calls==3 && base==(u32)(uintptr_t)(packet+26) && length==12);unlocked(); // SDK header is 26 bytes.
    puts("PASS actual DSWiFi dispatcher: stock REPLY source MAC, ordinary framing, invalid client IDs release locks and interrupts");
    Wifi_DownloadPlayTxInfo tx={0};
    shared.downloadTxPending=2;shared.downloadTxCompleted=7;shared.downloadTxRetries=11;
    shared.downloadTxFailed=3;shared.downloadTxResult=0x40005;
    Wifi_DownloadPlayGetTxInfo(&tx);Wifi_DownloadPlayGetTxInfo(NULL);
    assert(tx.pending==2 && tx.completed==7 && tx.retries==11 && tx.failed==3 && tx.result==0x40005);
    assert(!Wifi_DownloadPlayTxDrained());shared.downloadTxPending=0;
    shared.txbufWrite=80;assert(!Wifi_DownloadPlayTxDrained());
    shared.txbufRead=80;assert(Wifi_DownloadPlayTxDrained());
    puts("PASS actual ARM9 Download Play telemetry and drain check require both terminal completion and an empty queue");
}

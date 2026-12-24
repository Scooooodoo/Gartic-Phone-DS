// Execute the actual ARM7 CMD setup with register/MAC RAM substitutes.
// No RF transmission or hardware timing is emulated by this check.
#include <stdio.h>
#include <string.h>
#include <nds.h>
#include "arm7/ntr/registers.h"
static u16 registers[0x1000],mac[0x1000];
#undef WIFI_REG
#define WIFI_REG(offset) registers[((offset)&0x1fff)/2]
#undef W_MACMEM
#define W_MACMEM(offset) mac[((offset)&0x1fff)/2]
#include "arm7/ntr/tx_queue.c"
static Wifi_MainStruct shared;
volatile Wifi_MainStruct* WifiData=&shared;
int main(void){
    shared.curCmdDataSize=532;shared.curReplyDataSize=38;
    shared.clients.num_connected=1;shared.clients.aid_mask=3;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_IEEE_FRAME_SIZE)=38;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE+2)=0xfffe;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE)=0;
    assert(Wifi_TxArm9QueueFlushByCmd()==1);
    u32 ieee=MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE;
    printf("CMD polling mask: %04x\n",W_MACMEM(ieee+HDR_DATA_MAC_SIZE+2));fflush(stdout);
    assert(W_MACMEM(ieee+HDR_DATA_MAC_SIZE+2)==2);
    assert(W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_CLIENT_BITS)==2);
    assert(W_CMD_REPLYTIME==38*4+0xd2);
    assert(W_CMD_COUNT==0x180+((0x388+W_CMD_REPLYTIME+38*4+0x60+0x32)>>3));
    assert(W_CMD_TOTALTIME==0xf0+(W_CMD_REPLYTIME+10));
    assert(W_MACMEM(ieee+HDR_DATA_DURATION)==W_CMD_TOTALTIME);
    // Authenticated-but-not-associated entries must not reserve reply slots.
    shared.clients.num_connected=7;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE+2)=0xfffe;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE)=0;
    assert(Wifi_TxArm9QueueFlushByCmd()==1);
    assert(W_CMD_TOTALTIME==0xf0+(W_CMD_REPLYTIME+10));
    // Test the full maximum associated mask too; bit zero remains host-only.
    shared.clients.aid_mask=0xffff;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE+2)=0xfffe;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE)=0;
    assert(Wifi_TxArm9QueueFlushByCmd()==1);
    assert(W_MACMEM(ieee+HDR_DATA_MAC_SIZE+2)==0xfffe);
    assert(W_CMD_TOTALTIME==0xf0+(W_CMD_REPLYTIME+10)*15);
    shared.clients.aid_mask=1;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE+2)=0xfffe;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE)=0;
    assert(Wifi_TxArm9QueueFlushByCmd()==1);
    assert(W_MACMEM(ieee+HDR_DATA_MAC_SIZE+2)==0);
    assert(W_CMD_TOTALTIME==0xf0);
    assert(shared.cmdStarted==4 && !shared.cmdCompleted && !shared.cmdFailed);
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_STATUS)=5;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_CLIENT_BITS)=2;
    W_MACMEM(ieee+HDR_DATA_FRAME_CONTROL)=TYPE_DATA_CF_POLL|FC_FROM_DS;
    shared.clients.aid_mask=3;W_TX_RETRYLIMIT=1;
    Wifi_Intr_MultiplayCmdDone();
    assert(shared.cmdStarted==5 && shared.cmdCompleted==1 && shared.cmdFailed==1);
    assert(shared.cmdLastStatus==5 && shared.cmdLastMissing==2);
    assert(W_TX_RETRYLIMIT==0);
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_STATUS)=1;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_CLIENT_BITS)=0;
    Wifi_Intr_MultiplayCmdDone();
    assert(shared.cmdStarted==5 && shared.cmdCompleted==2 && shared.cmdFailed==1);
    assert(shared.cmdLastStatus==1 && !shared.cmdLastMissing);

    // Independent stock Download Station capture: one WMB guest, a 38-byte
    // reply frame, 0x0106-us slot and 0x0200-us aggregate CMD duration. The
    // previous generic timing used 0x016A here and stalled the stock receiver.
    shared.reqFlags=WFLAG_REQ_DOWNLOADPLAY_RX | WFLAG_REQ_DOWNLOADPLAY_BOOT;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE+2)=0xfffe;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE)=0;
    assert(Wifi_TxArm9QueueFlushByCmd()==1);
    assert(W_CMD_REPLYTIME==0x0106);
    assert(W_CMD_TOTALTIME==0x0200);
    assert(W_MACMEM(ieee+HDR_DATA_MAC_SIZE)==0x0106);
    assert(W_MACMEM(ieee+HDR_DATA_MAC_SIZE+2)==2);
    assert(W_MACMEM(ieee+HDR_DATA_DURATION)==0x0200);
    assert(W_CMD_COUNT==0x180+((0x388+0x0106+38*4+0x60+0x32)>>3));
    // Download Station retains stock RX filters but needs normal SDK timing.
    shared.reqFlags=WFLAG_REQ_DOWNLOADPLAY_RX;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE+2)=0xfffe;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE)=0;
    assert(Wifi_TxArm9QueueFlushByCmd()==1);
    assert(W_CMD_REPLYTIME==0x016a && W_CMD_TOTALTIME==0x0264);
    // The installed game's framing retains the normal SDK budget too.
    shared.reqFlags=0;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE+2)=0xfffe;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_SIZE+HDR_DATA_MAC_SIZE)=0;
    assert(Wifi_TxArm9QueueFlushByCmd()==1);
    assert(W_CMD_REPLYTIME==0x016a);
    assert(W_CMD_TOTALTIME==0x0264);
    // A shared packet targets a subset of associated receivers. Immutable
    // per-frame timing survives global mode changes and partial failure.
    shared.clients.aid_mask=0xff;shared.reqFlags=0;
    W_MACMEM(ieee+HDR_DATA_MAC_SIZE+2)=0x0a;W_MACMEM(ieee+HDR_DATA_MAC_SIZE)=0x0106;
    assert(Wifi_TxArm9QueueFlushByCmd()==1);
    assert(W_MACMEM(ieee+HDR_DATA_MAC_SIZE+2)==0x0a && W_CMD_REPLYTIME==0x0106);
    assert(W_CMD_TOTALTIME==0xf0+(0x0106+10)*2);
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_CLIENT_BITS)=8; // Missing only guest three.
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_STATUS)=5;W_TX_RETRYLIMIT=1;
    Wifi_Intr_MultiplayCmdDone();assert(W_MACMEM(ieee+HDR_DATA_MAC_SIZE+2)==0x0a);
    shared.clients.aid_mask=0x07; // Guest three disconnects; no unrelated guests added.
    assert(Wifi_TxArm9QueueFlushByCmd()==1);
    assert(W_MACMEM(ieee+HDR_DATA_MAC_SIZE+2)==2 && W_CMD_REPLYTIME==0x0106);
    puts("PASS actual ARM7 queued recipient masks, independent reply slots and timing survive retries and disconnects");
    puts("PASS actual ARM7 CMD polls only associated guest AIDs and allocates matching reply slots");
    puts("PASS firmware timing matches the station capture; station/game timing is restored without losing stock RX filters");
}

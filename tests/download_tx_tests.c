// Execute the actual ARM9 queue writer; inspect the two queued frames rather
// than substituting the API whose receiver mask is under test.
#include <stdio.h>
#include "arm9/ntr/rx_tx_queue.c"
static Wifi_MainStruct shared;
volatile Wifi_MainStruct *WifiData=&shared;
const u16 wifi_cmd_mac[]={0x0903,0x00bf,0};
const u16 wifi_reply_mac[]={0x0903,0x00bf,0x1000};
static bool full=false;
int enterCriticalSection(void){return 0;}
void leaveCriticalSection(int old){assert(old==0);}
void Wifi_CallSyncHandler(void){}
int Wifi_TxBufferAllocBuffer(size_t size){
    assert(size<sizeof(shared.txbufData));
    return full?-1:(int)shared.txbufWrite;
}
int main(void){
    const u8 payload[6]={1,17,1,0,0x0a,0};
    assert(Wifi_MultiplayerHostCmdTxFrameTo(payload,sizeof(payload),0x0b,0x0106)==0);
    const u8* bytes=(const u8*)shared.txbufData;
    const TxMultiplayerHostIeeeDataFrame* boot=(const void*)(bytes+4);
    assert(boot->client_bits==0x0a && boot->client_time==0x0106);
    assert(memcmp(bytes+4+sizeof(*boot),payload,sizeof(payload))==0);
    assert(boot->ieee.frame_control==(TYPE_DATA_CF_POLL|FC_FROM_DS));
    u32 next=shared.txbufWrite;
    assert(Wifi_MultiplayerHostCmdTxFrameTo(payload,sizeof(payload),0x04,0x016a)==0);
    const TxMultiplayerHostIeeeDataFrame* station=(const void*)(bytes+next+4);
    assert(station->client_bits==4 && station->client_time==0x016a);
    // Queuing station traffic cannot change the older bootstrap policy.
    assert(boot->client_bits==0x0a && boot->client_time==0x0106);
    next=shared.txbufWrite;full=true;
    assert(Wifi_MultiplayerHostCmdTxFrameTo(payload,sizeof(payload),2,0x0106)<0 && shared.txbufWrite==next);
    full=false;
    assert(Wifi_MultiplayerHostCmdTxFrameTo(payload,sizeof(payload),1,0)<0);
    assert(Wifi_MultiplayerHostCmdTxFrameTo(NULL,sizeof(payload),2,0)<0);
    assert(Wifi_MultiplayerHostCmdTxFrameTo(payload,501,2,0)<0);
    assert(Wifi_MultiplayerHostCmdTxFrame(payload,sizeof(payload))==0);
    const TxMultiplayerHostIeeeDataFrame* game=(const void*)(bytes+next+4);
    assert(game->client_bits==0xfffe && game->client_time==0);
    puts("PASS actual ARM9 queue stores independent recipient/timing policy per frame, preserves bytes and ordinary game polling, and rejects invalid/full sends");
    shared.clients.curClientAID=7;
    next=shared.txbufWrite;
    assert(Wifi_MultiplayerClientReplyTxFrameNative(payload,sizeof(payload))==0);
    const TxMultiplayerClientIeeeDataFrame* native=(const void*)(bytes+next+4);
    const size_t native_header=sizeof(Wifi_TxHeader)+sizeof(IEEE_DataFrameHeader);
    assert(native->ieee.frame_control==(TYPE_DATA_CF_ACK|FC_TO_DS));
    assert(native->tx.tx_length==sizeof(IEEE_DataFrameHeader)+sizeof(payload)+4);
    assert(memcmp(bytes+next+4+native_header,payload,sizeof(payload))==0);
    next=shared.txbufWrite;
    assert(Wifi_MultiplayerClientReplyTxFrame(payload,sizeof(payload))==0);
    const TxMultiplayerClientIeeeDataFrame* normal=(const void*)(bytes+next+4);
    assert(normal->client_aid==7 && memcmp(bytes+next+4+sizeof(*normal),payload,sizeof(payload))==0);
    next=shared.txbufWrite;
    assert(Wifi_MultiplayerClientReplyTxFrameNative(NULL,6)<0);
    assert(Wifi_MultiplayerClientReplyTxFrameNative(payload,0)<0);
    assert(Wifi_MultiplayerClientReplyTxFrameNative(payload,513)<0);
    full=true;assert(Wifi_MultiplayerClientReplyTxFrameNative(payload,6)<0);
    assert(shared.txbufWrite==next);
    puts("PASS actual ARM9 native reply omits private AID/padding, preserves the native port bytes and FCS sizing, rejects bad/full sends, and leaves normal guest replies unchanged");
    memset(&shared,0,sizeof(shared));full=false;
    shared.curMode=shared.reqMode=WIFIMODE_ACCESSPOINT;
    shared.reqFlags=WFLAG_REQ_DOWNLOADPLAY_RX;
    assert(Wifi_DownloadPlayCmdTxFrameTo(payload,6,2,0x0106)==0);
    assert(shared.downloadTxPending==1);
    assert((read_u32(bytes)&(WFLAG_SEND_AS_CMD|WFLAG_SEND_DOWNLOAD))==(WFLAG_SEND_AS_CMD|WFLAG_SEND_DOWNLOAD));
    next=shared.txbufWrite;
    for(unsigned i=0;i<1000;++i)assert(Wifi_DownloadPlayCmdTxFrameTo(payload,6,2,0x0106)==-2);
    assert(shared.txbufWrite==next && !shared.stats[WSTAT_TXQUEUEDREJECTED]);
    shared.txbufRead=shared.txbufWrite;
    assert(Wifi_DownloadPlayCmdTxFrameTo(payload,6,2,0x0106)==-2);
    shared.downloadTxPending=2;
    assert(Wifi_DownloadPlayCmdTxFrameTo(payload,6,2,0x0106)==-2);
    shared.downloadTxPending=0;
    assert(Wifi_DownloadPlayCmdTxFrameTo(payload,6,2,0x016a)==0);
    puts("PASS actual ARM9 Download Play producer allows one unfinished command and backpressures 1000 extra attempts without flooding or queue rejections");
    shared.downloadTxPending=0;shared.txbufRead=shared.txbufWrite;
    next=shared.txbufWrite;shared.reqMode=WIFIMODE_NORMAL;
    assert(Wifi_DownloadPlayCmdTxFrameTo(payload,6,2,0x016a)==-1);
    shared.reqMode=WIFIMODE_ACCESSPOINT;shared.reqFlags=0;
    assert(Wifi_DownloadPlayCmdTxFrameTo(payload,6,2,0x016a)==-1);
    shared.reqFlags=WFLAG_REQ_DOWNLOADPLAY_RX;full=true;
    assert(Wifi_DownloadPlayCmdTxFrameTo(payload,6,2,0x016a)==-1);
    assert(!shared.downloadTxPending && shared.txbufWrite==next);
    puts("PASS actual ARM9 Download Play cancellation mode and failed allocation cannot claim a transmit credit");
}

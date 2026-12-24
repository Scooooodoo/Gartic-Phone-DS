// Execute the production ARM7 sampler with MAC RAM substituted.
#include <stdio.h>
#include <nds.h>
#include "arm7/ntr/signal.c"
#include "arm7/ntr/ieee_802_11/process.c"
static Wifi_MainStruct shared;
volatile Wifi_MainStruct *WifiData=&shared;
const u16 wifi_cmd_mac[3]={0x0903,0x00bf,0};
const u16 wifi_reply_mac[3]={0x0903,0x00bf,0x1000};
static u16 packet[48];static int locked;
int enterCriticalSection(void){assert(!locked);return locked++;}
void leaveCriticalSection(int old){assert(locked && !old);locked=old;}
u16 Wifi_MACReadHWord(u32 base,u32 offset){assert(!base && offset+2<=sizeof(packet));return packet[offset/2];}
void Wifi_MACRead(u16* out,u32 base,u32 offset,int size){assert(!base && size>=0 && offset+size<=sizeof(packet));memcpy(out,(u8*)packet+offset,size);}
void Wifi_ProcessBeaconOrProbeResponse(Wifi_RxHeader *h,int b){(void)h;(void)b;}
void Wifi_ProcessAssocResponse(Wifi_RxHeader *h,int b){(void)h;(void)b;}
void Wifi_MPHost_ProcessAssocRequest(Wifi_RxHeader *h,int b){(void)h;(void)b;}
void Wifi_ProcessAuthentication(Wifi_RxHeader *h,int b){(void)h;(void)b;}
void Wifi_ProcessDeauthentication(Wifi_RxHeader *h,int b){(void)h;(void)b;}
void Wifi_MPHost_ProcessAuthentication(Wifi_RxHeader *h,int b){(void)h;(void)b;}
void Wifi_MPHost_ProcessDeauthentication(Wifi_RxHeader *h,int b){(void)h;(void)b;}
static void receive(unsigned aid,unsigned strength,u16 type){
    memset(packet,0,sizeof(packet));Wifi_RxHeader *rx=(void*)packet;
    rx->byteLength=24;rx->rssi_=(u16)(strength*4+2)<<8|254;
    IEEE_DataFrameHeader *ieee=(void*)((u8*)packet+HDR_RX_SIZE);ieee->frame_control=type;
    memcpy(ieee->addr_1,shared.MacAddr,6);memcpy(ieee->addr_2,shared.clients.list[aid-1].macaddr,6);
    memcpy(ieee->addr_3,(type&FC_TYPE_SUBTYPE_MASK)==TYPE_DATA?shared.MacAddr:wifi_reply_mac,6);
    Wifi_ProcessReceivedFrame(0,HDR_RX_SIZE+24);
}
int main(void){
    shared.curMode=shared.reqMode=WIFIMODE_ACCESSPOINT;
    shared.curLibraryMode=shared.reqLibraryMode=DSWIFI_MULTIPLAYER_HOST;
    shared.MacAddr[0]=0x0202;shared.MacAddr[2]=0x1234;
    for(unsigned i=0;i<WIFI_MAX_MULTIPLAYER_CLIENTS;++i){shared.clients.list[i].state=WIFI_CLIENT_ASSOCIATED;
        shared.clients.list[i].association_id=i+1;shared.clients.list[i].macaddr[0]=0x0402;shared.clients.list[i].macaddr[2]=i+1;}
    Wifi_NTR_UpdateLinkSignal();for(unsigned i=0;i<15;++i)assert(!shared.nintendoClientSignal[i]);
    for(unsigned frame=0;frame<32;++frame){
        for(unsigned i=1;i<=15;++i)receive(i,(i%4)*6+4,TYPE_DATA_CF_ACK|FC_TO_DS);
        Wifi_NTR_UpdateLinkSignal();
    }
    for(unsigned i=1;i<=15;++i){unsigned value=shared.nintendoClientSignal[i-1];assert((value&255)==i%4 && ((value>>8)&255)==(i%4)*6+4);}
    assert(!shared.nintendoLinkSignal);
    // Wrong parent, destination, source, direction and truncated/overstated RX
    // records must not refresh any guest's independent reading.
    for(unsigned frame=0;frame<32;++frame){
        receive(1,40,TYPE_DATA_CF_ACK|FC_FROM_DS);
        receive(1,40,TYPE_DATA_CF_ACK|FC_TO_DS);packet[(HDR_RX_SIZE+4)/2]^=1;
        Wifi_NintendoSignalReset(&client_signal[0]);Wifi_NTR_ObserveLinkSignal((void*)packet,0,HDR_RX_SIZE+24);
        assert(!client_signal[0].observed);
        packet[(HDR_RX_SIZE+4)/2]^=1;packet[(HDR_RX_SIZE+16)/2]^=1;
        Wifi_NTR_ObserveLinkSignal((void*)packet,0,HDR_RX_SIZE+24);assert(!client_signal[0].observed);
        packet[(HDR_RX_SIZE+16)/2]^=1;packet[(HDR_RX_SIZE+10)/2]^=1;
        Wifi_NTR_ObserveLinkSignal((void*)packet,0,HDR_RX_SIZE+24);assert(!client_signal[0].observed);
        Wifi_NTR_UpdateLinkSignal();
    }
    // Normal idle heartbeats must not look like a weak RF signal.
    for(unsigned i=1;i<15;++i)assert((shared.nintendoClientSignal[i]&255)==(i+1)%4);
    for(unsigned frame=0;frame<160;++frame)Wifi_NTR_UpdateLinkSignal();
    for(unsigned i=0;i<15;++i)assert(!(shared.nintendoClientSignal[i]&255));
    receive(2,40,TYPE_CF_ACK|FC_TO_DS);Wifi_NTR_UpdateLinkSignal();assert(client_signal[1].seeded);
    // Reassociation with a different MAC may never inherit the old samples.
    shared.clients.list[1].macaddr[2]=99;Wifi_NTR_UpdateLinkSignal();assert(!shared.nintendoClientSignal[1]);
    receive(2,8,TYPE_DATA|FC_TO_DS);Wifi_NTR_UpdateLinkSignal();assert((shared.nintendoClientSignal[1]&255)==1);
    shared.clients.list[1].state=WIFI_CLIENT_DISCONNECTED;Wifi_NTR_UpdateLinkSignal();assert(!shared.nintendoClientSignal[1]);
    shared.clients.list[1].state=WIFI_CLIENT_ASSOCIATED;
    receive(2,40,TYPE_DATA_CF_ACK|FC_TO_DS);((Wifi_RxHeader*)packet)->byteLength=25;
    Wifi_NintendoSignalReset(&client_signal[1]);Wifi_NTR_ObserveLinkSignal((void*)packet,0,HDR_RX_SIZE+24);assert(!client_signal[1].observed);
    ((Wifi_RxHeader*)packet)->byteLength=23;Wifi_NTR_ObserveLinkSignal((void*)packet,0,HDR_RX_SIZE+23);assert(!client_signal[1].observed);
    shared.reqMode=WIFIMODE_NORMAL;Wifi_NTR_UpdateLinkSignal();for(unsigned i=0;i<15;++i)assert(!shared.nintendoClientSignal[i]);
    puts("PASS ARM7 local signals: independent AIDs 1-15, all four levels, minimum RSSI/gain decoding, 32-frame smoothing, no-packet decay, parent/destination/source/direction/length checks, empty CF-Ack, MAC reuse, disconnect and host shutdown reset");
}

// Actual ARM7 frame classifier and signal sampler, with MAC RAM substituted.
#include <stdio.h>
#include <nds.h>
#include "arm7/ntr/signal.c"
#include "arm7/ntr/ieee_802_11/process.c"

static Wifi_MainStruct shared;
volatile Wifi_MainStruct *WifiData=&shared;
const u16 wifi_cmd_mac[3]={0x0903,0x00bf,0};
const u16 wifi_reply_mac[3]={0x0903,0x00bf,0x1000};
static u16 packet[64];
static int locked;
int enterCriticalSection(void){assert(!locked);return locked++;}
void leaveCriticalSection(int old){assert(locked && !old);locked=old;}
void Wifi_MACRead(u16 *out,u32 base,u32 offset,int size){assert(!base && size>=0 && offset+size<=sizeof(packet));memcpy(out,(u8*)packet+offset,size);}
u16 Wifi_MACReadHWord(u32 base,u32 offset){assert(!base && offset+2<=sizeof(packet));return packet[offset/2];}
void Wifi_ProcessBeaconOrProbeResponse(Wifi_RxHeader *h,int base){(void)h;(void)base;}
void Wifi_ProcessAssocResponse(Wifi_RxHeader *h,int base){(void)h;(void)base;}
void Wifi_MPHost_ProcessAssocRequest(Wifi_RxHeader *h,int base){(void)h;(void)base;}
void Wifi_ProcessAuthentication(Wifi_RxHeader *h,int base){(void)h;(void)base;}
void Wifi_ProcessDeauthentication(Wifi_RxHeader *h,int base){(void)h;(void)base;}
void Wifi_MPHost_ProcessAuthentication(Wifi_RxHeader *h,int base){(void)h;(void)base;}
void Wifi_MPHost_ProcessDeauthentication(Wifi_RxHeader *h,int base){(void)h;(void)base;}

static void link(void){
    memset(&shared,0,sizeof(shared));
    shared.curMode=shared.reqMode=WIFIMODE_CONNECTED;
    shared.authlevel=WIFI_AUTHLEVEL_ASSOCIATED;
    shared.curLibraryMode=shared.reqLibraryMode=DSWIFI_MULTIPLAYER_CLIENT;
    shared.curAp.flags=WFLAG_APDATA_NINTENDO_TAG;
    shared.curAp.nintendo.vendor_size=44;shared.curAp.nintendo.vendor[11]=8;
    shared.curAp.bssid[0]=2;shared.curAp.bssid[5]=8;
    shared.MacAddr[0]=0x0202;shared.MacAddr[2]=0x0605;
    Wifi_NintendoSignalReset(&signal_history);memset(signal_parent,0,sizeof(signal_parent));
}
static unsigned receive(u8 minimum,u8 maximum,u16 control,int length){
    memset(packet,0,sizeof(packet));Wifi_RxHeader *rx=(void*)packet;
    rx->rssi_=(u16)minimum<<8|maximum;
    rx->byteLength=length-HDR_RX_SIZE;
    IEEE_DataFrameHeader *ieee=(void*)((u8*)packet+HDR_RX_SIZE);
    ieee->frame_control=control;
    memcpy(ieee->addr_1,(control&FC_TYPE_SUBTYPE_MASK)==TYPE_DATA?shared.MacAddr:wifi_cmd_mac,6);
    memcpy(ieee->addr_3,shared.curAp.bssid,6);
    return Wifi_ProcessReceivedFrame(0,length);
}
static unsigned level(void){Wifi_NTR_UpdateLinkSignal();return shared.nintendoLinkSignal&255;}
static void steady(u8 minimum,u8 maximum){
    for(unsigned i=0;i<32;++i){receive(minimum,maximum,TYPE_DATA_CF_POLL|FC_FROM_DS,44);Wifi_NTR_UpdateLinkSignal();}
}
int main(int argc,char **argv){
    if(argc==2 && !strcmp(argv[1],"--reference")){
        for(unsigned raw=0;raw<256;++raw){unsigned decoded=Wifi_NintendoDecodeRssi(raw);printf("%u,%u,%u,%u\n",raw,decoded,Wifi_NintendoLinkLevel(decoded,0),Wifi_NintendoLinkLevel(decoded,8));}
        return 0;
    }
    // Independent Nintendo thresholds, including every edge and RF gain bit.
    const unsigned cases[][3]={{7,0,0},{8,1,0},{13,1,0},{14,2,0},{19,2,0},{20,3,0},{21,3,0},{22,3,1},{27,3,1},{28,3,2},{33,3,2},{34,3,3},{88,3,3}};
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){assert(Wifi_NintendoLinkLevel(cases[i][0],0)==cases[i][1]);assert(Wifi_NintendoLinkLevel(cases[i][0],8)==cases[i][2]);}
    assert(Wifi_NintendoDecodeRssi(0)==25 && Wifi_NintendoDecodeRssi(1)==25);
    assert(Wifi_NintendoDecodeRssi(2)==0 && Wifi_NintendoDecodeRssi(3)==0);
    assert(Wifi_NintendoDecodeRssi(86)==21 && Wifi_NintendoDecodeRssi(138)==34);
    puts("PASS Nintendo MP signal: both native threshold sets, all threshold edges, RF gain decoding and valid zero-byte samples");

    link();assert(!level());
    // A beacon maximum of 63 must not turn a weak game minimum into 3 bars.
    assert(receive(102,254,TYPE_BEACON,44)==WFLAG_PACKET_BEACON);assert(!level());
    assert(receive(102,254,TYPE_DATA_CF_POLL|FC_FROM_DS,44)==WFLAG_PACKET_DATA);assert(level()==1);
    assert(((shared.nintendoLinkSignal>>8)&255)==25 && (shared.nintendoLinkSignal>>24)==254);
    // An isolated stronger packet cannot replace the weakest in that frame.
    receive(138,254,TYPE_DATA_CF_POLL|FC_FROM_DS,44);
    receive(102,254,TYPE_DATA_CF_POLL|FC_FROM_DS,44);assert(level()==1);
    // Repeated main-thread reads do not fabricate new samples.
    u32 before=shared.nintendoLinkSignal;for(unsigned i=0;i<100;++i)assert(shared.nintendoLinkSignal==before);
    // One spike has only 1/32 weight; sustained stronger reception rises.
    receive(138,254,TYPE_DATA_CF_POLL|FC_FROM_DS,44);assert(level()==1);
    steady(138,254);assert((shared.nintendoLinkSignal&255)==3);
    steady(114,254);assert((shared.nintendoLinkSignal&255)==2);
    steady(102,254);assert((shared.nintendoLinkSignal&255)==1);
    // This homebrew host polls at 33 ms, not once per VBlank. Empty display
    // frames are not measurements of RF strength. Include slower and jittery
    // delivery, then verify sustained weak reception and actual silence.
    for(unsigned cadence=2;cadence<=4;++cadence){
        link();
        for(unsigned frame=0;frame<384;++frame){
            if(frame%cadence==0)receive(138,254,TYPE_DATA_CF_POLL|FC_FROM_DS,44);
            assert(level()==3);
        }
        steady(102,254);assert((shared.nintendoLinkSignal&255)==1);
    }
    puts("PASS sparse host polls: strong 30/20/15 Hz reception stays strong; real weak packets still lower the bars");
    for(unsigned i=0;i<160;++i)Wifi_NTR_UpdateLinkSignal();
    assert((shared.nintendoLinkSignal&255)==0 && ((shared.nintendoLinkSignal>>8)&255)==4);
    // Fresh raw zero is legitimate and distinct from no received packet.
    steady(0,254);assert((shared.nintendoLinkSignal&255)==1);
    puts("PASS actual ARM7 signal: game minimum rather than beacon maximum, weakest per frame, 32-frame average, isolated spikes, sustained changes and silence decay");

    link();receive(138,254,TYPE_DATA_CF_POLL|FC_FROM_DS,44);
    packet[(HDR_RX_SIZE+16)/2]^=1;Wifi_NintendoSignalReset(&signal_history);
    Wifi_RxHeader *rx=(void*)packet;Wifi_NTR_ObserveLinkSignal(rx,0,44);assert(!level());
    receive(138,254,TYPE_DATA_CF_POLL|FC_FROM_DS,44);packet[(HDR_RX_SIZE+4)/2]^=1;Wifi_NintendoSignalReset(&signal_history);
    Wifi_NTR_ObserveLinkSignal(rx,0,44);assert(!level());
    receive(138,254,TYPE_DATA_CF_POLL|FC_TO_DS,44);assert(!level());
    receive(138,254,TYPE_DATA_CF_POLL|FC_FROM_DS,HDR_RX_SIZE+23);assert(!level());
    receive(138,254,TYPE_DATA_CF_POLL|FC_FROM_DS,HDR_RX_SIZE+27);assert(!level());
    // Hardware padding to 28 bytes must not make a 27-byte CMD valid.
    Wifi_NTR_ObserveLinkSignal(rx,0,HDR_RX_SIZE+28);assert(!level());
    receive(138,254,TYPE_DATA|FC_FROM_DS,44);assert(level()==3);
    shared.curAp.bssid[5]^=1;assert(!level()); // Do not carry another parent's history.
    steady(102,254);assert((shared.nintendoLinkSignal&255)==1);
    shared.reqMode=WIFIMODE_NORMAL;assert(!level() && !shared.nintendoLinkSignal);
    shared.reqMode=WIFIMODE_CONNECTED;assert(!level());
    shared.curLibraryMode=DSWIFI_INTERNET;steady(138,254);assert(!shared.nintendoLinkSignal);
    shared.curLibraryMode=DSWIFI_MULTIPLAYER_HOST;steady(138,254);assert(!shared.nintendoLinkSignal);
    shared.curLibraryMode=DSWIFI_MULTIPLAYER_CLIENT;shared.authlevel=WIFI_AUTHLEVEL_DISCONNECTED;
    steady(138,254);assert(!shared.nintendoLinkSignal);
    link();shared.curAp.nintendo.vendor[11]=0;steady(66,254);assert((shared.nintendoLinkSignal&255)==2);
    shared.curAp.nintendo.vendor_size=23;assert(!level());
    puts("PASS actual ARM7 signal isolation: parent/destination/direction/length checks, ordinary game frames, parent changes, disconnect/retry reset and no Internet/host/scanning signal");
}

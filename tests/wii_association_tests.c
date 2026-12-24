// Exercise the real ARM9 AP rescan/association state machine, followed by the
// real ARM7 association frame writer. Only hardware access/queues are replaced.
#include <stdio.h>
#include <nds.h>
#include "arm9/access_point.c"
#include "common/ieee_defs.h"
#include "common/common_ntr_defs.h"
int Wifi_SendAssocPacket(void);
static Wifi_MainStruct shared;
volatile Wifi_MainStruct *WifiData=&shared;
static u8 outgoing[128];
static size_t outgoing_size;
u32 Wifi_Random(void){return 1234;}
u32 SLasm_Acquire(volatile u32* p,u32 owner){assert(!*p);*p=owner;return SPINLOCK_OK;}
u32 SLasm_Release(volatile u32* p,u32 owner){assert(*p==owner);*p=0;return SPINLOCK_OK;}
void Wifi_ScanMode(void){shared.reqMode=WIFIMODE_SCAN;}
int Wifi_TxArm7QueueAdd(u16* data,int size){assert(size>0 && size<=(int)sizeof(outgoing));memcpy(outgoing,data,size);outgoing_size=size;return 0;}
static void candidate(size_t advertised){
    memset(&shared,0,sizeof(shared));shared.curLibraryMode=DSWIFI_MULTIPLAYER_CLIENT;
    Wifi_AccessPoint* ap=&shared.aplist[0];ap->flags=WFLAG_APDATA_ACTIVE|WFLAG_APDATA_NINTENDO_TAG;ap->channel=6;ap->bssid[0]=2;ap->bssid[5]=8;
    ap->ssid_len=advertised;memset(ap->ssid,'X',advertised);
    u8 v[44]={0,9,0xbf,0};v[8]=1;v[12]=0x12;v[13]=4;v[16]=0x56;v[17]=0x78;v[18]=20;v[19]=1;
    assert(Wifi_DecodeNintendoVendor(v,sizeof(v),&ap->nintendo));
}
static void check_wire_ssid(const u8* expected,size_t size){
    outgoing_size=0;shared.realRates=true;assert(Wifi_SendAssocPacket()==0);
    size_t at=HDR_TX_SIZE+HDR_MGT_MAC_SIZE+4;
    assert(outgoing[at]==MGT_FIE_ID_SSID && outgoing[at+1]==size);
    assert(!memcmp(outgoing+at+2,expected,size));
    assert(outgoing_size==at+2+size+4);
}
int main(void){
    const u8 expected[32]={0x12,4,0,0,0xab,0xcd};
    for(size_t advertised=0;advertised<=32;advertised+=16){
        candidate(advertised);Wifi_AccessPoint selected=shared.aplist[0];
        assert(Wifi_ConnectNintendoAP(&selected)==0 && shared.reqMode==WIFIMODE_SCAN);
        // The re-scan sees a fresh stream code and beacon SSID. It must use
        // the selected BSSID and latest TGID, and construct the join SSID.
        shared.aplist[0].nintendo.vendor[16]=0xab;shared.aplist[0].nintendo.vendor[17]=0xcd;
        memset(shared.aplist[0].ssid,'Y',advertised);
        assert(Wifi_AssocStatus()==ASSOCSTATUS_SEARCHING);
        assert(shared.reqMode==WIFIMODE_CONNECTED && shared.curAp.ssid_len==32);
        assert(!memcmp(shared.curAp.ssid,expected,32) && shared.curAp.channel==6);
        check_wire_ssid(expected,32);
        shared.curMode=WIFIMODE_CONNECTED;assert(Wifi_AssocStatus()==ASSOCSTATUS_ASSOCIATED);
        Wifi_ConnectionInfo info;shared.authlevel=WIFI_AUTHLEVEL_ASSOCIATED;shared.authctr=3;shared.curChannel=6;
        Wifi_GetConnectionInfo(&info);assert(info.ssid_len==32 && !memcmp(info.ssid,expected,32));assert(info.auth_level==WIFI_AUTHLEVEL_ASSOCIATED && info.retries==3 && info.channel==6);
        // The ARM9 reads one atomic ARM7 snapshot, without decoding it again.
        shared.nintendoLinkSignal=0x94031901;
        Wifi_GetConnectionInfo(&info);assert(info.signal_level==1 && info.signal_average==25 && info.signal_min_raw==3 && info.signal_max_raw==148);
        shared.reqMode=WIFIMODE_NORMAL;Wifi_GetConnectionInfo(&info);
        assert(!info.signal_level && !info.signal_average && !info.signal_min_raw && !info.signal_max_raw);
        shared.reqMode=WIFIMODE_CONNECTED;
        // A subsequent ordinary session must use its real advertised SSID.
        Wifi_DisconnectAP();assert(Wifi_ConnectOpenAP(&selected)==0);Wifi_AssocStatus();
        assert(shared.curAp.ssid_len==advertised);check_wire_ssid((u8*)shared.aplist[0].ssid,advertised);
    }
    puts("PASS actual ARM9 rescan -> ARM7 association bytes: native 32-byte GGID/TGID SSID survives advertised names and uses the fresh stream; ordinary joins remain unchanged");
    candidate(0);Wifi_AccessPoint selected=shared.aplist[0];assert(Wifi_ConnectNintendoAP(&selected)==0);
    shared.aplist[0].nintendo.vendor[12]=0x13;assert(Wifi_AssocStatus()==ASSOCSTATUS_CANNOTCONNECT); // BSSID reused for another game.
    candidate(0);selected=shared.aplist[0];selected.flags=0;assert(Wifi_ConnectNintendoAP(&selected)<0);
    selected=shared.aplist[0];selected.nintendo.vendor_size=23;assert(Wifi_ConnectNintendoAP(&selected)<0);
    assert(Wifi_ConnectNintendoAP(NULL)<0);Wifi_GetConnectionInfo(NULL);
    Wifi_ConnectionInfo info;memset(&info,0xff,sizeof(info));WifiData=NULL;Wifi_GetConnectionInfo(&info);
    assert(!info.mode && !info.signal_level && !info.signal_average);WifiData=&shared;
    puts("PASS native association isolation: invalid vendor/short data and changed game identity are rejected; diagnostics report the actual driver state/SSID");
}

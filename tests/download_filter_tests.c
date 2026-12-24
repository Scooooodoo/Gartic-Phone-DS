// Run the actual ARM7 register writes, with MAC registers substituted only.
#include <stdio.h>
#include <nds.h>
#include "arm7/ntr/registers.h"
static u16 registers[0x1000];
#undef WIFI_REG
#define WIFI_REG(offset) registers[((offset)&0x1fff)/2]
#include "arm7/ntr/filter.c"
#include "arm7/ntr/active_power.h"
static Wifi_MainStruct shared;
volatile Wifi_MainStruct* WifiData=&shared;
int main(void){
    // POWER_TX bit 1 is active-low automatic sleep. With it cleared, the
    // post-beacon countdown can silence a long-running batch or room. Other
    // power/transmit control bits must be preserved by the active policy.
    W_POWER_TX=0x51;W_POWER_048=3;
    Wifi_NTR_InhibitAutomaticSleep();
    assert(W_POWER_TX==0x53 && W_POWER_048==0);
    Wifi_NTR_InhibitAutomaticSleep();assert(W_POWER_TX==0x53);
    Wifi_NTR_SetupFilterMode(WIFI_FILTERMODE_MULTIPLAYER_HOST);
    assert(W_RXFILTER==RXFILTER_MGMT_BEACON_OTHER_BSSID);
    u16 ordinary_direction=W_RXFILTER2;
    shared.reqFlags=WFLAG_REQ_DOWNLOADPLAY_RX;
    Wifi_NTR_SetupFilterMode(WIFI_FILTERMODE_MULTIPLAYER_HOST);
    assert(W_RXFILTER & RXFILTER_DATA_SUBTYPE_1);
    assert(W_RXFILTER & RXFILTER_MP_EMPTY_REPLY);
    assert(!(W_RXFILTER & RXFILTER_MP_ACK));
    assert(!(W_RXFILTER & RXFILTER_CONTROL_DATA_OTHER_BSSID));
    assert(W_RXFILTER2==ordinary_direction);
    shared.reqFlags=0;
    Wifi_NTR_SetupFilterMode(WIFI_FILTERMODE_MULTIPLAYER_HOST);
    assert(W_RXFILTER==RXFILTER_MGMT_BEACON_OTHER_BSSID);
    shared.reqFlags=WFLAG_REQ_DOWNLOADPLAY_RX;
    Wifi_NTR_SetupFilterMode(WIFI_FILTERMODE_IDLE);assert(W_RXFILTER==0);
    Wifi_NTR_SetupFilterMode(WIFI_FILTERMODE_MULTIPLAYER_CLIENT);
    assert(!(W_RXFILTER & (RXFILTER_DATA_SUBTYPE_1|RXFILTER_MP_EMPTY_REPLY)));
    puts("PASS actual ARM7: Download Play retains regular CF-Ack and empty replies; ordinary host/client/idle filters remain scoped");
    puts("PASS actual ARM7 active-power policy inhibits post-beacon automatic sleep and preserves unrelated control bits");
}

// Exercise the actual ARM7 management frame generator and association parser.
// Substitute only MAC RAM reads, queue writes and the client table operations.
#include <stdio.h>
#include <nds.h>
typedef volatile u16 vu16;
#include "arm7/ntr/ieee_802_11/header.c"
#include "arm7/ntr/ieee_802_11/association.c"
static Wifi_MainStruct shared;
volatile Wifi_MainStruct *WifiData = &shared;
static _Alignas(4) u8 incoming[128], outgoing[128];
static size_t incoming_size, outgoing_size;
static int authenticated = 0, associated = 0;
int Wifi_TxArm7QueueAdd(u16 *data, int size) {
    assert(size > 0 && (size_t)size <= sizeof(outgoing));
    memcpy(outgoing, data, size); outgoing_size = size; return 1;
}
void Wifi_MACRead(u16 *dest, u32 base, u32 offset, int size) {
    (void)base; assert(offset == HDR_RX_SIZE);
    assert((size_t)size <= sizeof(incoming)); memcpy(dest, incoming, size);
}
int Wifi_MPHost_ClientGetByMacAddr(void *macaddr) { (void)macaddr; return authenticated; }
int Wifi_MPHost_ClientAssociate(void *macaddr) { (void)macaddr; ++associated; return 1; }
static u16 result_status(void) { return read_u16(outgoing + HDR_TX_SIZE + HDR_MGT_MAC_SIZE + 2); }
static void request(u16 control, size_t ssid_size, bool supported) {
    memset(incoming, 0, sizeof(incoming)); outgoing_size = 0;
    IEEE_MgtFrameHeader *ieee = (void *)incoming;
    ieee->frame_control = control; Wifi_CopyMacAddr(ieee->da, shared.MacAddr);
    const u16 client[] = {0x0202, 0x0403, 0x0605}; Wifi_CopyMacAddr(ieee->sa, client);
    Wifi_CopyMacAddr(ieee->bssid, shared.MacAddr);
    size_t at = HDR_MGT_MAC_SIZE;
    incoming[at] = CAPS_ESS | CAPS_SHORT_PREAMBLE; at += 4;
    if (control == TYPE_REASSOC_REQUEST) at += 6;
    incoming[at++] = MGT_FIE_ID_SSID; incoming[at++] = ssid_size;
    memset(incoming + at, 'S', ssid_size); at += ssid_size;
    incoming[at++] = MGT_FIE_ID_SUPPORTED_RATES; incoming[at++] = 2;
    incoming[at++] = supported ? RATE_1_MBPS | RATE_MANDATORY : RATE_5_5_MBPS;
    incoming[at++] = supported ? RATE_2_MBPS : RATE_11_MBPS;
    incoming_size = at;
}
static void process(void) {
    Wifi_RxHeader rx = {0}; rx.byteLength = incoming_size;
    Wifi_MPHost_ProcessAssocRequest(&rx, 0);
}
int main(void) {
    shared.MacAddr[0] = 0x0200; shared.MacAddr[1] = 0x0403; shared.MacAddr[2] = 0x0605;
    const u16 client[] = {0x0202, 0x0403, 0x0605};
    // The actual response must carry the standard on-air AID marker bits.
    Wifi_MPHost_SendAssocResponsePacket((void *)client, STATUS_SUCCESS, 1, TYPE_ASSOC_RESPONSE);
    u16 aid = read_u16(outgoing + HDR_TX_SIZE + HDR_MGT_MAC_SIZE + 4);
    printf("Association response wire AID: %04x\n", aid); fflush(stdout);
    assert(aid == 0xc001);
    assert(outgoing_size == HDR_TX_SIZE + HDR_MGT_MAC_SIZE + 10);
    for (size_t ssid = 0; ssid <= 32; ssid += 16) {
        request(TYPE_ASSOC_REQUEST, ssid, true); process();
        assert(result_status() == STATUS_SUCCESS);
        request(TYPE_ASSOC_REQUEST, ssid, false); int before = associated; process();
        assert(associated == before && result_status() == STATUS_ASSOC_BAD_RATES);
    }
    request(TYPE_REASSOC_REQUEST, 32, true); process();
    assert(read_u16(outgoing + HDR_TX_SIZE) == TYPE_REASSOC_RESPONSE);
    assert(result_status() == STATUS_SUCCESS);
    // Unauthenticated and truncated requests must never create a client.
    request(TYPE_ASSOC_REQUEST, 0, true); authenticated = -1; int before = associated; process();
    assert(associated == before && result_status() == STATUS_ASSOC_DENIED); authenticated = 0;
    request(TYPE_ASSOC_REQUEST, 0, true); incoming_size -= 1; before = associated; process();
    assert(associated == before && result_status() == STATUS_ASSOC_BAD_RATES);
    request(TYPE_ASSOC_REQUEST, 0, true); incoming_size = 20; outgoing_size = 0; process();
    assert(!outgoing_size && associated == before);
    puts("PASS actual ARM7 association: wire AID, rates, reassociation, malformed and unauthenticated requests");
}

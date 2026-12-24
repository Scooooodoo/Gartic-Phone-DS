// SPDX-License-Identifier: MIT
#include <nds.h>
#include "arm7/ipc.h"
#include "arm7/ntr/mac.h"
#include "arm7/ntr/signal.h"
#include "common/ieee_defs.h"
#include "common/mac_addresses.h"
#include "common/nintendo_signal.h"

static Wifi_NintendoSignalHistory signal_history;
static u16 signal_parent[3];
static u8 signal_age;
static Wifi_NintendoSignalHistory client_signal[WIFI_MAX_MULTIPLAYER_CLIENTS];
static u16 client_signal_mac[WIFI_MAX_MULTIPLAYER_CLIENTS][3];
static u8 client_signal_age[WIFI_MAX_MULTIPLAYER_CLIENTS];

static bool Wifi_NTR_ParentSignalActive(void)
{
    return WifiData->curMode == WIFIMODE_ACCESSPOINT &&
           WifiData->reqMode == WIFIMODE_ACCESSPOINT &&
           WifiData->curLibraryMode == DSWIFI_MULTIPLAYER_HOST &&
           WifiData->reqLibraryMode == DSWIFI_MULTIPLAYER_HOST;
}

static void Wifi_NTR_ClientSignalIdentity(unsigned i)
{
    if (!Wifi_CmpMacAddr(client_signal_mac[i], WifiData->clients.list[i].macaddr))
    {
        Wifi_NintendoSignalReset(&client_signal[i]);
        Wifi_CopyMacAddr(client_signal_mac[i], WifiData->clients.list[i].macaddr);
        WifiData->nintendoClientSignal[i] = 0;
        client_signal_age[i] = 0;
    }
}

static void Wifi_NTR_ObserveClientSignal(const Wifi_RxHeader *rx, int base, int length)
{
    if (!Wifi_NTR_ParentSignalActive() || length < HDR_RX_SIZE + 24 ||
        rx->byteLength < 24 || rx->byteLength > length - HDR_RX_SIZE)
        return;
    u16 control = Wifi_MACReadHWord(base, HDR_RX_SIZE);
    u16 type = control & (FC_TYPE_SUBTYPE_MASK | FC_FROM_DS | FC_TO_DS);
    bool reply = type == (TYPE_DATA_CF_ACK | FC_TO_DS) || type == (TYPE_CF_ACK | FC_TO_DS);
    if (!reply && type != (TYPE_DATA | FC_TO_DS)) return;
    u16 receiver[3], source[3], destination[3];
    for (unsigned i = 0; i < 3; ++i)
    {
        receiver[i] = Wifi_MACReadHWord(base, HDR_RX_SIZE + 4 + i * 2);
        source[i] = Wifi_MACReadHWord(base, HDR_RX_SIZE + 10 + i * 2);
        destination[i] = Wifi_MACReadHWord(base, HDR_RX_SIZE + 16 + i * 2);
    }
    if (!Wifi_CmpMacAddr(receiver, WifiData->MacAddr) ||
        !Wifi_CmpMacAddr(destination, reply ? wifi_reply_mac : WifiData->MacAddr)) return;
    // The client table is ARM7-owned. RX runs on that CPU; the VBlank snapshot
    // below disables interrupts while reading it. No over-the-air changes.
    for (unsigned i = 0; i < WIFI_MAX_MULTIPLAYER_CLIENTS; ++i)
        if (WifiData->clients.list[i].state == WIFI_CLIENT_ASSOCIATED &&
            WifiData->clients.list[i].association_id == i + 1 &&
            Wifi_CmpMacAddr(source, WifiData->clients.list[i].macaddr))
        {
            Wifi_NTR_ClientSignalIdentity(i);
            Wifi_NintendoSignalObserve(&client_signal[i], rx->rssi_);
            return;
        }
}

static bool Wifi_NTR_LinkSignalActive(void)
{
    return WifiData->curMode == WIFIMODE_CONNECTED &&
           WifiData->reqMode == WIFIMODE_CONNECTED &&
           WifiData->authlevel == WIFI_AUTHLEVEL_ASSOCIATED &&
           WifiData->curLibraryMode == DSWIFI_MULTIPLAYER_CLIENT &&
           WifiData->reqLibraryMode == DSWIFI_MULTIPLAYER_CLIENT &&
           (WifiData->curAp.flags & WFLAG_APDATA_NINTENDO_TAG) &&
           WifiData->curAp.nintendo.vendor_size >= 24;
}

static void Wifi_NTR_LinkSignalParent(void)
{
    // A newly selected parent must not inherit the previous one's history.
    if (!Wifi_CmpMacAddr(signal_parent, WifiData->curAp.bssid))
    {
        Wifi_NintendoSignalReset(&signal_history);
        Wifi_CopyMacAddr(signal_parent, WifiData->curAp.bssid);
        WifiData->nintendoLinkSignal = 0;
        signal_age = 0;
    }
}

void Wifi_NTR_ObserveLinkSignal(const Wifi_RxHeader *rx, int macbase, int framelen)
{
    if (Wifi_NTR_ParentSignalActive())
    {
        Wifi_NTR_ObserveClientSignal(rx, macbase, framelen);
        return;
    }
    if (!Wifi_NTR_LinkSignalActive() || framelen < HDR_RX_SIZE + (int)sizeof(IEEE_DataFrameHeader) ||
        rx->byteLength < sizeof(IEEE_DataFrameHeader) || rx->byteLength > framelen - HDR_RX_SIZE)
        return;
    u16 control = Wifi_MACReadHWord(macbase, HDR_RX_SIZE);
    u16 type = control & (FC_TYPE_SUBTYPE_MASK | FC_FROM_DS | FC_TO_DS);
    bool command = type == (TYPE_DATA_CF_POLL | FC_FROM_DS);
    if (!command && type != (TYPE_DATA | FC_FROM_DS))
        return;
    // Nintendo CMD adds a four-byte multiplayer header after the IEEE header.
    if (command && rx->byteLength < sizeof(IEEE_DataFrameHeader) + 4)
        return;

    u16 destination[3], source[3];
    for (unsigned i = 0; i < 3; ++i)
    {
        destination[i] = Wifi_MACReadHWord(macbase, HDR_RX_SIZE + 4 + i * 2);
        source[i] = Wifi_MACReadHWord(macbase, HDR_RX_SIZE + 16 + i * 2);
    }
    // Use the same destination and parent checks as the ARM9 dispatcher.
    if (!Wifi_CmpMacAddr(source, WifiData->curAp.bssid) ||
        !Wifi_CmpMacAddr(destination, command ? wifi_cmd_mac : WifiData->MacAddr))
        return;
    Wifi_NTR_LinkSignalParent();
    Wifi_NintendoSignalObserve(&signal_history, rx->rssi_);
}

void Wifi_NTR_UpdateLinkSignal(void)
{
    int oldIME = enterCriticalSection();
    bool parent = Wifi_NTR_ParentSignalActive();
    for (unsigned i = 0; i < WIFI_MAX_MULTIPLAYER_CLIENTS; ++i)
    {
        if (!parent || WifiData->clients.list[i].state != WIFI_CLIENT_ASSOCIATED ||
            WifiData->clients.list[i].association_id != i + 1)
        {
            Wifi_NintendoSignalReset(&client_signal[i]);
            WifiData->nintendoClientSignal[i] = 0;
            client_signal_age[i] = 0;
        }
        else
        {
            Wifi_NTR_ClientSignalIdentity(i);
            // A quiet child does not deliver a data-bearing reply every frame.
            // Keep its last 32 received-frame samples between heartbeats; after
            // two silent seconds, fade the reading instead of keeping it stale.
            if (client_signal[i].observed || client_signal_age[i] >= 120)
            {
                if (client_signal[i].observed) client_signal_age[i] = 0;
                WifiData->nintendoClientSignal[i] = Wifi_NintendoSignalTick(&client_signal[i], 0);
            }
            else if (client_signal[i].seeded) ++client_signal_age[i];
            else WifiData->nintendoClientSignal[i] = 0;
        }
    }
    if (!Wifi_NTR_LinkSignalActive())
    {
        Wifi_NintendoSignalReset(&signal_history);
        WifiData->nintendoLinkSignal = 0;
        signal_age = 0;
    }
    else
    {
        Wifi_NTR_LinkSignalParent();
        // Our parent polls at 33 ms and may be busy drawing. A VBlank without
        // an MP packet is not a weak RSSI sample. Average received frames, as
        // for child replies above; only start decay after two silent seconds.
        // Association loss and parent changes still clear the reading at once.
        if (signal_history.observed || signal_age >= 120)
        {
            if (signal_history.observed) signal_age = 0;
            WifiData->nintendoLinkSignal = Wifi_NintendoSignalTick(
                &signal_history, WifiData->curAp.nintendo.vendor[11]);
        }
        else if (signal_history.seeded) ++signal_age;
        else WifiData->nintendoLinkSignal = 0;
    }
    leaveCriticalSection(oldIME);
}

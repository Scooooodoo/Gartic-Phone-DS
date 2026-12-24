// SPDX-License-Identifier: MIT
//
// Copyright (C) 2025 Antonio Niño Díaz

#include <nds.h>
#include <dswifi9.h>

#include "arm9/ipc.h"
#include "arm9/wifi_arm9.h"
#include "arm9/ntr/multiplayer.h"
#include "arm9/ntr/rx_tx_queue.h"
#include "common/ieee_defs.h"
#include "common/mac_addresses.h"
#include "common/spinlock.h"

// Functions to get information about clients connected to a host DS
// =================================================================

int Wifi_MultiplayerGetNumClients(void)
{
    if (WifiData->curLibraryMode != DSWIFI_MULTIPLAYER_HOST)
        return 0;

    u16 mask = WifiData->clients.aid_mask;

    int count = 0;
    for (int i = 0; i < WIFI_MAX_MULTIPLAYER_CLIENTS; i++)
    {
        if (mask & BIT(i + 1))
            count++;
    }

    return count;
}

u16 Wifi_MultiplayerGetClientMask(void)
{
    if (WifiData->curLibraryMode != DSWIFI_MULTIPLAYER_HOST)
        return 0;

    return WifiData->clients.aid_mask;
}

int Wifi_MultiplayerGetClients(int max_clients, Wifi_ConnectedClient *client_data)
{
    if (WifiData->curLibraryMode != DSWIFI_MULTIPLAYER_HOST)
        return 0;

    if ((max_clients <= 0) || (client_data == NULL))
        return -1;

    int oldIME = enterCriticalSection();
    while (Spinlock_Acquire(WifiData->clients) != SPINLOCK_OK);

    int c = 0;
    for (int i = 0; i < WIFI_MAX_MULTIPLAYER_CLIENTS; i++)
    {
        volatile Wifi_ConnectedClient *client = &(WifiData->clients.list[i]);

        if (client->state != WIFI_CLIENT_DISCONNECTED)
        {
            *client_data++ = *client; // Copy struct
            c++;
        }

        if (c == max_clients)
            break;
    }

    Spinlock_Release(WifiData->clients);
    leaveCriticalSection(oldIME);

    return c;
}

bool Wifi_MultiplayerClientGetMacFromAID(int aid, void *dest_macaddr)
{
    if (dest_macaddr == NULL)
        return false;

    if (aid < 1)
        return false;

    int oldIME = enterCriticalSection();
    while (Spinlock_Acquire(WifiData->clients) != SPINLOCK_OK);

    if (aid > WifiData->curMaxClients) {
        Spinlock_Release(WifiData->clients);
        leaveCriticalSection(oldIME);
        return false;
    }

    int index = aid - 1;

    volatile Wifi_ConnectedClient *client = &(WifiData->clients.list[index]);

    bool ret = false;

    if (client->state == WIFI_CLIENT_ASSOCIATED)
    {
        Wifi_CopyMacAddr(dest_macaddr, client->macaddr);
        ret = true;
    }

    Spinlock_Release(WifiData->clients);
    leaveCriticalSection(oldIME);

    return ret;
}

bool Wifi_MultiplayerClientMatchesMacAndAID(int aid, const void *macaddr)
{
    if (macaddr == NULL)
        return false;

    if (aid < 1)
        return false;

    int oldIME = enterCriticalSection();
    while (Spinlock_Acquire(WifiData->clients) != SPINLOCK_OK);

    if (aid > WifiData->curMaxClients) {
        Spinlock_Release(WifiData->clients);
        leaveCriticalSection(oldIME);
        return false;
    }

    int index = aid - 1;

    volatile Wifi_ConnectedClient *client = &(WifiData->clients.list[index]);

    bool ret = false;

    if (client->state == WIFI_CLIENT_ASSOCIATED)
    {
        if (Wifi_CmpMacAddr(macaddr, client->macaddr))
            ret = true;
    }

    Spinlock_Release(WifiData->clients);
    leaveCriticalSection(oldIME);

    return ret;
}

// Multiplayer mode packet handlers
// ================================

int Wifi_MultiplayerGetOwnAID(void)
{
    if (WifiData->curLibraryMode != DSWIFI_MULTIPLAYER_CLIENT)
        return 0;
    return WifiData->clients.curClientAID;
}

WifiFromHostPacketHandler wifi_from_host_packet_handler = NULL;
WifiFromClientPacketHandler wifi_from_client_packet_handler = NULL;

void Wifi_MultiplayerFromHostSetPacketHandler(WifiFromHostPacketHandler func)
{
    wifi_from_host_packet_handler = func;
}

void Wifi_MultiplayerFromClientSetPacketHandler(WifiFromClientPacketHandler func)
{
    wifi_from_client_packet_handler = func;
}

// Stock Download Play REPLY frames omit the SDK application's AID byte.
// Match the authenticated source MAC instead; normal game framing is unchanged.
static bool download_receiver_mode = false;
void Wifi_MultiplayerDownloadReceiverMode(bool enabled)
{
    int oldIME = enterCriticalSection();
    download_receiver_mode = enabled;
    if (enabled)
        WifiData->reqFlags |= WFLAG_REQ_DOWNLOADPLAY_RX | WFLAG_REQ_DOWNLOADPLAY_BOOT;
    else
        WifiData->reqFlags &= ~(WFLAG_REQ_DOWNLOADPLAY_RX | WFLAG_REQ_DOWNLOADPLAY_BOOT);
    leaveCriticalSection(oldIME);
}

void Wifi_MultiplayerDownloadReceiverBootTiming(bool enabled)
{
    int oldIME = enterCriticalSection();
    if (enabled && download_receiver_mode)
        WifiData->reqFlags |= WFLAG_REQ_DOWNLOADPLAY_BOOT;
    else
        WifiData->reqFlags &= ~WFLAG_REQ_DOWNLOADPLAY_BOOT;
    leaveCriticalSection(oldIME);
}

void Wifi_DownloadPlayGetTxInfo(Wifi_DownloadPlayTxInfo *out)
{
    if (!out) return;
    u32 before, retries;
    do {
        before = WifiData->downloadTxCompleted;
        retries = WifiData->downloadTxRetries;
        out->pending = WifiData->downloadTxPending;
        out->completed = before;
        out->retries = retries;
        out->failed = WifiData->downloadTxFailed;
        out->result = WifiData->downloadTxResult;
    } while (before != WifiData->downloadTxCompleted || retries != WifiData->downloadTxRetries);
}
bool Wifi_DownloadPlayTxDrained(void)
{ return !WifiData->downloadTxPending && WifiData->txbufRead == WifiData->txbufWrite; }

void Wifi_MultiplayerGetCommandStats(u32 out[5])
{
    if (!out) return;
    out[0] = WifiData->cmdStarted;
    out[1] = WifiData->cmdCompleted;
    out[2] = WifiData->cmdFailed;
    out[3] = WifiData->cmdLastStatus;
    out[4] = WifiData->cmdLastMissing;
}

int Wifi_MultiplayerGetClientSignal(int aid)
{
    if (!WifiData || aid < 1 || aid > WIFI_MAX_MULTIPLAYER_CLIENTS ||
        WifiData->curMode != WIFIMODE_ACCESSPOINT || WifiData->reqMode != WIFIMODE_ACCESSPOINT ||
        WifiData->curLibraryMode != DSWIFI_MULTIPLAYER_HOST ||
        WifiData->reqLibraryMode != DSWIFI_MULTIPLAYER_HOST ||
        WifiData->clients.list[aid - 1].state != WIFI_CLIENT_ASSOCIATED ||
        WifiData->clients.list[aid - 1].association_id != aid) return 0;
    return WifiData->nintendoClientSignal[aid - 1] & 3;
}

void Wifi_MultiplayerHandlePacketFromClient(const u8 *packet, size_t size)
{
    if (wifi_from_client_packet_handler == NULL)
        return;

    // A stock WMB reply has only the 24-byte IEEE header, not the SDK's
    // additional AID halfword. Header-only hardware dummies are valid too.
    if (size < sizeof(IEEE_DataFrameHeader))
        return;

    // Pointers to access the data

    const IEEE_DataFrameHeader *ieee = (const void *)packet;

    // Check packet type from header

    const u16 mask = FC_TO_DS | FC_FROM_DS | FC_TYPE_SUBTYPE_MASK;

    Wifi_MPPacketType type;

    // Only accept valid packet types
    if ((ieee->frame_control & mask) == (TYPE_DATA_CF_ACK | FC_TO_DS))
        type = WIFI_MPTYPE_REPLY;
    else if (download_receiver_mode && size == sizeof(IEEE_DataFrameHeader) &&
             (ieee->frame_control & mask) == (TYPE_CF_ACK | FC_TO_DS))
        type = WIFI_MPTYPE_REPLY;
    else if ((ieee->frame_control & mask) == (TYPE_DATA | FC_TO_DS))
        type = WIFI_MPTYPE_DATA;
    else
        return;

    if (type == WIFI_MPTYPE_REPLY)
    {
        // Check if it was sent to the magic multiplayer REPLY MAC address
        if (Wifi_CmpMacAddr(ieee->addr_3, wifi_reply_mac) == 0)
            return;
    }
    else // if (type == WIFI_MPTYPE_DATA)
    {
        // Check if it was sent to us
        if (Wifi_CmpMacAddr(ieee->addr_3, WifiData->MacAddr) == 0)
            return;
    }

    if (download_receiver_mode && type == WIFI_MPTYPE_REPLY) {
        Wifi_ConnectedClient clients[15];
        int count = Wifi_MultiplayerGetClients(15, clients);
        for (int i = 0; i < count; i++) {
            if (clients[i].state == WIFI_CLIENT_ASSOCIATED && Wifi_CmpMacAddr(clients[i].macaddr, ieee->addr_2)) {
                (*wifi_from_client_packet_handler)(type, clients[i].association_id,
                    (u32)(packet + sizeof(IEEE_DataFrameHeader)), size - sizeof(IEEE_DataFrameHeader));
                return;
            }
        }
        return;
    }

    const MultiplayerClientIeeeDataFrame *header = (const void *)packet;
    size_t header_size = sizeof(MultiplayerClientIeeeDataFrame);
    if (size < header_size)
        return;

    int aid = header->client_aid;

    // Check that the MAC address is the one that we expect for this AID
    if (!Wifi_MultiplayerClientMatchesMacAndAID(aid, ieee->addr_2))
        return;

    (*wifi_from_client_packet_handler)(type, aid, (u32)(packet + header_size),
                                       size - header_size);
}

void Wifi_MultiplayerHandlePacketFromHost(const u8 *packet, size_t size)
{
    if (wifi_from_host_packet_handler == NULL)
        return;

    if (size < sizeof(MultiplayerHostIeeeDataFrame))
        return;

    // Pointers to access the data

    const IEEE_DataFrameHeader *ieee = (const void *)packet;

    // Check packet type from header

    const u16 mask = FC_TO_DS | FC_FROM_DS | FC_TYPE_SUBTYPE_MASK;

    Wifi_MPPacketType type;

    if ((ieee->frame_control & mask) == (TYPE_DATA_CF_POLL | FC_FROM_DS))
        type = WIFI_MPTYPE_CMD;
    else if ((ieee->frame_control & mask) == (TYPE_DATA | FC_FROM_DS))
        type = WIFI_MPTYPE_DATA;
    else
        return;

    // Read basic information from the data header

    size_t header_size;

    if (type == WIFI_MPTYPE_CMD)
    {
        header_size = sizeof(MultiplayerHostIeeeDataFrame);

        // Check if it was sent to the magic multiplayer CMD MAC address
        if (Wifi_CmpMacAddr(ieee->addr_1, wifi_cmd_mac) == 0)
            return;
    }
    else // if (type == WIFI_MPTYPE_DATA)
    {
        header_size = sizeof(IEEE_DataFrameHeader);

        // Check if it was sent to us
        if (Wifi_CmpMacAddr(ieee->addr_1, WifiData->MacAddr) == 0)
            return;
    }

    // Check that the source MAC is the BSSID we're connected to
    if (Wifi_CmpMacAddr(ieee->addr_3, WifiData->curAp.bssid) == 0)
        return;

    (*wifi_from_host_packet_handler)(type, (u32)(packet + header_size),
                                     size - header_size);
}

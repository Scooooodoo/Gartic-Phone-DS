// SPDX-License-Identifier: MIT
//
// Copyright (C) 2025 Antonio Niño Díaz
// GPDS: split from setup.c so actual filter writes can be regression tested.

#include "arm7/ntr/setup.h"
#include "arm7/ipc.h"
#include "arm7/ntr/registers.h"
#include "common/wifi_shared.h"

void Wifi_NTR_SetupFilterMode(Wifi_FilterMode mode)
{
    switch (mode)
    {
        case WIFI_FILTERMODE_IDLE:
            // Ignore all frames
            W_RXFILTER  = 0;
            W_RXFILTER2 = RXFILTER2_IGNORE_DS_DS | RXFILTER2_IGNORE_STA_STA
                        | RXFILTER2_IGNORE_DS_STA | RXFILTER2_IGNORE_DS_DS;
            break;

        case WIFI_FILTERMODE_SCAN:
            W_RXFILTER  =
                // Receive beacon frames and DS to STA frames
                RXFILTER_MGMT_BEACON_OTHER_BSSID |
                // Receive probe requests
                RXFILTER_MGMT_NONBEACON_OTHER_BSSID |
                RXFILTER_MGMT_NONBEACON_OTHER_BSSID_EX;
            W_RXFILTER2 = RXFILTER2_IGNORE_DS_DS | RXFILTER2_IGNORE_STA_STA
                        | RXFILTER2_IGNORE_STA_DS;
            break;

        case WIFI_FILTERMODE_INTERNET:
            // Receive retransmit frames, and DS to STA frames
            W_RXFILTER  = RXFILTER_MGMT_BEACON_OTHER_BSSID;
            W_RXFILTER2 = RXFILTER2_IGNORE_DS_DS | RXFILTER2_IGNORE_STA_STA
                        | RXFILTER2_IGNORE_STA_DS;
            break;

        case WIFI_FILTERMODE_MULTIPLAYER_HOST:
            // Receive retransmit and multiplayer frames, and STA to DS frames.
            // There is no need to save empty MP replies and MP ACK packets,
            // they are handled automatically by the hardware. All we care about
            // is replies from clients with actual data.
            W_RXFILTER  = RXFILTER_MGMT_BEACON_OTHER_BSSID;
                        // | RXFILTER_MP_EMPTY_REPLY
                        // | RXFILTER_MP_ACK;
            // Stock receivers can answer with a header-only CF-Ack while
            // preparing their first name fragment. Also retain Data+CF-Ack
            // frames that the MAC classifies as ordinary subtype 1 rather
            // than its special multiplayer reply class. ARM9 still checks
            // the reply destination and associated source MAC.
            if (WifiData->reqFlags & WFLAG_REQ_DOWNLOADPLAY_RX)
                W_RXFILTER |= RXFILTER_DATA_SUBTYPE_1 | RXFILTER_MP_EMPTY_REPLY;
            W_RXFILTER2 = RXFILTER2_IGNORE_DS_DS | RXFILTER2_IGNORE_STA_STA
                        | RXFILTER2_IGNORE_DS_STA;
            break;

        case WIFI_FILTERMODE_MULTIPLAYER_CLIENT:
            // Receive retransmit frames and DS to STA frames
            W_RXFILTER  = RXFILTER_MGMT_BEACON_OTHER_BSSID;
            W_RXFILTER2 = RXFILTER2_IGNORE_DS_DS | RXFILTER2_IGNORE_STA_STA
                        | RXFILTER2_IGNORE_STA_DS;
            break;
    }
}


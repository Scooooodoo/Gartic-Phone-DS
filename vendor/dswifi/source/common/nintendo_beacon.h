// SPDX-License-Identifier: MIT
#ifndef GP_NINTENDO_BEACON_H
#define GP_NINTENDO_BEACON_H
#include <string.h>
#include <dswifi_common.h>

// The Nintendo prefix is 24 bytes; the private DSWiFi payload is optional.
// Wii Mii Channel advertises a 20-byte nickname rather than that payload.
static inline bool Wifi_DecodeNintendoVendor(const u8 *data, size_t len,
                                             Wifi_NintendoVendorInfo *info)
{
    if (!data || !info || len < 24 || len > 255 || data[0] != 0 ||
        data[1] != 9 || data[2] != 0xbf || data[3] != 0 ||
        (size_t)data[18] > len - 24)
        return false;
    memset(info, 0, sizeof(*info));
    info->vendor_size = (u8)len;
    memcpy(info->vendor, data, len < sizeof(info->vendor) ? len : sizeof(info->vendor));
    info->game_id = ((u32)data[12] << 24) | ((u32)data[13] << 16) |
                    ((u32)data[14] << 8) | data[15];
    if (data[18] >= 24 && len >= 48)
    {
        info->players_max = data[24];
        info->players_current = data[25];
        info->allows_connections = data[26];
        info->name_len = data[27] > 10 ? 10 : data[27];
        for (unsigned i = 0; i < 10; ++i)
            info->name[i] = data[28+i*2] | ((u16)data[29+i*2] << 8);
    }
    return true;
}

// Native WM replaces the beacon SSID when joining a Nintendo game parent.
// The first eight bytes are GGID, TGID, reserved; Mii Channel uses zero child data.
static inline bool Wifi_NintendoBuildSSID(const Wifi_NintendoVendorInfo *info,
                                          u8 ssid[32])
{
    if (!info || !ssid || info->vendor_size < 24 ||
        info->vendor[0] != 0 || info->vendor[1] != 9 ||
        info->vendor[2] != 0xbf || info->vendor[3] != 0 ||
        info->vendor[8] != 1 || info->vendor[9] != 0 ||
        info->vendor[18] > info->vendor_size - 24)
        return false;
    memset(ssid, 0, 32);
    memcpy(ssid, info->vendor + 12, 6);
    return true;
}
#endif

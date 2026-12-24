// SPDX-License-Identifier: MIT
#ifndef GP_NINTENDO_SIGNAL_H
#define GP_NINTENDO_SIGNAL_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// Nintendo WM decodes the gain bit before averaging. Byte zero can be a
// real sample; missing packets are tracked separately, never as raw RSSI 0.
static inline unsigned Wifi_NintendoDecodeRssi(uint8_t raw)
{
    return (raw >> 2) + ((raw & 2) ? 0 : 25);
}

// The selector is WMGameInfo.reserved[0], byte 11 of the Nintendo vendor IE.
// Nintendo's WM applies the raised thresholds when this field equals 8.
static inline unsigned Wifi_NintendoLinkLevel(unsigned average, uint8_t selector)
{
    unsigned first = selector == 8 ? 22 : 8;
    return average < first ? 0 : average < first + 6 ? 1 : average < first + 12 ? 2 : 3;
}

typedef struct {
    uint8_t samples[32], next, pending, raw_min, raw_max;
    uint16_t sum;
    bool seeded, observed;
} Wifi_NintendoSignalHistory;

static inline void Wifi_NintendoSignalReset(Wifi_NintendoSignalHistory *s)
{
    memset(s, 0, sizeof(*s));
}

static inline void Wifi_NintendoSignalObserve(Wifi_NintendoSignalHistory *s, uint16_t raw)
{
    // Hardware stores maximum RSSI in the low byte and minimum in the high.
    // WM's MP path uses the minimum, then the weakest sample in each frame.
    uint8_t strength = Wifi_NintendoDecodeRssi(raw >> 8);
    if (!s->observed || strength < s->pending)
        s->pending = strength;
    s->raw_min = raw >> 8;
    s->raw_max = raw & 255;
    s->observed = true;
}

static inline uint32_t Wifi_NintendoSignalTick(Wifi_NintendoSignalHistory *s, uint8_t selector)
{
    if (!s->seeded)
    {
        if (!s->observed)
            return 0;
        memset(s->samples, s->pending, sizeof(s->samples));
        s->sum = s->pending * 32;
        s->seeded = true;
    }
    // WM inserts decoded strength 4 when no MP packet arrived this frame.
    uint8_t sample = s->observed ? s->pending : 4;
    s->sum = s->sum - s->samples[s->next] + sample;
    s->samples[s->next] = sample;
    s->next = (s->next + 1) & 31;
    s->observed = false;
    unsigned average = s->sum >> 5;
    return Wifi_NintendoLinkLevel(average, selector) | (average << 8) |
           ((uint32_t)s->raw_min << 16) | ((uint32_t)s->raw_max << 24);
}
#endif

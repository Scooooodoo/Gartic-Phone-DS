// SPDX-License-Identifier: MIT
// Keep an active local-wireless radio awake. POWER_TX bit 1 inhibits automatic
// sleep after the post-beacon interval; clearing it enables that sleep. The
// hardware mode/reset and normal library stop still control shutdown.
#ifndef GPDS_ACTIVE_POWER_H__
#define GPDS_ACTIVE_POWER_H__

#include "arm7/ntr/registers.h"

static inline void Wifi_NTR_InhibitAutomaticSleep(void)
{
    W_POWER_TX |= 2;
    W_POWER_048 = 0;
}

#endif

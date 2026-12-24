// SPDX-License-Identifier: MIT
#ifndef GP_ARM7_NTR_SIGNAL_H
#define GP_ARM7_NTR_SIGNAL_H

#include "common/common_ntr_defs.h"

void Wifi_NTR_ObserveLinkSignal(const Wifi_RxHeader *rx, int macbase, int framelen);
void Wifi_NTR_UpdateLinkSignal(void);

#endif

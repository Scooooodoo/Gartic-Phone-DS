#pragma once
#include <nds/ndstypes.h>
#include <assert.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
int enterCriticalSection(void);
void leaveCriticalSection(int old);
#define FIFO_DSWIFI 7
void fifoSetValue32Handler(int channel,void (*handler)(u32,void*),void* context);
#ifdef __cplusplus
}
#endif

// Compile the original ARM7 writer with its own CPU headers; replace only the
// listen-interval hardware register. The real queue bytes are inspected by ARM9's test.
#include <nds.h>
typedef volatile u16 vu16;
#include "arm7/ntr/registers.h"
#undef W_LISTENINT
#define W_LISTENINT 10
#include "arm7/ntr/ieee_802_11/header.c"
#include "arm7/ntr/ieee_802_11/association.c"

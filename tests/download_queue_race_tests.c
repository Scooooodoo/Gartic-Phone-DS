// Run the real ARM7 dispatcher with a pending WiFi interrupt at the critical
// section boundary. libnds invokes FIFO callbacks with interrupts enabled.
#include <stdio.h>
#include <string.h>
#include <nds.h>
#include "arm7/ntr/registers.h"
static u16 registers[0x1000], mac[0x1000];
#undef WIFI_REG
#define WIFI_REG(offset) registers[((offset)&0x1fff)/2]
#undef W_MACMEM
#define W_MACMEM(offset) mac[((offset)&0x1fff)/2]
#include "arm7/ntr/tx_queue.c"
static Wifi_MainStruct shared;
volatile Wifi_MainStruct *WifiData = &shared;
static int ime = 1;
static bool pending;
static unsigned beacons, copies;
int enterCriticalSection(void)
{
    // An IRQ can arrive immediately before IME is cleared. The old dispatcher
    // has already read the packet type here; its nested copy then takes the
    // following packet while retaining the previous packet's type.
    if (pending && ime) {
        pending = false;
        ime = 0;
        Wifi_TxAllQueueFlush();
        ime = 1;
    }
    int old = ime;
    ime = 0;
    return old;
}
void leaveCriticalSection(int old) { ime = old; }
void Wifi_NTR_KeepaliveCountReset(void) {}
uint32_t Wifi_Random(void) { return 0; }
void Wifi_BeaconSetup(void) { ++beacons; }
void Wifi_MACWrite(const u16 *src, u32 base, int length)
{
    assert(base + (unsigned)length <= sizeof(mac));
    memcpy((u8 *)mac + base, src, (size_t)length);
    ++copies;
}
static void enqueue(u32 type, u16 fc)
{
    const u32 size = 80, at = shared.txbufWrite;
    u8 *p = (u8 *)shared.txbufData;
    memset(p + at + 4, 0, size);
    Wifi_TxHeader *tx = (void *)(p + at + 4);
    tx->tx_rate = 0x14;
    tx->tx_length = size - sizeof(*tx);
    IEEE_DataFrameHeader *ieee = (void *)(p + at + 4 + sizeof(*tx));
    ieee->frame_control = fc;
    if (type & WFLAG_SEND_AS_CMD) {
        write_u32((u8 *)ieee + sizeof(*ieee), 0x0002016a);
    }
    shared.txbufWrite = at + 4 + size;
    write_u32(p + shared.txbufWrite, 0);
    write_u32(p + at, size | type);
}
int main(void)
{
    shared.clients.aid_mask = 3;
    enqueue(WFLAG_SEND_AS_CMD, TYPE_DATA_CF_POLL | FC_FROM_DS);
    pending = true;
    Wifi_TxAllQueueFlush();
    assert(!pending && ime == 1 && shared.txbufRead == shared.txbufWrite);
    assert(copies == 1 && shared.cmdStarted == 1);
    puts("PASS ARM7 nested transmit flush cannot consume the empty stop marker or advance read beyond write");

    memset(&shared, 0, sizeof(shared));
    memset(registers, 0, sizeof(registers));
    memset(mac, 0, sizeof(mac));
    copies = beacons = 0;
    shared.clients.aid_mask = 3;
    enqueue(WFLAG_SEND_AS_BEACON, TYPE_BEACON);
    enqueue(WFLAG_SEND_AS_CMD, TYPE_DATA_CF_POLL | FC_FROM_DS);
    pending = true;
    Wifi_TxAllQueueFlush();
    assert(!pending && ime == 1);
    assert(shared.txbufRead == shared.txbufWrite);
    assert(copies == 2 && beacons == 1 && shared.cmdStarted == 1);
    assert(W_MACMEM(MAC_BEACON_START_OFFSET + HDR_TX_SIZE) == TYPE_BEACON);
    assert(W_MACMEM(MAC_CMDBUF_START_OFFSET + HDR_TX_SIZE) ==
           (TYPE_DATA_CF_POLL | FC_FROM_DS));
    puts("PASS ARM7 interrupt at transmit dispatch cannot consume a different packet with a stale frame type");

    enqueue(WFLAG_SEND_AS_CMD, TYPE_DATA_CF_POLL | FC_FROM_DS);
    u32 before = shared.txbufRead;
    W_TXBUSY = TXBIT_CMD;
    Wifi_TxAllQueueFlush();
    assert(shared.txbufRead == before && ime == 1 && copies == 2);
    ime = 0;
    Wifi_TxAllQueueFlush();
    assert(shared.txbufRead == before && ime == 0 && copies == 2);
    W_TXBUSY = 0;
    Wifi_TxAllQueueFlush();
    assert(shared.txbufRead == shared.txbufWrite && ime == 0);
    assert(shared.cmdStarted == 2 && copies == 3);
    puts("PASS ARM7 busy and interrupt-context queue paths preserve IME and keep queued commands intact");
    memset(&shared,0,sizeof(shared));memset(registers,0,sizeof(registers));ime=1;
    shared.clients.aid_mask=3;shared.downloadTxPending=1;
    enqueue(WFLAG_SEND_AS_CMD|WFLAG_SEND_DOWNLOAD,TYPE_DATA_CF_POLL|FC_FROM_DS);
    Wifi_TxAllQueueFlush();
    assert(shared.downloadTxPending==2 && shared.txbufRead==shared.txbufWrite);
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_STATUS)=5;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_CLIENT_BITS)=2;
    W_TX_RETRYLIMIT=1;Wifi_Intr_MultiplayCmdDone();
    assert(shared.downloadTxPending==2 && shared.downloadTxRetries==1 && !shared.downloadTxCompleted);
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_STATUS)=1;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_CLIENT_BITS)=0;
    Wifi_Intr_MultiplayCmdDone();
    assert(!shared.downloadTxPending && shared.downloadTxCompleted==1 && !shared.downloadTxFailed && shared.downloadTxResult==1);
    Wifi_Intr_MultiplayCmdDone();assert(shared.downloadTxCompleted==1);
    puts("PASS actual ARM7 Download Play credit survives hardware retries and releases exactly once at final completion");
    shared.downloadTxPending=1;
    Wifi_Intr_MultiplayCmdDone();assert(shared.downloadTxPending==1 && shared.downloadTxCompleted==1);
    enqueue(WFLAG_SEND_AS_CMD|WFLAG_SEND_DOWNLOAD,TYPE_DATA_CF_POLL|FC_FROM_DS);
    u32 queued=shared.txbufRead;W_IF=IRQ_MULTIPLAY_CMD_DONE;
    Wifi_TxAllQueueFlush();assert(shared.txbufRead==queued && shared.downloadTxPending==1);
    W_IF=0;Wifi_TxAllQueueFlush();assert(shared.downloadTxPending==2);
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_STATUS)=5;W_TX_RETRYLIMIT=0;
    W_MACMEM(MAC_CMDBUF_START_OFFSET+HDR_TX_CLIENT_BITS)=2;
    Wifi_Intr_MultiplayCmdDone();
    assert(!shared.downloadTxPending && shared.downloadTxFailed==1 && shared.downloadTxCompleted==2 && shared.downloadTxResult==0x20005);
    puts("PASS pending old command IRQ cannot release or overwrite a queued Download Play command; retry exhaustion reports failure");
    for(unsigned state=1;state<=2;++state){
        shared.downloadTxPending=state;
        enqueue(WFLAG_SEND_AS_CMD|WFLAG_SEND_DOWNLOAD,TYPE_DATA_CF_POLL|FC_FROM_DS);
        u32 completed=shared.downloadTxCompleted;
        Wifi_TxDownloadCancel();
        assert(!shared.downloadTxPending && shared.txbufRead==shared.txbufWrite && !W_TXBUF_CMD);
        assert(shared.downloadTxCompleted==completed+1 && ime==1);
        Wifi_TxDownloadCancel();assert(shared.downloadTxCompleted==completed+1);
        W_IF=0; // Fake registers do not implement write-one-to-clear.
    }
    puts("PASS actual ARM7 queued and in-flight cancellation drain the old AP exactly once before rehosting");
    enqueue(WFLAG_SEND_AS_CMD,TYPE_DATA_CF_POLL|FC_FROM_DS);
    u32 completed=shared.downloadTxCompleted;
    W_IF=IRQ_MULTIPLAY_CMD_DONE;
    Wifi_TxDownloadCancel();
    assert(shared.txbufRead==shared.txbufWrite && !shared.downloadTxPending);
    assert(shared.downloadTxCompleted==completed && ime==1);
    puts("PASS actual ARM7 leaving an ordinary game room discards stale commands without fabricating a Download Play completion");
}

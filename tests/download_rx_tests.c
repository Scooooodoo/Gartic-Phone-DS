// Run the real ARM7 MAC DMA and RX queue code. Only registers, DMA execution
// and radio frame classification are substituted; shared queue writes are real.
#include <stdio.h>
#include <stdint.h>
#include <nds.h>
#include "arm7/ntr/registers.h"
static u16 registers[0x1000],mac[0x1000];
#undef WIFI_REG
#define WIFI_REG(offset) registers[((offset)&0x1fff)/2]
#undef W_MACMEM
#define W_MACMEM(offset) mac[((offset)&0x1fff)/2]
#define DMA_SRC_FIX (1u<<24)
#define DMA_DST_FIX (1u<<23)
#define DMA_16_BIT 0u
#define DMA_START_NOW 0u
#define DMA_ENABLE (1u<<31)
static unsigned dma_calls,processed,sync_calls;
static void dmaSetParams(int channel,const void *source,void *dest,u32 flags) {
    assert(channel==3);unsigned count=flags&0xffff;
    // Old MACRead(...,0) enabled DMA with count zero: hardware copies 128 KiB.
    assert(count>0 && count<=0x1000);++dma_calls;
    if(flags&DMA_SRC_FIX) {
        assert(source==(const void*)&W_RXBUF_RD_DATA);
        u16 *out=dest;unsigned at=W_RXBUF_RD_ADDR;
        for(unsigned i=0;i<count;++i){out[i]=W_MACMEM(at);at+=2;if(at==W_RXBUF_END)at=W_RXBUF_BEGIN;}
    } else {
        assert(flags&DMA_DST_FIX);assert(dest==(void*)&W_TXBUF_WR_DATA);
        const u16 *in=source;for(unsigned i=0;i<count;++i)W_MACMEM(W_TXBUF_WR_ADDR+i*2)=in[i];
    }
}
static int dmaBusy(int channel){assert(channel==3);return 0;}
void fifoSendValue32(int channel,u32 value);
void fifoSetAddressHandler(int channel,void (*handler)(void*,void*),void *context);
#include "arm7/ntr/mac.c"
#include "arm7/ipc.c"
#include "arm7/ntr/rx_queue.c"
static Wifi_MainStruct shared;
int enterCriticalSection(void){return 1;}
void leaveCriticalSection(int old){assert(old==1);}
void fifoSendValue32(int channel,u32 value){(void)channel;(void)value;++sync_calls;}
void Wifi_NTR_KeepaliveCountReset(void){}
int Wifi_ProcessReceivedFrame(int base,int size){(void)base;assert(size>=HDR_RX_SIZE+4);++processed;return WFLAG_PACKET_DATA;}
int main(void) {
    WifiData=&shared;W_RXBUF_BEGIN=MAC_RXBUF_START_OFFSET;W_RXBUF_END=MAC_RXBUF_END_OFFSET;
    u16 dest[4]={0x1234,0x5678,0x9abc,0xdef0};
    Wifi_MACRead(dest,W_RXBUF_BEGIN,0,0);Wifi_MACRead(dest,W_RXBUF_BEGIN,0,-1);
    Wifi_MACWrite(dest,0,0);Wifi_MACWrite(dest,0,-1);
    assert(!dma_calls && dest[0]==0x1234 && dest[3]==0xdef0);
    // Odd and wrapped copies still use the right positive DMA count.
    W_MACMEM(W_RXBUF_END-2)=0x4321;W_MACMEM(W_RXBUF_BEGIN)=0x8765;
    Wifi_MACRead(dest,W_RXBUF_END-2,0,3);
    assert(dma_calls==1 && dest[0]==0x4321 && dest[1]==0x8765 && dest[2]==0x9abc);
    Wifi_MACWrite(dest,0,3);assert(dma_calls==2 && W_MACMEM(0)==0x4321 && W_MACMEM(2)==0x8765);
    // A zero-byte record immediately before a real data frame must not be
    // classified using the next record or start a DMA. Advance past it once.
    memset(mac,0,sizeof(mac));unsigned base=W_RXBUF_BEGIN;
    W_MACMEM(base+HDR_RX_SIZE+HDR_RX_IEEE_FRAME_SIZE)=24;
    W_MACMEM(base+HDR_RX_SIZE*2)=0x0808;
    W_RXBUF_READCSR=base/2;W_RXBUF_WRCSR=(base+HDR_RX_SIZE*2+24)/2;
    unsigned before=dma_calls;Wifi_RxQueueFlush();
    assert(W_RXBUF_READCSR==W_RXBUF_WRCSR && processed==1 && dma_calls==before+1 && sync_calls==1);
    assert(shared.rxbufWrite==28 && read_u32(shared.rxbufData)==24 && read_u32(shared.rxbufData+28)==0);
    assert(!shared.txbufRead && !shared.txbufWrite);
    // A corrupt length cannot wrap an out-of-range cursor through MAC RAM.
    W_MACMEM(base+HDR_RX_IEEE_FRAME_SIZE)=0xffff;
    W_RXBUF_READCSR=base/2;W_RXBUF_WRCSR=(base+64)/2;before=dma_calls;
    Wifi_RxQueueFlush();assert(W_RXBUF_READCSR==W_RXBUF_WRCSR && dma_calls==before && processed==1);
    assert(shared.stats[WSTAT_RXQUEUEDLOST]==1);
    puts("PASS actual ARM7 RX: zero/negative DMA lengths, odd/wrapped copies, empty records, corrupt lengths and adjacent TX cursors");
}

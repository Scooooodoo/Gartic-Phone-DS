#include "app.hpp"
#include "mii_native.hpp"
#include "input_queue.hpp"
#ifndef GARTIC_GUEST
#include "mii_music.hpp"
#include "download_cadence.hpp"
#endif
#include <nds.h>
#include <ctime>
#include <cstdlib>
#include <new>
#include <algorithm>

// Construct the large state in zero-initialized RAM, rather than embedding
// almost a megabyte of zeroes in the ROM and the Download Play payload.
alignas(gp::App) static uint8_t appMemory[sizeof(gp::App)];
#ifndef GARTIC_GUEST
static gp::InputQueue creatorInput;
static volatile bool collectCreatorInput=false;
static uint16_t lastTouchX=0,lastTouchY=0;
// Local wireless links the no-IP DSWiFi library, whose ARM9 side does not
// allocate timer 3. Only the unused lwIP backend would own this timer. The
// callback is deliberately empty: IRQ dispatch wakes the cooperative waiter.
static void downloadWake(){}
static void creatorVBlank(){
    if(!collectCreatorInput)return;
    scanKeys();touchPosition touch{};const uint32_t held=keysHeld(),down=keysDown(),up=keysUp();
    uint16_t x=lastTouchX,y=lastTouchY;
    if(held&KEY_TOUCH){touchRead(&touch);x=touch.px;y=touch.py;}
    if(down || up || ((held&KEY_TOUCH) && (x!=lastTouchX || y!=lastTouchY))){
        ++gp::miiNativeStats.inputSamples;
        if(!creatorInput.push({down,held,up,x,y}))++gp::miiNativeStats.inputDrops;
    }
    lastTouchX=x;lastTouchY=y;
}
#endif
static uint32_t hardwareTicks() {
    uint16_t high,low,check;
    do { high=TIMER_DATA(1);low=TIMER_DATA(0);check=TIMER_DATA(1); } while(high!=check);
    return uint32_t(high)<<16|low;
}
#ifdef GARTIC_GUEST
// Patched only in the unsigned second-stage payload, before transfer.
static volatile const uint8_t downloadBootRecord[32] __attribute__((used)) = {
    'G','P','D','S','B','T','0','4',0,0,0,0,
    uint8_t(gp::DOWNLOAD_BUILD),uint8_t(gp::DOWNLOAD_BUILD>>8),uint8_t(gp::DOWNLOAD_BUILD>>16),uint8_t(gp::DOWNLOAD_BUILD>>24),
    0,0,0,0,0,0,1,3,0,0,0,0,0,0,0,0
};
#endif
int main() {
    gp::App& app = *new(appMemory) gp::App;
    videoSetMode(MODE_5_2D); videoSetModeSub(MODE_5_2D);
    powerOff(POWER_3D_CORE | POWER_MATRIX);
    vramSetBankA(VRAM_A_MAIN_BG); vramSetBankC(VRAM_C_SUB_BG); lcdMainOnTop();
    int mainBg = bgInit(2, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
    int subBg = bgInitSub(2, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
    alignas(4) uint16_t colors[256]; gp::palette(colors);
    // ARM9 stack memory is in DTCM, which the DMA controller cannot read.
    for (int i = 0; i < 256; ++i) { BG_PALETTE[i] = colors[i]; BG_PALETTE_SUB[i] = colors[i]; }
    std::srand(unsigned(std::time(nullptr)));
    // Two free ARM9 timers form a 32-bit counter. The upper timer cascades
    // in hardware, so delayed interrupts cannot lose a low-timer overflow.
    // libnds reserves timer 2 for its system counter. Timer 3 is available
    // here because the game uses DSWiFi's no-IP backend (not lwIP).
    TIMER_CR(0)=TIMER_CR(1)=0;TIMER_DATA(0)=TIMER_DATA(1)=0;
    TIMER_CR(1)=TIMER_ENABLE|TIMER_CASCADE;
    TIMER_CR(0)=TIMER_ENABLE|ClockDivider_1024;
    gp::TickAccumulator clock;
#ifdef GARTIC_GUEST
    uint8_t record[32];for(int i=0;i<32;++i)record[i]=downloadBootRecord[i];
    gp::GuestBoot boot=gp::decodeGuestBoot(record);app.initialize(true,&boot);
#else
    app.initialize(false);
    irqSet(IRQ_VBLANK,creatorVBlank);irqEnable(IRQ_VBLANK);
    gp::InputSample current;
    gp::DownloadCadence downloadCadence;
    bool downloadWakeActive=false;
#endif
    while (true) {
#ifndef GARTIC_GUEST
        const bool downloading=app.servicingDownload();
        if(downloading!=downloadWakeActive){
            if(downloading){
                REG_IF=IRQ_TIMER3;
                timerStart(3,ClockDivider_64,TIMER_FREQ_64(1000),downloadWake);
            }else{
                timerStop(3);irqDisable(IRQ_TIMER3);REG_IF=IRQ_TIMER3;
            }
            downloadWakeActive=downloading;
        }
        if(downloading){
            uint32_t serviceNow=uint32_t(clock.update(hardwareTicks())*1024000ULL/BUS_CLOCK);
            if(!downloadCadence.uiDue(serviceNow)){
                if(downloadCadence.serviceDue(serviceNow)){app.serviceDownload(serviceNow);downloadCadence.serviced(serviceNow);}
                // Let the ARM9 halt between service deadlines while SDK
                // threads and all radio/FIFO interrupts remain available.
                // A 1 ms wake preserves the 2 ms sender / 16 ms input cadence.
                cothread_yield_irq(IRQ_TIMER3);continue;
            }
        }else
#endif
        cothread_yield_irq(IRQ_VBLANK);
#if !defined(GARTIC_GUEST)
        gp::serviceNativeMiiPreview();
#endif
        uint32_t now=uint32_t(clock.update(hardwareTicks())*1024000ULL/BUS_CLOCK);
#ifndef GARTIC_GUEST
        downloadCadence.frame(now);
#endif
        const uint32_t frameStart=hardwareTicks();
        bool redraw;
#ifndef GARTIC_GUEST
        if(collectCreatorInput){
            gp::InputSample sample;
            while(creatorInput.pop(sample)){
                current=sample;app.frame(now,sample.down,sample.held,sample.up,sample.x,sample.y,false);
                if(!app.editingMii())break;
            }
            redraw=app.frame(now,0,current.held,0,current.x,current.y);
        }else{
#endif
            scanKeys();touchPosition touch{};uint32_t held=keysHeld();if(held&KEY_TOUCH)touchRead(&touch);
            redraw=app.frame(now,keysDown(),held,keysUp(),touch.px,touch.py);
#ifndef GARTIC_GUEST
            current={0,held,0,touch.px,touch.py};
        }
        const bool editing=app.editingMii();
        if(editing!=collectCreatorInput){collectCreatorInput=false;creatorInput.clear();collectCreatorInput=editing;}
        gp::updateMiiMusic(app.inMiiSection(),now);
#endif
        if(redraw){
            DC_FlushRange(app.top.pixels, sizeof(app.top.pixels));
            DC_FlushRange(app.bottom.pixels, sizeof(app.bottom.pixels));
            dmaCopyHalfWords(1, app.top.pixels, bgGetGfxPtr(mainBg), sizeof(app.top.pixels));
            dmaCopyHalfWords(1, app.bottom.pixels, bgGetGfxPtr(subBg), sizeof(app.bottom.pixels));
        }
#if !defined(GARTIC_GUEST)
        if(gp::nativeMiiPreviewActive())gp::miiNativeStats.maxFrameTicks=std::max(gp::miiNativeStats.maxFrameTicks,hardwareTicks()-frameStart);
#else
        (void)frameStart;
#endif
    }
}


#pragma once
#ifndef GARTIC_GUEST
#include "mii_import.hpp"

namespace gp {
// Native WM port 4, independent of Gartic's application packet protocol.
// Counters and commands were checked against the user's IMWE reference ROM.
class WiiMiiReceiver {
public:
    enum class Stage { Off, Nickname, Waiting, Receipt, Confirm, Finishing, Complete, Error, Closing };
    Stage stage=Stage::Off;
    Avatar avatar;
    MiiImportReport importReport;
    uint8_t receivedData[74]{};
    bool haveReceivedData=false,captureHandled=false;
    uint32_t packets=0,accepted=0,rejected=0,duplicates=0,unexpected=0,revision=0;
    uint8_t lastCommand=0,lastCounter=0;
    uint16_t lastHeader=0;
    char error[64]{};
    void begin(const uint16_t* name,size_t length,uint32_t now);
    bool input(const uint8_t* data,size_t size,unsigned aid,uint32_t now);
    void tick(uint32_t now);
    size_t reply(uint8_t* out,size_t capacity) const;
    void queued(uint32_t now);
    // The final E0 is best effort. Completion does not wait for the Wii to
    // close after it has acknowledged the full receipt exchange.
    bool disconnected();
    const char* label() const;
private:
    uint8_t tx_[24]{};
    uint8_t previousData_[78]{};
    uint8_t previousSize_=0;
    uint8_t txSize_=0,previous_=0;
    bool havePrevious_=false,valid_=false,receiptConfirmed_=false;
    uint32_t lastActivity_=0,stageAt_=0;
    void command(uint8_t counter,uint8_t value,uint8_t status=0);
    void completeReceipt();
    bool application(const uint8_t* p,size_t size,uint32_t now);
};
}
#endif

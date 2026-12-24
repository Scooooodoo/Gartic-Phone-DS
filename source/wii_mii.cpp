#include "wii_mii.hpp"
#ifndef GARTIC_GUEST
namespace gp {
namespace {
uint16_t word(const uint8_t* p){return uint16_t(p[0]|unsigned(p[1])<<8);}
bool known(uint8_t command,size_t size){
    if(command==0x10)return size==78;
    switch(command){case 0x20:case 0x30:case 0x40:case 0x50:case 0xd0:case 0xe0:return size==4;default:return false;}
}
}
void WiiMiiReceiver::begin(const uint16_t* name,size_t length,uint32_t now){
    *this=WiiMiiReceiver{};stage=Stage::Nickname;lastActivity_=stageAt_=now;
    command(1,0xf0);txSize_=24;
    for(size_t i=0;i<10 && i<length && name;++i){tx_[4+i*2]=uint8_t(name[i]);tx_[5+i*2]=uint8_t(name[i]>>8);}
}
void WiiMiiReceiver::command(uint8_t counter,uint8_t value,uint8_t status){
    tx_[0]=counter;tx_[1]=0;tx_[2]=value;tx_[3]=status;txSize_=4;++revision;
}
bool WiiMiiReceiver::application(const uint8_t* p,size_t size,uint32_t now){
    lastCounter=p[0];lastCommand=p[2];
    if(p[1] || !known(p[2],size)){++rejected;return false;}
    if(havePrevious_ && p[0]==previous_){
        if(size!=previousSize_ || std::memcmp(previousData_,p,size)){++unexpected;return false;}
        ++duplicates;lastActivity_=now;return true;
    }
    if(p[0]!=uint8_t(tx_[0]+1)){++unexpected;return false;}
    if(p[3]){++rejected;return false;}
    bool handled=false;
    if(p[2]==0xe0){
        // The retail receiver honors E0 without another application ACK. It
        // asks the lower layer to disconnect. After 50, the Mii is confirmed.
        if(valid_ && receiptConfirmed_)stage=Stage::Complete;
        else{if(haveReceivedData && !valid_)miiImportMessage(importReport,error,sizeof(error));else std::strcpy(error,valid_?"The Wii canceled the transfer.":"The Wii ended the transfer.");stage=Stage::Error;}
        handled=true;
    }else if((stage==Stage::Nickname || stage==Stage::Waiting) && p[2]==0xd0){
        stage=Stage::Waiting;command(uint8_t(p[0]+1),0xd0);handled=true;
    }else if(stage==Stage::Waiting && p[2]==0x10){
        std::memcpy(receivedData,p+4,74);haveReceivedData=true;captureHandled=false;
        valid_=importWiiMiiWireless(receivedData,74,avatar,&importReport);
        command(uint8_t(p[0]+1),0x20,valid_?0:4);stage=Stage::Receipt;handled=true;
    }else if(stage==Stage::Receipt && p[2]==0x30){
        command(uint8_t(p[0]+1),0x40);stage=Stage::Confirm;handled=true;
    }else if(stage==Stage::Confirm && p[2]==0x50){
        receiptConfirmed_=true;
        command(uint8_t(p[0]+1),0xd0);stage=Stage::Finishing;handled=true;
    }else if(stage==Stage::Finishing && p[2]==0xd0){
        // The Wii has acknowledged our final D0. Offer the reference E0 end
        // message, then open the preview without waiting for a Wii close.
        command(uint8_t(p[0]+1),0xe0);stage=Stage::Closing;handled=true;
    }
    if(!handled){++unexpected;return false;}
    previous_=p[0];previousSize_=uint8_t(size);std::memcpy(previousData_,p,size);
    havePrevious_=true;lastActivity_=now;stageAt_=now;++accepted;return true;
}
bool WiiMiiReceiver::input(const uint8_t* data,size_t size,unsigned aid,uint32_t now){
    ++packets;
    if(stage==Stage::Off || stage==Stage::Error || stage==Stage::Complete)return false;
    if(!data || size>1024 || aid<1 || aid>15){++rejected;return false;}
    // Validate the entire aggregate before allowing any state transition.
    // A zero halfword count denotes 512 bytes in Nintendo's native WM format.
    for(unsigned pass=0;pass<2;++pass){
        size_t at=0;
        while(at<size){
            if(size-at<2){++rejected;return false;}
            uint16_t header=word(data+at);at+=2;
            size_t length=(header&255)?size_t(header&255)*2:512;
            unsigned port=(header>>8)&15;
            size_t footer=(port&8?2:0)+(header&0x1000?2:0);
            if(size-at<length+footer){++rejected;return false;}
            bool addressed=!(header&0x1000) || (word(data+at+length+(port&8?2:0))&(1u<<aid));
            if(port==4 && addressed){
                if(length<4 || !known(data[at+2],length)){++rejected;return false;}
                if(pass){lastHeader=header;application(data+at,length,now);}
            }
            at+=length+footer;
        }
    }
    return true;
}
void WiiMiiReceiver::queued(uint32_t){
    if(stage==Stage::Closing)completeReceipt();
}
void WiiMiiReceiver::completeReceipt(){
    if(valid_ && receiptConfirmed_)stage=Stage::Complete;
    else{stage=Stage::Error;miiImportMessage(importReport,error,sizeof(error));}
}
bool WiiMiiReceiver::disconnected(){
    if(stage!=Stage::Closing)return false;
    completeReceipt();
    return true;
}
void WiiMiiReceiver::tick(uint32_t now){
    if(stage==Stage::Off || stage==Stage::Error || stage==Stage::Complete)return;
    if(now-lastActivity_>15000 || (stage!=Stage::Waiting && now-stageAt_>30000)){
        std::strcpy(error,stage==Stage::Closing?"Could not send the final DS reply. Please retry.":"The Wii stopped replying. Please retry.");stage=Stage::Error;
    }
}
size_t WiiMiiReceiver::reply(uint8_t* out,size_t capacity)const{
    if(!txSize_ || !out || capacity<size_t(txSize_)+2)return 0;
    out[0]=txSize_/2;out[1]=4;std::memcpy(out+2,tx_,txSize_);return size_t(txSize_)+2;
}
const char* WiiMiiReceiver::label()const{
    switch(stage){case Stage::Off:return "Starting wireless...";case Stage::Nickname:return "Introducing this DS...";case Stage::Waiting:return "Drag a Mii onto this DS on the Wii.";
    case Stage::Receipt:return "Mii received. Confirming...";case Stage::Confirm:return "Finishing the transfer...";case Stage::Finishing:return "Sending the final acknowledgment...";
    case Stage::Closing:return "Mii received. Opening the preview...";
    case Stage::Complete:return "Mii received!";case Stage::Error:return error;}
    return "";
}
}
#endif

#pragma once
#ifndef GARTIC_GUEST
#include "core.hpp"
#include <cstdio>
namespace gp {
class DrawingStorage {
public:
    ~DrawingStorage(){cancel();}
    bool begin();
    bool beginRound(const Archive* archive,unsigned players,unsigned rounds,uint16_t frameMs=0);
    void advance(const uint8_t* packed);
    void cancel();
    bool busy()const{return file_!=nullptr || roundArchive_!=nullptr;}
    unsigned progress()const{return roundTotal_?(roundSaved_*HEIGHT+(file_?rows_:0))*100/(roundTotal_*HEIGHT):rows_*100/HEIGHT;}
    unsigned drawingCount()const{return roundTotal_;}
    unsigned savedCount()const{return roundSaved_;}
    const char* message()const{return message_;}
    const char* filename()const{return filename_;}
    bool browse(int direction,uint8_t* packed);
    unsigned galleryCount()const{return galleryCount_;}
    unsigned galleryPosition()const{return galleryPosition_;}
    bool galleryReady()const{return galleryReady_;}
    bool galleryAnimation()const{return galleryAnimation_;}
    unsigned galleryFrameCount()const{return galleryFrameCount_;}
    unsigned galleryFrame()const{return galleryFrame_;}
    unsigned galleryFrameMs()const{return galleryFrameMs_;}
    bool showGalleryFrame(unsigned frame,uint8_t* packed);
#ifndef __NDS__
    void setRoot(const char* root);
#endif
private:
    FILE* file_=nullptr;
    const Archive* roundArchive_=nullptr;
    uint8_t roundTotal_=0,roundSaved_=0,roundCursor_=0,roundEntries_=0,roundRounds_=0,roundImage_=0;
    uint16_t roundFrameMs_=0,roundFiles_[MAX_ROUNDS]{},fileNumber_=0;
    uint8_t roundAnimations_=0;
    // Preserve IDs referenced by saved animations, including a missing frame.
    // A later save must not reuse that ID and silently alter an older sequence.
    uint8_t reservedDrawings_[1250]{};
    unsigned rows_=0;
    bool mounted_=false;
    bool galleryReady_=false;
    bool galleryAnimation_=false;
    uint8_t galleryFrameCount_=0,galleryFrame_=0;
    uint16_t galleryFrameMs_=0,galleryFiles_[MAX_ROUNDS]{};
    uint16_t galleryNumber_=0,galleryCount_=0,galleryPosition_=0;
    char root_[160]="/data/gartic-phone-ds-public/drawings",temp_[192]{},final_[192]{},filename_[24]{},message_[81]{};
    bool directory();
    bool mount();
    bool loadDrawing(unsigned number,uint8_t* packed);
    void reserveAnimations();
    bool saveAnimation();
    bool beginFile();
    bool advanceFile(const uint8_t* packed);
    bool nextRoundDrawing();
    void finishRound(bool success);
    void releaseRound();
    void cancelFile();
    void fail(const char* reason);
};
}
#endif

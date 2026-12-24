#pragma once
#ifndef GARTIC_GUEST
#include "avatar.hpp"
#include "mii_photo.hpp"
#include "mii_import.hpp"
namespace gp {
class MiiStorage {
public:
    static constexpr int MAX_IMPORTS=64;
    bool mount();
    bool load(Avatar& avatar,MiiPhoto& photo);
    bool save(const Avatar& avatar,const MiiPhoto& photo);
    int scanImports();
    bool importFile(int index,Avatar& avatar);
    bool captureWii(const uint8_t* data,size_t size,const MiiImportReport& report,const char* transfer);
    const char* captureMessage()const{return captureMessage_;}
    const char* importName(int index)const{return index>=0 && index<count_?files_[index]:"";}
    const char* message()const{return message_;}
#ifndef __NDS__
    void setRoot(const char* root); // Portable storage tests use a private directory.
#endif
private:
    bool mounted_=false;
    int count_=0;
    char root_[256]="/data/gartic-phone-ds-public",files_[MAX_IMPORTS][128]{},message_[81]{},captureMessage_[81]{};
    void path(char* out,size_t size,const char* file)const;
    bool ensureDirectories();
};
}
#endif

#pragma once
#include "avatar.hpp"
#ifndef GARTIC_GUEST
namespace gp {
struct MiiImportReport {
    enum class Code { Ok, Size, Checksum, Range, Birthday } code=Code::Ok;
    Avatar decoded;
    const char* field="";
    unsigned value=0,minimum=0,maximum=0;
};
struct MiiField {const char* name;uint8_t Avatar::*member;uint8_t minimum,maximum;};
const MiiField* miiFields(size_t& count);
void miiImportMessage(const MiiImportReport& report,char* out,size_t capacity);
// Convert the native little-endian words to a standard 74-byte .mii export.
// Retain names/IDs and padding exactly, including for a failed validation.
bool normalizeWiiMiiWireless(const uint8_t* data,size_t size,uint8_t out[74]);
}
#endif

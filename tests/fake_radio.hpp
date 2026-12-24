#pragma once
#include "app.hpp"
#include <cstddef>
namespace fake {
void reset();
void deliver(uint32_t frame);
gp::Session& session(int endpoint);
size_t largestObject();
void resetObjectMetric();
void setClockOffset(int endpoint,uint32_t offset);
int downloadAttempts();
void enableDownloads();
void completeDownload(uint8_t device);
void failDownload(uint8_t device);
void failConnections(unsigned count);
void failScans(unsigned count);
gp::Radio& downloadRadio();
uint32_t downloadNonce();
int downloadFinishAttempts();
bool hostUsesGuestRoom();
bool hasSession(int endpoint);
#ifndef GARTIC_GUEST
gp::Radio& wiiRadio();
void configureWii(unsigned count,bool immediate=true);
void announceWii(unsigned count);
void associateWii(uint32_t now);
#endif
}

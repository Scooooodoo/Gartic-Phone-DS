#include "common/nintendo_beacon.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    u8 v[136]={0,9,0xbf,0};v[8]=1;v[12]=0x12;v[13]=4;v[18]=20;v[24]='W';
    Wifi_NintendoVendorInfo n;
    assert(Wifi_DecodeNintendoVendor(v,44,&n));assert(n.vendor_size==44 && n.vendor[24]=='W' && !n.allows_connections && !n.name_len);
    v[19]=1;assert(Wifi_DecodeNintendoVendor(v,44,&n));
    for(size_t i=0;i<44;++i)assert(!Wifi_DecodeNintendoVendor(v,i,&n));
    v[18]=24;v[24]=8;v[25]=3;v[26]=1;v[27]=10;v[28]='B';v[29]=0;
    assert(Wifi_DecodeNintendoVendor(v,48,&n));assert(n.players_max==8 && n.players_current==3 && n.allows_connections==1 && n.name_len==10 && n.name[0]=='B' && n.game_id==0x12040000);
    v[27]=255;assert(Wifi_DecodeNintendoVendor(v,48,&n));assert(n.name_len==10);
    v[18]=112;assert(Wifi_DecodeNintendoVendor(v,136,&n));assert(n.vendor_size==136);
    v[18]=113;assert(!Wifi_DecodeNintendoVendor(v,136,&n));v[18]=24;v[2]=0xbe;assert(!Wifi_DecodeNintendoVendor(v,48,&n));
    assert(!Wifi_DecodeNintendoVendor(NULL,48,&n));
    puts("PASS actual Nintendo IE decoder: short Wii beacons of types 0/1, raw prefix, legacy homebrew fields/order, Download Play length, bounds, OUI and name clamping");
}

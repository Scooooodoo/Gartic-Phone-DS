#include "station_codec.hpp"
#include "download_play.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
#include <fstream>
#include <iterator>
using namespace gp;
std::vector<uint8_t> file(const char* name){std::ifstream f(name,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
int main(){
 auto fixture=file("build/station-codec-fixtures.bin");size_t at=0,count=0;
 while(at<fixture.size()){
  size_t raw=read32(fixture.data()+at),packed=read32(fixture.data()+at+4);at+=8;
  auto* source=fixture.data()+at;auto* compressed=source+raw;std::vector<uint8_t> out(raw+8,0xa5);
  assert(stationExpandedSize(compressed,packed)==raw);assert(unpackStation(compressed,packed,out.data(),raw));assert(!std::memcmp(source,out.data(),raw));
  for(size_t i=raw;i<out.size();++i)assert(out[i]==0xa5);
  assert(!unpackStation(compressed,packed,out.data(),raw-1));assert(!unpackStation(compressed,packed-1,out.data(),raw));
  std::vector<uint8_t> corrupt(compressed,compressed+packed);corrupt[12]=255;assert(!unpackStation(corrupt.data(),packed,out.data(),raw));
  at+=raw+packed;++count;
 }
 assert(count>=20);std::puts("PASS station codec: independent C++ decoding, token boundaries, long runs, distant/overlapping matches, random bytes, truncation, bounds and output canaries");
 auto bundle=file("build/download_play_test_fixture.bin");auto immutable=bundle;DownloadPayload payload;
 assert(payload.load(bundle.data(),bundle.size())==DownloadPayload::Result::Ready);
 auto raw=file("build/v089-raw-guest.bin");size_t binding=0,bindings=0;for(size_t i=0;i+32<=raw.size();++i)
  if(!std::memcmp(raw.data()+i,"GPDSBT04",8) && read32(raw.data()+i+12)==DOWNLOAD_BUILD && raw[i+23]==3){binding=i;++bindings;}
 assert(binding && bindings==1);const uint8_t mac[]={2,3,4,5,6,7};
 for(uint32_t nonce:{1u,0xffffffffu,0x84128292u}){
  assert(payload.bind(mac,nonce));auto& package=payload.package();std::vector<uint8_t> out(raw.size());
  assert(unpackStation(package.guest,package.guestSize,out.data(),out.size()));auto b=decodeGuestBoot(out.data()+binding);assert(b.valid && b.nonce==nonce && !std::memcmp(b.mac,mac,6));
  std::memcpy(out.data()+binding,raw.data()+binding,32);assert(out==raw);assert(bundle==immutable);
 }
 payload.reset();assert(!payload.package().guest);std::puts("PASS compressed Download Play payload: complete decoded layout validation, host binding and CRC after decompression, repeat binding, immutable resource, every other guest byte identical and release");
}

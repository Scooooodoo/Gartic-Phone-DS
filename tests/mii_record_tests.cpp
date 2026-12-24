#include "mii_record.hpp"
#include "mii_import.hpp"
#include <cassert>
#include <cstdio>
#include <array>
using namespace gp;
int main(){
 size_t count;auto* fields=miiFields(count);assert(count==46);unsigned cases=0;
 for(size_t i=0;i<count;++i)for(unsigned value=fields[i].minimum;value<=fields[i].maximum;++value){
  Avatar a;a.*fields[i].member=uint8_t(value);
  if(fields[i].member==&Avatar::birthMonth)a.birthDay=value?1:0;
  if(fields[i].member==&Avatar::birthDay)a.birthMonth=value?1:0;
  assert(validAvatar(a));std::array<uint8_t,74> native,standard;assert(encodeNativeMiiRecord(a,native.data()));Avatar decoded;
  assert(importWiiMiiWireless(native.data(),native.size(),decoded));assert(!std::memcmp(&a,&decoded,sizeof(a)));
  assert(normalizeWiiMiiWireless(native.data(),native.size(),standard.data()));assert(importWiiMii(standard.data(),standard.size(),decoded));assert(!std::memcmp(&a,&decoded,sizeof(a)));
  for(unsigned k=2;k<22;++k)assert(!native[k]);
  for(unsigned k=24;k<32;++k)assert(!native[k]);
  for(unsigned k=54;k<74;++k)assert(!native[k]);
  ++cases;
 }
 for(size_t i=0;i<count;++i){Avatar bad;bad.*fields[i].member=uint8_t(fields[i].maximum+1);assert(!validAvatar(bad));std::array<uint8_t,74> unchanged;unchanged.fill(0xa5);assert(!encodeNativeMiiRecord(bad,unchanged.data()));for(auto v:unchanged)assert(v==0xa5);
  if(fields[i].minimum){bad=Avatar{};bad.*fields[i].member=uint8_t(fields[i].minimum-1);assert(!validAvatar(bad));}
 }
 Avatar invalid;invalid.browRotation=12;std::array<uint8_t,74> output;output.fill(0xa5);assert(!encodeNativeMiiRecord(invalid,output.data()));for(auto v:output)assert(v==0xa5);assert(!encodeNativeMiiRecord(Avatar{},nullptr));
 std::printf("PASS native Mii record: all 46 fields and %u valid individual values round-trip, with invalid-output atomicity\n",cases);
}

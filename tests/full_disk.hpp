#pragma once
#include <cassert>
#include <cerrno>
#include <cstdio>

// Exercise the production stdio failure path without filling a real disk.
inline void fullDisk(FILE*& stream){
#ifdef __APPLE__
    // macOS has no /dev/full; a stdio callback supplies the same ENOSPC.
    assert(!std::fclose(stream));
    stream=funopen(nullptr,nullptr,[](void*,const char*,int)->int{errno=ENOSPC;return -1;},nullptr,nullptr);
    assert(stream);assert(!std::setvbuf(stream,nullptr,_IONBF,0));
#else
    assert(std::freopen("/dev/full","wb",stream));
#endif
}

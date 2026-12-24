#include "modes.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
using namespace gp;
int main(){
    ModeProgram normal;assert(buildModeProgram(GameMode::Normal,8,{},normal));
    for(unsigned mode=0;mode<MODE_COUNT;++mode){
        ModeProgram program;bool built=buildModeProgram(GameMode(mode),8,{},program);assert(built==(mode==0));
        std::ifstream file("build/mode-"+std::to_string(mode)+".bin",std::ios::binary);assert(file);
        std::array<uint8_t,MODE_PROGRAM_BYTES> bytes{};file.read(reinterpret_cast<char*>(bytes.data()),bytes.size());assert(file.gcount()==MODE_PROGRAM_BYTES);
        assert(program.load(bytes.data(),bytes.size()) && program.matches(GameMode(mode),8,{}));
        for(unsigned turn=0;turn<program.rounds();++turn){auto rule=program.rule(turn);assert(rule.kind!=EntryKind::None && (rule.reference==NO_REFERENCE || rule.reference<turn));}
        bytes[232+1]=8;write32(bytes.data()+380,crc32(bytes.data(),380));assert(!program.load(bytes.data(),bytes.size()));
    }
    std::puts("PASS real GARTIC_GUEST build: only Normal can be authored locally; all eight extra host programs load and validate on demand");
}

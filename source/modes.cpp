#include "modes.hpp"
#include <algorithm>
#include <cstdio>

namespace gp {
bool validMode(unsigned mode){return mode<MODE_COUNT;}
const char* modeName(GameMode mode){
    constexpr const char* names[]={"Normal","Knock-Off","Animation","Icebreaker","Complement","Masterpiece","Story","Secret","Sandwich"};
    return validMode(unsigned(mode))?names[unsigned(mode)]:"Unknown";
}
const char* modeDescription(GameMode mode){
    constexpr const char* descriptions[]={
        "Pass sentences and drawings around the room.",
        "Remember a drawing, then copy it with less time each turn.",
        "Draw the next frame. Watch the finished animation together.",
        "Everyone draws their own version of each original sentence.",
        "Finish another player's simple sketch. Keep the original lines.",
        "One drawing, as much time as you need.",
        "Continue a story using only the last sentence.",
        "Write and draw while your own work stays hidden.",
        "Start with words, pass drawings, then describe the last picture."};
    return validMode(unsigned(mode))?descriptions[unsigned(mode)]:"";
}
RoundRule ModeProgram::rule(unsigned round)const{
    if(!valid_ || round>=rounds())return {};
    const auto* p=data_+232+round*16;
    return {EntryKind(p[0]),p[1],p[2],read16(p+4),read16(p+6)};
}
uint32_t ModeProgram::durationMs(unsigned round)const{
    auto r=rule(round);return r.seconds?uint32_t(r.seconds)*1000+r.previewMs:0;
}
bool ModeProgram::matches(GameMode mode,unsigned players,const RoundSettings& settings)const{
    return valid_ && this->mode()==mode && this->players()==players &&
        read16(data_+12)==settings.textSeconds && read16(data_+14)==settings.drawingSeconds;
}
bool ModeProgram::load(const uint8_t* p,size_t n){
    if(!p || n!=MODE_PROGRAM_BYTES || std::memcmp(p,"GPDSMOD1",8) || p[8]!=1 || !validMode(p[9]) ||
       p[10]<2 || p[10]>MAX_PLAYERS || !p[11] || p[11]>MAX_ROUNDS ||
       !validDuration(read16(p+12)) || !validDuration(read16(p+14)) || p[16]>1 || p[17] ||
       read32(p+380)!=crc32(p,380) || read32(p+20))return false;
    if((p[16] && (read16(p+18)<100 || read16(p+18)>2000)) || (!p[16] && read16(p+18)))return false;
    for(unsigned region=0;region<2;++region){unsigned start=region?120:24,end=region?232:120;bool terminated=false;
        for(unsigned i=start;i<end;++i){if(!p[i])terminated=true;else if(terminated || p[i]<32 || p[i]>126)return false;}
        if(!terminated || !p[start])return false;
    }
    for(unsigned i=0;i<MAX_ROUNDS;++i){const auto* r=p+232+i*16;
        if(i>=p[11]){for(unsigned b=0;b<16;++b)if(r[b])return false;continue;}
        if((r[0]!=unsigned(EntryKind::Text) && r[0]!=unsigned(EntryKind::Image)) ||
           (r[1]!=NO_REFERENCE && r[1]>=i) || (r[2]&~15u) || r[3] || read16(r+4)>180 || read16(r+6)>10000)return false;
        for(unsigned b=8;b<16;++b)if(r[b])return false;
        if(r[2]&(MemoryReference|Underlay|LockedUnderlay)){
            if(r[0]!=unsigned(EntryKind::Image) || r[1]==NO_REFERENCE || p[232+r[1]*16]!=unsigned(EntryKind::Image))return false;
        }
        if(bool(r[2]&MemoryReference)!=bool(read16(r+6)) || ((r[2]&LockedUnderlay) && !(r[2]&Underlay)))return false;
        if(p[16] && r[0]!=unsigned(EntryKind::Image))return false;
    }
    for(unsigned i=360;i<380;++i)if(p[i])return false;
    std::memcpy(data_,p,n);valid_=true;return true;
}
bool buildModeProgram(GameMode mode,unsigned players,const RoundSettings& settings,ModeProgram& out){
    if(!validMode(unsigned(mode)) || players<2 || players>MAX_PLAYERS || !validDuration(settings.textSeconds) || !validDuration(settings.drawingSeconds))return false;
#ifdef GARTIC_GUEST
    if(mode!=GameMode::Normal)return false;
#endif
    uint8_t bytes[MODE_PROGRAM_BYTES]{};std::memcpy(bytes,"GPDSMOD1",8);
    bytes[8]=1;bytes[9]=uint8_t(mode);bytes[10]=uint8_t(players);bytes[11]=uint8_t(players);
    write16(bytes+12,settings.textSeconds);write16(bytes+14,settings.drawingSeconds);
    const char* first="Write a sentence for another player to draw.";
    const char* later="Draw the sentence, or describe the picture you received.";
#ifndef GARTIC_GUEST
    switch(mode){
    case GameMode::KnockOff:first="Draw anything. The next player will copy it from memory.";later="Remember the picture. It will disappear before you draw.";break;
    case GameMode::Animation:first="Draw the first frame of an animation.";later="Draw the next frame. Faint lines show the previous frame.";bytes[16]=1;write16(bytes+18,400);break;
    case GameMode::Icebreaker:first="Write a question or a sentence for everyone to draw.";later="Draw your own answer to this original sentence.";break;
    case GameMode::Complement:first="Draw a few simple lines for other players to complete.";later="Complete the original sketch. Its lines cannot be erased.";break;
    case GameMode::Masterpiece:first="Take your time and draw anything. Press Done when finished.";later=first;bytes[11]=1;break;
    case GameMode::Story:first="Write the opening sentence of a story.";later="Continue the story using the sentence you received.";break;
    case GameMode::Secret:first="Write a sentence. Your own words stay hidden until the reveal.";later="Describe or draw the prompt. Your own work stays hidden.";break;
    case GameMode::Sandwich:first="Write a sentence to start this chain of drawings.";later="Copy the drawing, then describe the last picture on the final turn.";bytes[11]=uint8_t(std::max(3u,players));break;
    default:break;
    }
#endif
    std::snprintf(reinterpret_cast<char*>(bytes+24),96,"%s",first);
    std::snprintf(reinterpret_cast<char*>(bytes+120),112,"%s",later);
    for(unsigned i=0;i<bytes[11];++i){
        RoundRule rule{outputKind(int(i)),i?uint8_t(i-1):NO_REFERENCE,0,0,0};
#ifndef GARTIC_GUEST
        switch(mode){
        case GameMode::KnockOff:rule.kind=EntryKind::Image;if(i){rule.flags=MemoryReference;rule.previewMs=5000;}break;
        case GameMode::Animation:rule.kind=EntryKind::Image;if(i)rule.flags=Underlay;break;
        case GameMode::Icebreaker:rule.kind=i?EntryKind::Image:EntryKind::Text;if(i)rule.reference=0;break;
        case GameMode::Complement:rule.kind=EntryKind::Image;if(i){rule.reference=0;rule.flags=Underlay|LockedUnderlay;}break;
        case GameMode::Masterpiece:rule.kind=EntryKind::Image;break;
        case GameMode::Story:rule.kind=EntryKind::Text;break;
        case GameMode::Secret:rule.flags=HiddenWork;break;
        case GameMode::Sandwich:rule.kind=!i || i+1==bytes[11]?EntryKind::Text:EntryKind::Image;if(i>1 && rule.kind==EntryKind::Image){rule.flags=MemoryReference;rule.previewMs=5000;}break;
        default:break;
        }
#endif
        rule.seconds=rule.kind==EntryKind::Text?settings.textSeconds:settings.drawingSeconds;
#ifndef GARTIC_GUEST
        if(mode==GameMode::Masterpiece)rule.seconds=0;
        if(mode==GameMode::KnockOff && rule.seconds)rule.seconds=uint16_t(std::max(5u,unsigned(rule.seconds)*std::max(20,100-int(i)*12)/100));
        if(mode==GameMode::Complement && !i)rule.seconds=15;
        if(mode==GameMode::Secret && rule.seconds)rule.seconds=uint16_t(std::max(5,int(rule.seconds)/2));
#endif
        auto* p=bytes+232+i*16;p[0]=uint8_t(rule.kind);p[1]=rule.reference;p[2]=rule.flags;write16(p+4,rule.seconds);write16(p+6,rule.previewMs);
    }
    write32(bytes+380,crc32(bytes,380));return out.load(bytes,sizeof(bytes));
}
}

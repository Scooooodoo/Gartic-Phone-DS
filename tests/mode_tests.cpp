#include "network_fixture.hpp"
#include <fstream>

namespace {
void ready(Network& net){
    net.until([&]{return net.allState(State::Lobby) && net.nodes[0]->session.count==net.nodes.size();});
    for(unsigned i=1;i<net.nodes.size();++i)net.nodes[i]->session.setReady(true);
    net.until([&]{return net.nodes[0]->session.canStart();});
}
unsigned expectedRounds(GameMode mode,unsigned players){return mode==GameMode::Masterpiece?1:mode==GameMode::Sandwich?std::max(3u,players):players;}
EntryKind expectedKind(GameMode mode,unsigned stage,unsigned rounds){
    switch(mode){
    case GameMode::KnockOff:case GameMode::Animation:case GameMode::Complement:case GameMode::Masterpiece:return EntryKind::Image;
    case GameMode::Story:return EntryKind::Text;
    case GameMode::Icebreaker:return stage?EntryKind::Image:EntryKind::Text;
    case GameMode::Sandwich:return !stage || stage+1==rounds?EntryKind::Text:EntryKind::Image;
    default:return stage%2?EntryKind::Image:EntryKind::Text;
    }
}
void textFor(unsigned mode,unsigned stage,unsigned author,char* out){std::snprintf(out,TEXT_LIMIT+1,"mode %u, turn %u, player %u",mode,stage,author);}
void picture(unsigned stage,unsigned author,uint8_t* out,bool raw){
    if(raw){imageFor(int(stage),int(author),out);return;}
    std::memset(out,int((stage*17+author*31)&255),IMAGE_BYTES);
    for(unsigned i=0;i<16;++i)out[321+i*47]=uint8_t(stage*13+author*19+i);
}
void programs(){
    for(unsigned players=2;players<=8;++players)for(unsigned id=0;id<MODE_COUNT;++id){
        GameMode mode=GameMode(id);ModeProgram program;assert(buildModeProgram(mode,players,{},program));
        assert(program.matches(mode,players,{}) && program.rounds()==expectedRounds(mode,players));
        for(unsigned turn=0;turn<program.rounds();++turn){
            auto rule=program.rule(turn);assert(rule.kind==expectedKind(mode,turn,program.rounds()));
            unsigned reference=turn?turn-1:NO_REFERENCE;
            if(turn && (mode==GameMode::Icebreaker || mode==GameMode::Complement))reference=0;
            assert(rule.reference==reference);
            assert(bool(rule.flags&HiddenWork)==(mode==GameMode::Secret));
            assert(bool(rule.flags&LockedUnderlay)==(mode==GameMode::Complement && turn));
            if(mode==GameMode::Masterpiece)assert(!program.durationMs(turn));
            if(mode==GameMode::KnockOff && turn)assert(program.rule(turn).seconds<=program.rule(turn-1).seconds && rule.previewMs==5000);
        }
        ModeProgram decoded;assert(decoded.load(program.bytes(),MODE_PROGRAM_BYTES));assert(decoded.hash()==program.hash());
        for(unsigned b=0;b<MODE_PROGRAM_BYTES;++b){uint8_t bad[MODE_PROGRAM_BYTES];std::memcpy(bad,program.bytes(),sizeof(bad));bad[b]^=0x80;assert(!decoded.load(bad,sizeof(bad)));assert(decoded.hash()==program.hash());}
        assert(!decoded.load(program.bytes(),MODE_PROGRAM_BYTES-1));
        if(players==8){std::ofstream file("build/mode-"+std::to_string(id)+".bin",std::ios::binary);file.write(reinterpret_cast<const char*>(program.bytes()),MODE_PROGRAM_BYTES);}
    }
    ModeProgram bad;assert(!buildModeProgram(GameMode(9),8,{},bad));assert(!buildModeProgram(GameMode::Normal,1,{},bad));
    std::puts("PASS nine independent rule schedules for 2-8 players, CRC damage at every byte, truncation and invalid modes");
}
void playMode(GameMode mode,int players,bool limited,bool raw=false){
    Network net(players,raw?12:3,8,raw?5:0);auto& host=net.nodes[0]->session;
    for(auto& node:net.nodes)node->session.transport.setPacketBudget(1);
    if(limited)for(int i=1;i<players;++i)if(i%2)net.nodes[i]->session.setDownloadGuest(0x51921817);
    ready(net);
    if(raw){
        for(unsigned i=0;i<CHAT_HISTORY;++i)assert(host.sendChat("Retained chat while the full result cache is in memory."));
        net.until([&]{for(auto& node:net.nodes)if(node->session.chatCount()!=CHAT_HISTORY)return false;return true;});
    }
    assert(host.beginModeSelection(ModeChoice::HostChooses));net.until([&]{return net.allState(State::SelectingMode);});
    assert(host.chooseMode(mode));
    net.until([&]{for(const auto& node:net.nodes)if(host.state==State::Playing && !node->session.hasSelectedProgram())assert(false);return net.allState(State::Playing);});
    unsigned rounds=expectedRounds(mode,unsigned(players));
    for(auto& node:net.nodes){auto& s=node->session;assert(s.gameMode()==mode && s.rounds()==rounds);
        bool shouldReceive=limited && node->index%2 && mode!=GameMode::Normal;
        assert(shouldReceive?s.modeBytesReceived()>=MODE_PROGRAM_BYTES:s.modeBytesReceived()==0);
    }
    if(!limited || mode==GameMode::Normal)assert(!host.modeBytesSent());
    for(unsigned turn=0;turn<rounds;++turn){
        for(auto& node:net.nodes){auto& s=node->session;assert(s.stage==turn && s.taskKind()==expectedKind(mode,turn,rounds));
            auto rule=s.currentRule();
            if(rule.reference==NO_REFERENCE)assert(s.previous.kind==EntryKind::None);
            else {unsigned author=unsigned(contributor(s.chain,rule.reference,players));assert(s.previous.author==author);
                if(expectedKind(mode,rule.reference,rounds)==EntryKind::Text){char expected[TEXT_LIMIT+1];textFor(unsigned(mode),rule.reference,author,expected);assert(!std::strcmp(s.previous.text,expected));}
                else {PackedImage expected;picture(rule.reference,author,expected,raw);assert(!std::memcmp(s.previous.image,expected,IMAGE_BYTES));}
            }
            if(s.previewingReference()){PackedImage image{};assert(!s.submitImage(image));}
        }
        net.until([&]{for(auto& node:net.nodes)if(node->session.previewingReference())return false;return true;});
        std::vector<bool> sent(size_t(players),false);
        net.until([&]{bool done=true;for(int i=0;i<players;++i)if(!sent[size_t(i)]){
            auto& s=net.nodes[size_t(i)]->session;
            if(s.taskKind()==EntryKind::Text){char text[TEXT_LIMIT+1];textFor(unsigned(mode),turn,s.slot,text);sent[size_t(i)]=s.submitText(text);}
            else {PackedImage image;picture(turn,s.slot,image,raw);sent[size_t(i)]=s.submitImage(image);}
            done&=sent[size_t(i)];
        }return done;});
        if(turn+1<rounds)net.until([&]{return net.allState(State::Playing) && host.stage==turn+1;});
    }
    net.until([&]{return net.allState(State::Reveal);},raw?180000:50000);
    for(auto& node:net.nodes){auto& s=node->session;assert(s.resultsReceived()==players*int(rounds));
        for(int chain=0;chain<players;++chain)for(unsigned turn=0;turn<rounds;++turn){View view;assert(s.archive()->view(chain,int(turn),view));unsigned author=unsigned(contributor(chain,int(turn),players));
            assert(view.kind==expectedKind(mode,turn,rounds) && view.author==author);
            if(view.kind==EntryKind::Text){char text[TEXT_LIMIT+1];textFor(unsigned(mode),turn,author,text);assert(!std::strcmp(view.text,text));}
            else {PackedImage image;picture(turn,author,image,raw);assert(!std::memcmp(view.image,image,IMAGE_BYTES));}
        }
    }
    net.until([&]{return host.canNavigate() && host.idleAll();});
    if(mode==GameMode::Animation){
        assert(host.animationPlaying());unsigned displayed=host.displayedFrame();assert(host.togglePlayback());assert(host.stage==displayed);
        net.until([&]{return host.canNavigate() && host.idleAll();});for(auto& node:net.nodes)assert(!node->session.animationPlaying());
        if(host.stage){assert(host.navigate(-int(host.stage)));net.until([&]{return host.canNavigate() && host.idleAll();});}
    }
    net.largestObject=0;
    for(unsigned i=1;i<unsigned(players)*rounds;++i){assert(host.navigate(1));net.until([&]{if(!host.canNavigate())return false;for(auto& node:net.nodes)if(node->session.chain!=host.chain || node->session.stage!=host.stage)return false;return true;});}
    // Navigation sends a 10-byte selector; periodic clock replies use 15.
    assert(net.largestObject<=15);assert(!host.navigate(1));host.returnLobby();net.until([&]{return net.allState(State::Lobby);});
    std::printf("PASS %s: %d players, %u rounds, %s, full cache and ordered reveal\n",modeName(mode),players,rounds,limited?"mixed installed/limited":"installed");std::fflush(stdout);
}
void ballots(){
    Network net(4,15,20,5,{1,2,1,3},{41000,850000,1200,0xffff0100u});auto& host=net.nodes[0]->session;
    ready(net);assert(host.beginModeSelection(ModeChoice::Vote));net.until([&]{return net.allState(State::SelectingMode);});
    assert(host.voteMode(GameMode::Story));assert(net.nodes[1]->session.voteMode(GameMode::Animation));
    assert(net.nodes[2]->session.voteMode(GameMode::Story));assert(net.nodes[3]->session.voteMode(GameMode::Animation));
    net.until([&]{return net.allState(State::Playing);});for(auto& n:net.nodes)assert(n->session.gameMode()==GameMode::Story);
    Network timeout(3);ready(timeout);assert(timeout.nodes[0]->session.beginModeSelection(ModeChoice::Vote));
    timeout.until([&]{return timeout.allState(State::SelectingMode);});assert(timeout.nodes[2]->session.voteMode(GameMode::Masterpiece));
    timeout.until([&]{return timeout.allState(State::Playing);});for(auto& n:timeout.nodes)assert(n->session.gameMode()==GameMode::Masterpiece && !n->session.timedRound());
    Network none(2);ready(none);assert(none.nodes[0]->session.beginModeSelection(ModeChoice::Vote));none.until([&]{return none.allState(State::Playing);});assert(none.nodes[0]->session.gameMode()==GameMode::Normal);
    std::puts("PASS voting with loss, corruption, mixed frame rates and clock offsets; host tie-break; partial/empty ballot timeout");
}
void loadingBarrierAndCancel(){
    Network net(3);for(unsigned i=1;i<3;++i)net.nodes[i]->session.setDownloadGuest(0x159a77);
    ready(net);auto& host=net.nodes[0]->session;assert(host.beginModeSelection(ModeChoice::HostChooses));net.until([&]{return net.allState(State::SelectingMode);});
    net.blockModeReady=true;assert(host.chooseMode(GameMode::Animation));net.until([&]{for(auto& n:net.nodes)if(!n->session.hasSelectedProgram())return false;return true;});
    for(unsigned i=0;i<120;++i)net.tick();
    assert(host.state==State::LoadingMode && !host.start());
    net.blockModeReady=false;net.until([&]{return net.allState(State::Playing);});
    Network cancel(2);cancel.nodes[1]->session.setDownloadGuest(1234);ready(cancel);auto& h=cancel.nodes[0]->session;
    assert(h.beginModeSelection(ModeChoice::HostChooses));cancel.until([&]{return cancel.allState(State::SelectingMode);});assert(h.chooseMode(GameMode::Secret));assert(h.cancelModeSelection());
    cancel.until([&]{return cancel.allState(State::Lobby);});assert(h.beginModeSelection(ModeChoice::Vote));cancel.until([&]{return cancel.allState(State::SelectingMode);});
    uint8_t stale[]={sessionwire::VoteCast,0,0,uint8_t(GameMode::Secret)};write16(stale+1,uint16_t(h.modeEpoch_-1));h.received(1,stale,sizeof(stale));assert(h.votesCast()==0);
    assert(h.cancelModeSelection());cancel.until([&]{return cancel.allState(State::Lobby);});
    assert(h.beginModeSelection(ModeChoice::HostChooses));cancel.until([&]{return cancel.allState(State::SelectingMode);});assert(h.chooseMode(GameMode::Normal));cancel.until([&]{return cancel.allState(State::Playing);});assert(!h.modeBytesSent());
    std::puts("PASS load acknowledgment barrier, cancellation/reentry, stale ballot rejection and zero extra transfers for Normal");
}
void immediateSettings(){
    Network net(3,10,10);net.nodes[1]->session.setDownloadGuest(0x118d);ready(net);auto& host=net.nodes[0]->session;
    assert(host.setSettings(15,30));assert(host.beginModeSelection(ModeChoice::HostChooses));
    net.until([&]{return net.allState(State::SelectingMode);});
    for(auto& node:net.nodes)assert(node->session.settings.textSeconds==15 && node->session.settings.drawingSeconds==30);
    assert(host.chooseMode(GameMode::Secret));net.until([&]{return net.allState(State::Playing);});
    for(auto& node:net.nodes)assert(node->session.currentRule().seconds==7);
    std::puts("PASS immediate Start after editing timers: latest settings arrive before mode selection and program validation");
}
void sparseRoomSelection(){
    Network net(4,7,12,3);for(unsigned i=1;i<4;++i)net.nodes[i]->session.setDownloadGuest(0x881100);
    ready(net);auto& host=net.nodes[0]->session;
    const unsigned departed=host.players[1].endpoint;
    std::vector<unsigned> live{0};for(unsigned i=1;i<4;++i)if(i!=departed)live.push_back(i);
    net.nodes[departed]->session.abort("Leaving before selection");
    net.until([&]{return host.count==3;});
    assert(!host.players[1].active && host.players[2].active && host.players[3].active);
    net.mask&=uint16_t(~(1u<<departed));
    net.until([&]{return host.canStart();});
    assert(host.beginModeSelection(ModeChoice::Vote));
    net.until([&]{for(unsigned i:live)if(net.nodes[i]->session.state!=State::SelectingMode)return false;return true;});
    for(unsigned i:live)assert(net.nodes[i]->session.voteMode(GameMode::Story));
    net.until([&]{for(unsigned i:live)if(net.nodes[i]->session.state!=State::Playing)return false;return true;});
    assert(host.count==3 && host.players[1].active && host.players[2].active && !host.players[3].active);
    assert(net.nodes[live[1]]->session.slot!=net.nodes[live[2]]->session.slot);
    for(unsigned i:live)assert(host.players[net.nodes[i]->session.slot].endpoint==i);
    for(unsigned stage=0;stage<3;++stage){
        bool submitted[4]{};
        net.until([&]{bool done=true;for(unsigned i:live)if(!submitted[i]){
            char text[TEXT_LIMIT+1];textFor(unsigned(GameMode::Story),stage,net.nodes[i]->session.slot,text);
            submitted[i]=net.nodes[i]->session.submitText(text);done&=submitted[i];
        }return done;});
        net.until([&]{for(unsigned i:live)if(net.nodes[i]->session.state!=(stage==2?State::Reveal:State::Playing) || (stage<2 && net.nodes[i]->session.stage!=stage+1))return false;return true;});
    }
    net.until([&]{return host.canNavigate();});host.returnLobby();
    net.until([&]{for(unsigned i:live)if(net.nodes[i]->session.state!=State::Lobby)return false;return !host.canStart();});
    for(unsigned i:live)if(i)net.nodes[i]->session.setReady(true);
    net.until([&]{return host.canStart();});
    assert(host.beginModeSelection(ModeChoice::HostChooses));
    net.until([&]{for(unsigned i:live)if(net.nodes[i]->session.state!=State::SelectingMode)return false;return true;});
    assert(host.chooseMode(GameMode::Normal));
    net.until([&]{for(unsigned i:live)if(net.nodes[i]->session.state!=State::Playing)return false;return true;});
    for(unsigned i:live)assert(net.nodes[i]->session.gameMode()==GameMode::Normal);
    std::puts("PASS leave before voting: sparse room compaction, limited program load, complete Story, lobby reentry and switching to Normal");
}
}
int main(){
    programs();ballots();loadingBarrierAndCancel();immediateSettings();sparseRoomSelection();
    for(unsigned id=0;id<MODE_COUNT;++id)for(int n=2;n<=8;++n)playMode(GameMode(id),n,true);
    playMode(GameMode::Animation,8,true,true);playMode(GameMode::Complement,8,false);
}

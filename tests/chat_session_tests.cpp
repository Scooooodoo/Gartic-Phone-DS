#include "network_fixture.hpp"

namespace {
void joined(Network& net){net.until([&]{return net.allState(State::Lobby) && net.nodes[0]->session.count==net.nodes.size();});}
void delivered(Network& net,uint32_t serial){net.until([&]{for(auto& node:net.nodes)if(node->session.chatSerial()!=serial || node->session.chatSending())return false;return true;});}
void sameLog(Network& net){
    auto& host=net.nodes[0]->session;
    for(auto& node:net.nodes){auto& s=node->session;assert(s.chatCount()==host.chatCount());
        for(unsigned i=0;i<s.chatCount();++i){auto& a=*host.chatMessage(i);auto& b=*s.chatMessage(i);
            assert(a.id==b.id && a.author==b.author && a.photoId==b.photoId && !std::strcmp(a.name,b.name) && !std::strcmp(a.text,b.text));
            assert(a.reactionVersion==b.reactionVersion && !std::memcmp(a.reactionAuthors,b.reactionAuthors,sizeof(a.reactionAuthors)) && !std::memcmp(a.reactions,b.reactions,sizeof(a.reactions)));
            assert(b.iconReady && !std::memcmp(a.icon,b.icon,sizeof(a.icon)));
        }
    }
}
void mixedRoom(){
    Network net(8,12,18,5,{1,1,2,1,3,1,2,1},{43000,19,780000,0xffff1000u,29,9000,70000,66});
    constexpr uint32_t nonce=0x918273;auto& host=net.nodes[0]->session;host.requireDownloadGuest(nonce);
    for(unsigned i=1;i<8;i+=2)net.nodes[i]->session.setDownloadGuest(nonce);
    joined(net);
    assert(!host.sendChat(nullptr) && !host.sendChat("") && !host.sendChat("    ") && !host.sendChat("bad\nline"));
    std::string tooLong(CHAT_LIMIT+1,'W');assert(!host.sendChat(tooLong.c_str()));
    for(unsigned i=0;i<8;++i){char text[80];std::snprintf(text,sizeof(text),"Hello from player %u! 123 @#?",i);assert(net.nodes[i]->session.sendChat(text));}
    delivered(net,8);sameLog(net);
    for(unsigned i=0;i<8;++i){auto& s=net.nodes[i]->session;unsigned own=0;for(unsigned j=0;j<8;++j)own+=s.ownChat(*s.chatMessage(j));assert(own==1);}
    auto& client=net.nodes[1]->session;auto request=host.chat_->lastRequest[1];auto serial=host.chatSerial();
    uint8_t duplicate[5]={sessionwire::ChatRequest,0,0,1,'X'};write16(duplicate+1,request);
    host.received(1,duplicate,sizeof(duplicate));assert(host.chatSerial()==serial);
    auto saved=*host.chatMessage(0);
    host.received(1,duplicate,4);duplicate[3]=97;host.received(1,duplicate,5);duplicate[3]=1;duplicate[4]=1;host.received(1,duplicate,5);
    for(unsigned size=1;size<35;++size){uint8_t bad[40]{};bad[0]=sessionwire::ChatEntry;client.received(0,bad,size);host.received(1,bad,size);}
    assert(host.chatSerial()==serial && client.chatSerial()==serial);
    // A slot/photo can change after somebody leaves; old messages retain their icon.
    for(unsigned i=0;i<8;++i)host.players[i].photoId=presetPhotoId((i+1)%6);
    host.updateChatIcons();assert(!std::memcmp(saved.icon,host.chatMessage(0)->icon,sizeof(saved.icon)));
    for(unsigned i=0;i<8;++i)host.players[i].photoId=photoHash(host.playerPhoto(int(i)));
    // Fill past the ring limit, allowing a slow recipient to catch up to the latest 16.
    for(unsigned i=0;i<24;++i){char text[20];std::snprintf(text,sizeof(text),"History %02u",i);assert(host.sendChat(text));}
    delivered(net,32);sameLog(net);assert(host.chatCount()==16 && host.chatMessage(0)->id==17 && !host.chatMessage(16));
    std::string maximum(CHAT_LIMIT,'W');assert(client.sendChat(maximum.c_str()));assert(!client.sendChat("Second pending message"));
    delivered(net,33);sameLog(net);
    std::puts("PASS eight mixed ROM/Download Play peers: simultaneous chat, loss/duplicates/corruption, independent clocks, exact ordered history, 96-character limit, bounded ring, malformed packets and persistent Mii snapshots");
}
void reconnect(){
    Network net(3,8,12,3);constexpr uint32_t nonce=0x918271;auto& host=net.nodes[0]->session;auto& guest=net.nodes[1]->session;
    host.requireDownloadGuest(nonce);guest.setDownloadGuest(nonce);joined(net);
    assert(guest.sendChat("Keep my identity after rejoining."));delivered(net,1);uint32_t author=guest.chatMessage(0)->author;
    auto previous=guest.clientConnection_;guest.beginClient("Rejoined",net.now);guest.setDownloadGuest(nonce);
    assert(guest.clientConnection_!=previous);net.until([&]{return host.peerConnection_[1]==guest.clientConnection_;});joined(net);delivered(net,1);
    assert(guest.chatMessage(0)->author==author && guest.ownChat(*guest.chatMessage(0)));
    assert(guest.sendChat("I am back!"));delivered(net,2);sameLog(net);
    assert(!std::strcmp(host.chatMessage(1)->name,"Rejoined"));
    host.beginHost(0x92138,"New host",net.now);assert(!host.chatCount() && !host.chatSerial());
    std::puts("PASS limited guest rejoin: room history replay, correct own-message identity, fresh request numbering, new name and new-room history reset");
}
void results(){
    Network net(3,10,15,3);auto& host=net.nodes[0]->session;net.nodes[1]->session.setDownloadGuest(2718);joined(net);
    assert(host.sendChat("Lobby message"));delivered(net,1);
    for(unsigned i=1;i<3;++i)net.nodes[i]->session.setReady(true);
    net.until([&]{return host.canStart();});
    assert(host.beginModeSelection(ModeChoice::HostChooses));net.until([&]{return net.allState(State::SelectingMode);});assert(!host.sendChat("Not during selection"));
    assert(host.chooseMode(GameMode::Masterpiece));net.until([&]{return net.allState(State::Playing);});assert(!host.sendChat("Not during drawing"));
    bool submitted[3]{};net.until([&]{bool done=true;for(unsigned i=0;i<3;++i)if(!submitted[i]){PackedImage image;imageFor(0,net.nodes[i]->session.slot,image);submitted[i]=net.nodes[i]->session.submitImage(image);done&=submitted[i];}return done;});
    net.until([&]{return net.allState(State::Reveal) && host.canNavigate();});
    for(unsigned i=0;i<3;++i)assert(net.nodes[i]->session.sendChat(i?"Nice drawing!":"Let's look at the next picture."));
    assert(host.navigate(1));delivered(net,4);net.until([&]{return host.canNavigate();});sameLog(net);
    assert(host.sendChatReaction(4,ChatReaction::Heart));assert(net.nodes[1]->session.sendChatReaction(4,ChatReaction::ThumbsDown));
    net.until([&]{for(auto& node:net.nodes){const auto* message=node->session.chatById(4);
        if(node->session.reactionSending() || !message || reactionCount(*message,ChatReaction::Heart)!=1 || reactionCount(*message,ChatReaction::ThumbsDown)!=1)return false;}return true;});sameLog(net);
    for(auto& node:net.nodes){assert(node->session.chain==host.chain && node->session.resultsReceived()==3);for(unsigned i=0;i<3;++i){View view;assert(node->session.archive()->view(int(i),0,view));PackedImage expected;imageFor(0,int(i),expected);assert(!std::memcmp(view.image,expected,IMAGE_BYTES));}}
    host.returnLobby();net.until([&]{return net.allState(State::Lobby);});assert(host.chatCount()==4);
    for(auto& node:net.nodes)assert(reactionCount(*node->session.chatById(4),ChatReaction::Heart)==1);
    assert(net.nodes[1]->session.sendChat("Another round?"));delivered(net,5);sameLog(net);
    std::puts("PASS chat during results navigation with loss, complete raw image caches, retained lobby/results history, another round, and no chat during drawing");
}
void startingWithPendingChat(){
    Network net(2,18,20,5);auto& host=net.nodes[0]->session;auto& guest=net.nodes[1]->session;joined(net);
    guest.setReady(true);net.until([&]{return host.canStart();});assert(guest.sendChat("Sent just before the host started."));
    // Starting a match cancels outstanding transport objects. The application
    // request must survive and retry with the same id at the next chat phase.
    for(unsigned i=0;i<3;++i)net.tick();
    assert(host.start());net.until([&]{return net.allState(State::Playing);});
    for(unsigned turn=0;turn<2;++turn){bool sent[2]{};net.until([&]{bool done=true;for(unsigned i=0;i<2;++i)if(!sent[i]){auto& s=net.nodes[i]->session;if(!turn)sent[i]=s.submitText("A picture");else{PackedImage image{};sent[i]=s.submitImage(image);}done&=sent[i];}return done;});if(!turn)net.until([&]{return net.allState(State::Playing) && host.stage==1;});}
    net.until([&]{return net.allState(State::Reveal);});delivered(net,1);sameLog(net);
    assert(!std::strcmp(host.chatMessage(0)->text,"Sent just before the host started."));
    for(unsigned i=0;i<400;++i)net.tick();
    assert(host.chatCount()==1 && guest.chatCount()==1);
    std::puts("PASS chat pending at match start survives transport cancellation and retries once in results without duplicate delivery");
}
void reactions(){
    Network net(8,18,24,7,{1,1,2,1,3,1,2,1},{43000,19,780000,0xffff1000u,29,9000,70000,66});
    auto& host=net.nodes[0]->session;constexpr uint32_t nonce=0x554433;
    host.requireDownloadGuest(nonce);for(unsigned i=1;i<8;i+=2)net.nodes[i]->session.setDownloadGuest(nonce);
    joined(net);assert(host.sendChat("Hold this message to react."));delivered(net,1);
    auto synced=[&]{for(auto& node:net.nodes){auto& s=node->session;const auto* entry=s.chatById(1);
        if(s.reactionSending() || !entry || entry->reactionVersion!=host.chatById(1)->reactionVersion)return false;
        if(std::memcmp(entry->reactions,host.chatById(1)->reactions,sizeof(entry->reactions)) || std::memcmp(entry->reactionAuthors,host.chatById(1)->reactionAuthors,sizeof(entry->reactionAuthors)))return false;
    }return true;};
    for(unsigned i=0;i<8;++i)assert(net.nodes[i]->session.sendChatReaction(1,ChatReaction(i%CHAT_REACTIONS+1)));
    net.until(synced);sameLog(net);assert(host.chatCount()==1);
    for(unsigned i=1;i<=CHAT_REACTIONS;++i)assert(reactionCount(*host.chatById(1),ChatReaction(i))==(i<=3?2:1));
    for(unsigned i=0;i<8;++i)assert(net.nodes[i]->session.ownReaction(*net.nodes[i]->session.chatById(1))==ChatReaction(i%CHAT_REACTIONS+1));
    auto& guest=net.nodes[1]->session;const auto version=host.chatById(1)->reactionVersion;
    uint8_t duplicate[]={sessionwire::ReactionRequest,0,0,1,0,0,0,uint8_t(ChatReaction::Heart)};
    write16(duplicate+1,host.chat_->reactionLastRequest[1]);host.received(1,duplicate,sizeof(duplicate));assert(host.chatById(1)->reactionVersion==version);
    assert(guest.sendChatReaction(1,ChatReaction::None));assert(!guest.sendChatReaction(1,ChatReaction::Heart));net.until(synced);
    assert(guest.ownReaction(*guest.chatById(1))==ChatReaction::None && reactionCount(*host.chatById(1),ChatReaction::ThumbsDown)==1);
    assert(guest.sendChatReaction(1,ChatReaction::Heart));net.until(synced);
    assert(reactionCount(*host.chatById(1),ChatReaction::Heart)==2);
    // Malformed, forged and stale snapshots cannot alter a valid reaction.
    const auto saved=*guest.chatById(1);
    uint8_t bad[51]{};bad[0]=sessionwire::ReactionState;write32(bad+1,1);write32(bad+5,saved.reactionVersion+20);
    for(unsigned size=1;size<10;++size)guest.received(0,bad,size);
    bad[9]=9;guest.received(0,bad,sizeof(bad));bad[9]=1;bad[14]=CHAT_REACTIONS+1;guest.received(0,bad,15);
    bad[9]=2;bad[14]=bad[19]=1;guest.received(0,bad,20);
    bad[9]=0;write32(bad+5,saved.reactionVersion-1);guest.received(0,bad,10);
    write32(bad+5,saved.reactionVersion+1);guest.received(2,bad,10);
    assert(!std::memcmp(saved.reactions,guest.chatById(1)->reactions,sizeof(saved.reactions)) && saved.reactionVersion==guest.chatById(1)->reactionVersion);
    // Replaying history on rejoin includes all current reactions and ownership.
    const auto identity=guest.chatIdentity_;guest.beginClient("Rejoined",net.now+net.nodes[1]->epoch);guest.setDownloadGuest(nonce);
    net.until([&]{return host.peerConnection_[1]==guest.clientConnection_;});joined(net);delivered(net,1);net.until(synced);sameLog(net);
    assert(guest.chatIdentity_==identity && guest.ownReaction(*guest.chatById(1))==ChatReaction::Heart);
    net.mask&=uint16_t(~2u);net.until([&]{return host.count==7;});
    guest.chatIdentity_=0;guest.beginClient("New guest",net.now+net.nodes[1]->epoch);guest.setDownloadGuest(nonce);net.mask|=2;
    joined(net);delivered(net,1);net.until(synced);assert(guest.chatIdentity_!=identity && guest.ownReaction(*guest.chatById(1))==ChatReaction::None);
    assert(guest.sendChatReaction(1,ChatReaction::Haha));net.until(synced);
    unsigned total=0;for(auto value:host.chatById(1)->reactions)total+=value!=ChatReaction::None;assert(total==8);
    for(unsigned i=0;i<8;++i)assert(host.chatById(1)->reactionAuthors[i]!=identity);
    // Clearing all eight reactions must send an empty authoritative snapshot.
    for(auto& node:net.nodes){assert(node->session.sendChatReaction(1,ChatReaction::None));}
    net.until(synced);assert(!hasReactions(*host.chatById(1)));
    assert(!host.sendChatReaction(0,ChatReaction::Heart) && !host.sendChatReaction(999,ChatReaction::Heart) && !host.sendChatReaction(1,ChatReaction(9)));
    assert(guest.sendChatReaction(1,ChatReaction::Haha));
    for(unsigned i=0;i<18;++i)assert(host.sendChat("Evict the reacted message."));
    net.until([&]{return guest.chatSerial()==19 && !guest.reactionSending();});assert(!host.chatById(1));
    host.beginHost(0x92345,"New room",net.now);assert(!host.chatCount() && !host.reactionSending());
    std::puts("PASS reactions: eight mixed ROM/Download Play peers, concurrent add/change/remove, exact counts and ownership, loss/duplicates/corruption, malformed/stale/forged packets, history replay on rejoin and message eviction");
}
void cancelledReactionTransfer(){
    Network net(2,0,15,3);auto& host=net.nodes[0]->session;auto& guest=net.nodes[1]->session;joined(net);
    assert(host.sendChat("Reaction survives a cancelled mode selection."));delivered(net,1);guest.setReady(true);net.until([&]{return host.canStart();});
    net.until([&]{return host.idleAll() && !guest.transport.busy(0);});
    assert(host.sendChatReaction(1,ChatReaction::Heart));assert(host.serviceReactionHost(1));net.loss=100;
    net.tick();assert(host.chat_->reactionSent[1]);
    assert(host.beginModeSelection(ModeChoice::HostChooses));assert(host.cancelModeSelection());net.loss=0;
    net.until([&]{return net.allState(State::Lobby) && guest.chatById(1)->reactionVersion==host.chatById(1)->reactionVersion;});
    assert(reactionCount(*guest.chatById(1),ChatReaction::Heart)==1);
    assert(guest.sendChatReaction(1,ChatReaction::Haha));net.loss=100;for(unsigned i=0;i<3;++i)net.tick();
    assert(host.start());net.loss=0;net.until([&]{return net.allState(State::Playing);});
    for(unsigned turn=0;turn<2;++turn){bool sent[2]{};net.until([&]{bool done=true;for(unsigned i=0;i<2;++i)if(!sent[i]){auto& s=net.nodes[i]->session;
        if(!turn)sent[i]=s.submitText("A reaction");else{PackedImage image{};sent[i]=s.submitImage(image);}done&=sent[i];}return done;});
        if(!turn)net.until([&]{return net.allState(State::Playing) && host.stage==1;});}
    net.until([&]{return net.allState(State::Reveal) && !guest.reactionSending() && reactionCount(*guest.chatById(1),ChatReaction::Haha)==1 && reactionCount(*host.chatById(1),ChatReaction::Haha)==1;});
    sameLog(net);
    std::puts("PASS reaction reliability across cancelled transfers, mode changes and a request pending at match start; reaction resumes once in the final viewer");
}
}
int main(){mixedRoom();reconnect();results();startingWithPendingChat();reactions();cancelledReactionTransfer();}

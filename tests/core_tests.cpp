#include "network_fixture.hpp"

void testCanvas() {
    auto canvas = std::make_unique<Canvas>();
    canvas->reset(); canvas->beginStroke(); canvas->line(0, 0, 255, 159, 3, 1);
    assert(canvas->pixels[0] == 3 && canvas->pixels[PIXELS - 1] == 3);
    assert(canvas->undo()); for (auto c : canvas->pixels) assert(c == 0);
    for (int i = 0; i < 6; ++i) { canvas->beginStroke(); canvas->line(i, 0, i, 159, uint8_t(i + 1), 1); }
    assert(canvas->undoCount() == 4);
    canvas->clear(); for (auto c : canvas->pixels) assert(c == 0);
    assert(canvas->undo()); assert(canvas->pixels[5] == 6);
    canvas->line(-1000, -1000, 1000, 1000, 15, 8);
    PackedImage packed{}; std::array<uint8_t, PIXELS> unpacked{};
    packImage(canvas->pixels, packed); unpackImage(packed, unpacked.data());
    assert(std::equal(std::begin(canvas->pixels), std::end(canvas->pixels), unpacked.begin()));
    const uint8_t example[] = {'1','2','3','4','5','6','7','8','9'}; assert(crc32(example, sizeof(example)) == 0xCBF43926);
    std::puts("PASS drawing, undo, edges, packed images, standard CRC32");
}
void play(int players, int loss, int duplicates, int corruption, int packetBudget=4,bool downloaded=false) {
    Network net(players, loss, duplicates, corruption);
    if(downloaded){constexpr uint32_t nonce=0x591ac127;net.nodes[0]->session.requireDownloadGuest(nonce);
        for(int i=1;i<players;++i)net.nodes[i]->session.setDownloadGuest(nonce);}
    for(auto& node:net.nodes)node->session.transport.setPacketBudget(packetBudget);
    net.joinAndStart();
    PackedImage packed{};
    for (int stage = 0; stage < players; ++stage) {
        for (int who = 0; who < players; ++who) {
            Session& s = net.nodes[who]->session; assert(s.stage == stage);
            assert(s.chain == chainFor(s.slot, stage, players));
            if (stage) {
                int previousAuthor = contributor(s.chain, stage - 1, players);
                assert(s.previous.author == previousAuthor);
                if (outputKind(stage - 1) == EntryKind::Image) {
                    imageFor(stage - 1, previousAuthor, packed); assert(std::memcmp(s.previous.image, packed, IMAGE_BYTES) == 0);
                } else {
                    char expected[121]; std::snprintf(expected, sizeof(expected), "text stage=%d author=%d", stage - 1, previousAuthor);
                    assert(std::strcmp(s.previous.text, expected) == 0);
                }
            }
        }
        std::vector<bool> submitted(players, false);
        net.until([&] {
            for (int who = players - 1; who >= 0; --who) if (!submitted[who]) {
                Session& s = net.nodes[who]->session;
                if (outputKind(stage) == EntryKind::Text) {
                    char text[121]; std::snprintf(text, sizeof(text), "text stage=%d author=%d", stage, s.slot);
                    submitted[who] = s.submitText(text);
                } else { imageFor(stage, s.slot, packed); submitted[who] = s.submitImage(packed); }
            }
            return std::all_of(submitted.begin(), submitted.end(), [](bool b) { return b; });
        });
        if (stage + 1 < players) net.until([&] {
            if (!net.allState(State::Playing)) return false;
            for (auto& node : net.nodes) if (node->session.stage != stage + 1) return false;
            return true;
        });
        else net.until([&] { return net.allState(State::Reveal) && net.nodes[0]->session.canNavigate(); });
    }
    assert(net.nodes[0]->session.archive()->imageCount() == players * (players / 2));
    for (int index = 0; index < players * players; ++index) {
        net.until([&] { return net.allState(State::Reveal) && net.nodes[0]->session.canNavigate(); });
        int chain = index / players, stage = index % players, author = contributor(chain, stage, players);
        for (auto& node : net.nodes) {
            const Session& s = node->session; assert(s.chain == chain && s.stage == stage && s.previous.author == author);
            if (outputKind(stage) == EntryKind::Image) { imageFor(stage, author, packed); assert(std::memcmp(s.previous.image, packed, IMAGE_BYTES) == 0); }
            else {
                char expected[121]; std::snprintf(expected,sizeof(expected),"text stage=%d author=%d",stage,author);
                assert(std::strcmp(s.previous.text,expected)==0);
            }
            assert(s.archive() && s.archive()->imageCount()==players*(players/2));
            assert(s.archive()->entry(chain,stage).author==author);
        }
        if (index + 1 < players * players) assert(net.nodes[0]->session.navigate(1));
    }
    net.nodes[0]->session.returnLobby(); net.until([&] { return net.allState(State::Lobby); });
    assert(!net.nodes[0]->session.canStart());
    uint32_t retries = 0; for (auto& node : net.nodes) retries += node->session.transport.retransmissions;
    std::printf("PASS complete %d-player %sgame, %d%% loss, %d%% duplicates, %d/1000 corrupt frames, budget %d; %u ms, %u retries\n", players, downloaded?"download-bound ":"",loss, duplicates, corruption, packetBudget, net.now, retries);
}
void testRepeatedMatches() {
    Network net(8,5,10,2);constexpr uint32_t nonce=0x01010101;
    net.nodes[0]->session.requireDownloadGuest(nonce);
    for(int i=1;i<8;++i)net.nodes[i]->session.setDownloadGuest(nonce);
    for(auto& n:net.nodes)n->session.transport.setPacketBudget(1);
    PackedImage packed{};
    for(unsigned game=0;game<2;++game){
        net.joinAndStart();assert(net.nodes[0]->session.match==game+1);
        for(int stage=0;stage<8;++stage){
            std::array<bool,8> submitted{};
            net.until([&]{
                for(int i=0;i<8;++i)if(!submitted[i]){
                    auto& session=net.nodes[i]->session;
                    if(stage%2){imageFor(stage+int(game)*8,session.slot,packed);submitted[i]=session.submitImage(packed);}
                    else {char text[80];std::snprintf(text,sizeof(text),"match %u stage %d author %u",game,stage,unsigned(session.slot));submitted[i]=session.submitText(text);}
                }
                return std::all_of(submitted.begin(),submitted.end(),[](bool b){return b;});
            });
            if(stage<7)net.until([&]{for(const auto& n:net.nodes)if(n->session.state!=State::Playing || n->session.stage!=stage+1)return false;return true;});
        }
        net.until([&]{return net.allState(State::Reveal) && net.nodes[0]->session.canNavigate();});
        for(const auto& node:net.nodes){
            const auto& session=node->session;assert(session.match==game+1 && session.archive()->imageCount()==32);
            for(int chain=0;chain<8;++chain)for(int stage=0;stage<8;++stage){
                View view;assert(session.archive()->view(chain,stage,view));int author=contributor(chain,stage,8);assert(view.author==author);
                if(stage%2){imageFor(stage+int(game)*8,author,packed);assert(!std::memcmp(view.image,packed,IMAGE_BYTES));}
                else {char text[80];std::snprintf(text,sizeof(text),"match %u stage %d author %u",game,stage,unsigned(author));assert(!std::strcmp(view.text,text));}
            }
        }
        net.nodes[0]->session.returnLobby();net.until([&]{return net.allState(State::Lobby);});
    }
    std::puts("PASS consecutive eight-player download-bound matches reuse the lobby, reset readiness, and replace all 64 cached results under loss/duplicates/corruption");
}
void testDisconnect() {
    Network net(3); net.joinAndStart(); net.mask &= ~uint16_t(1u << 2);
    net.until([&] { return net.nodes[0]->session.state == State::Error && net.nodes[1]->session.state == State::Error; }, 3000);
    std::puts("PASS disconnect abort reaches remaining guest");
}
void testGuestEnd() {
    Network net(3,10,15);net.joinAndStart();uint32_t ended=net.now;
    net.nodes[1]->session.abort("A player ended the session.");
    net.until([&]{return net.nodes[0]->session.state==State::Error && net.nodes[2]->session.state==State::Error;},150);
    assert(net.now-ended<2600);
    std::puts("PASS guest ends the game promptly, including under loss and duplicate replies");
    Network remoteEnd(3);remoteEnd.joinAndStart();remoteEnd.nodes[0]->session.abort("Original host reason.");
    remoteEnd.until([&]{return remoteEnd.allState(State::Error);});
    for(unsigned i=0;i<500;++i)remoteEnd.tick();
    for(const auto& node:remoteEnd.nodes)assert(std::strcmp(node->session.error,"Original host reason.")==0);
    std::puts("PASS host abort remains the reason on every console without a leave echo");
}
void testLobbyLeave() {
    Network net(4);
    net.until([&] { return net.allState(State::Lobby) && net.nodes[0]->session.count == 4; });
    net.mask &= ~uint16_t(1u << 1);
    net.until([&] { return net.nodes[0]->session.count == 3; });
    for (int i = 2; i < 4; ++i) net.nodes[i]->session.setReady(true);
    net.until([&] { return net.nodes[0]->session.canStart(); });
    assert(net.nodes[0]->session.start());
    net.until([&] { return net.nodes[0]->session.state == State::Playing &&
        net.nodes[2]->session.state == State::Playing && net.nodes[3]->session.state == State::Playing; });
    for (int i : {0, 2, 3}) {
        const auto& s = net.nodes[i]->session;
        assert(s.count == 3 && s.slot == (i ? i - 1 : 0));
        assert(std::strcmp(s.players[1].name, "Guest2") == 0);
        assert(std::strcmp(s.players[2].name, "Guest3") == 0);
    }
    std::puts("PASS lobby departure preserves participant names and compacts slots");
}
void testMalformed() {
    Network net(2); net.joinAndStart();
    std::array<uint8_t, PACKET_BYTES + 1> bytes{};
    std::mt19937 rng(53);
    for (int i = 0; i < 10000; ++i) {
        for (auto& b : bytes) b = uint8_t(rng());
        net.nodes[0]->session.input(1, bytes.data(), rng() % bytes.size(), net.now);
    }
    assert(net.nodes[0]->session.state == State::Playing);
    assert(net.nodes[0]->session.transport.rejected >= 10000);
    std::puts("PASS 10,000 malformed wire packets rejected");
}
void testImageCodec() {
    auto canvas=std::make_unique<Canvas>(); canvas->reset();
    PackedImage packed{}, decoded{}; std::array<uint8_t,IMAGE_BYTES+2> compressed{};
    compressed[IMAGE_BYTES]=0xA5; compressed[IMAGE_BYTES+1]=0x5A;
    size_t blank=compressImage(packed,compressed.data(),IMAGE_BYTES);
    assert(blank==320 && decompressImage(compressed.data(),blank,decoded));
    assert(std::memcmp(packed,decoded,IMAGE_BYTES)==0);
    assert(!decompressImage(compressed.data(),blank-1,decoded));
    compressed[blank]=0x80;compressed[blank+1]=0;
    assert(!decompressImage(compressed.data(),blank+2,decoded));
    canvas->line(20,20,220,130,2,3);canvas->line(30,120,210,40,5,6);
    packImage(canvas->pixels,packed);
    size_t drawing=compressImage(packed,compressed.data(),IMAGE_BYTES);
    assert(drawing && drawing<IMAGE_BYTES/4 && decompressImage(compressed.data(),drawing,decoded));
    assert(std::memcmp(packed,decoded,IMAGE_BYTES)==0);
    assert(compressed[IMAGE_BYTES]==0xA5 && compressed[IMAGE_BYTES+1]==0x5A);
    imageFor(1,2,packed);assert(!compressImage(packed,compressed.data(),IMAGE_BYTES));
    std::mt19937 rng(73);
    for(int sample=0;sample<250;++sample) {
        for(int i=0;i<IMAGE_BYTES;++i) packed[i]=rng()%10?0:uint8_t(rng());
        size_t n=compressImage(packed,compressed.data(),IMAGE_BYTES);assert(n);
        assert(decompressImage(compressed.data(),n,decoded));assert(std::memcmp(packed,decoded,IMAGE_BYTES)==0);
    }
    for(int sample=0;sample<5000;++sample) {
        size_t n=rng()%400;
        for(size_t i=0;i<n;++i) compressed[i]=uint8_t(rng());
        decompressImage(compressed.data(),n,decoded);
    }
    std::printf("PASS lossless image codec: blank %zu bytes, two-stroke drawing %zu bytes, raw fallback, bounded malformed decoding\n",blank,drawing);
}
void testTimers() {
    Network net(3,8,10);auto& host=net.nodes[0]->session;
    net.until([&]{return net.allState(State::Lobby)&&host.count==3;});
    assert(host.setSettings(15,30));assert(!host.setSettings(13,30));
    assert(!net.nodes[1]->session.setSettings(60,60));net.joinAndStart();
    for(auto& node:net.nodes) {
        auto& s=node->session;assert(s.settings.textSeconds==15 && s.settings.drawingSeconds==30);
        assert(s.timedRound() && s.timeLeftSeconds()<=15 && s.timeLeftSeconds()>=14);
        assert(!s.submitText(""));
    }
    assert(!host.setSettings(180,180));
    net.until([&]{for(auto& n:net.nodes)if(!n->session.roundExpired())return false;return true;},1200);
    assert(net.allState(State::Playing));
    std::array<bool,3> submitted{};
    net.until([&]{for(int i=0;i<3;++i)if(!submitted[i])submitted[i]=net.nodes[i]->session.submitText(i==0?"Host kept this text":i==1?"":"   ");return submitted[0]&&submitted[1]&&submitted[2];});
    net.until([&]{return net.allState(State::Playing)&&host.stage==1;});
    for(auto& node:net.nodes) {
        auto& s=node->session;assert(s.timeLeftSeconds()<=30 && s.timeLeftSeconds()>=29);
        const char* expected=s.previous.author==0?"Host kept this text":"(No response)";
        assert(std::strcmp(s.previous.text,expected)==0);
    }
    net.until([&]{for(auto& n:net.nodes)if(!n->session.roundExpired())return false;return true;},2000);
    submitted.fill(false);PackedImage image{};
    net.until([&]{for(int i=0;i<3;++i)if(!submitted[i]){imageFor(1,net.nodes[i]->session.slot,image);submitted[i]=net.nodes[i]->session.submitImage(image);}return submitted[0]&&submitted[1]&&submitted[2];});
    uint32_t uploadStarted=net.now;assert(host.stage==1 && host.state==State::Waiting);
    net.until([&]{return net.allState(State::Playing)&&host.stage==2;});
    assert(net.now>uploadStarted+1000); // Expiry never discards an in-flight drawing.
    for(auto& node:net.nodes){imageFor(1,node->session.previous.author,image);assert(std::memcmp(image,node->session.previous.image,IMAGE_BYTES)==0);}
    std::puts("PASS synchronized host presets, writing/drawing expiry, empty timeout text, full uploads after expiry");
    Network untimed(2);assert(untimed.nodes[0]->session.setSettings(0,0));untimed.joinAndStart();
    for(int i=0;i<2100;++i)untimed.tick();
    assert(untimed.allState(State::Playing));
    for(auto& n:untimed.nodes)assert(!n->session.timedRound() && !n->session.roundExpired());
    std::puts("PASS untimed preset stays open with healthy heartbeats");
}
void testCachedRevealBarrier() {
    Network net(2,10,15);auto& host=net.nodes[0]->session;auto& guest=net.nodes[1]->session;net.joinAndStart();
    assert(host.submitText("A house"));net.until([&]{return guest.submitText("A tree");});
    net.until([&]{return net.allState(State::Playing)&&host.stage==1;});
    PackedImage hostImage{},guestImage{};std::memset(hostImage,0x33,IMAGE_BYTES);std::memset(guestImage,0x55,IMAGE_BYTES);
    net.displayEnabled=false;assert(host.submitImage(hostImage));net.until([&]{return guest.submitImage(guestImage);});
    net.until([&]{return host.state==State::CachingResults;});
    int last=0;bool sawPartial=false;
    net.until([&]{int percent=host.resultProgress(1);assert(percent>=last && percent<=100);last=percent;sawPartial|=percent>0&&percent<100;return net.allState(State::Reveal);});
    assert(sawPartial && guest.resultsReceived()==4 && guest.archive()->imageCount()==2);
    assert(std::memcmp(guest.archive()->imageData(guest.archive()->entry(0,1).imageIndex),guestImage,IMAGE_BYTES)==0);
    assert(std::memcmp(guest.archive()->imageData(guest.archive()->entry(1,1).imageIndex),hostImage,IMAGE_BYTES)==0);
    for(int i=0;i<180;++i)net.tick();
    assert(!host.canNavigate() && !host.navigate(1));host.returnLobby();assert(host.state==State::Reveal);
    guest.confirmRevealDisplayed();net.until([&]{return host.canNavigate() && host.idleAll() && !guest.transport.busy(0);});
    net.largestObject=0;assert(host.navigate(1));assert(!host.canNavigate());
    net.until([&]{return guest.stage==1 && guest.state==State::Reveal;});
    assert(std::memcmp(guest.previous.image,guestImage,IMAGE_BYTES)==0);
    assert(!host.canNavigate() && net.largestObject<=10); // A ten-byte selector replaces a 20 KiB image.
    guest.confirmRevealDisplayed();net.until([&]{return host.canNavigate();});
    assert(host.revealProgress(1)==100);host.returnLobby();net.until([&]{return net.allState(State::Lobby);});
    std::puts("PASS complete guest cache, monotonic progress, display acknowledgment lock, ten-byte reveal navigation");
}
void testHardwareTimeModel() {
    TickAccumulator ticks;assert(ticks.update(0xfffffff0u)==0xfffffff0ULL);
    assert(ticks.update(0x20)==0x100000020ULL);
    HostClock clock;
    // Host uptime is 50 seconds ahead. Host processing/queue delay cancels
    // out of the four-timestamp sample, including across uint32 wrap.
    for(int i=0;i<3;++i)assert(clock.observe(1000,51020,51420,1440));
    assert(clock.ready() && clock.time(2000)==52000 && clock.roundTrip()==40);
    assert(!clock.observe(1000,51020,51010,1040));
    assert(!clock.observe(1000,51020,51020,3000));
    assert(clock.time(2000)==52000);
    HostClock wrapped;
    for(int i=0;i<3;++i)assert(wrapped.observe(0xfffffff0u,5010,5015,29));
    assert(wrapped.ready() && std::abs(clockDifference(wrapped.time(29),5035))<=1);
    for(const auto& periods:std::vector<std::vector<int>>{{1,2},{2,1},{1,3},{3,1}}) {
        Network net(2,3,5,0,periods,{500000,23000});net.joinAndStart();
        uint32_t started=net.now;
        uint32_t deadline=net.now+net.nodes[0]->session.timeLeftMs();
        for(int i=0;i<1800;++i) {
            net.tick();auto& host=net.nodes[0]->session;auto& guest=net.nodes[1]->session;
            assert(host.clockSynchronized() && guest.clockSynchronized());
            int32_t difference=int32_t(host.timeLeftMs())-int32_t(guest.timeLeftMs());
            assert(std::abs(difference)<=150);
        }
        assert(net.now-started>=30000 && net.nodes[0]->session.timeLeftSeconds()<=30);
        net.until([&]{return net.nodes[0]->session.roundExpired()&&net.nodes[1]->session.roundExpired();},2100);
        assert(std::abs(clockDifference(net.now,deadline))<=150);
    }
    Network delayed(2,0,0,0,{1,2},{0xfffff000u,65000});delayed.commitDelay=1800;delayed.joinAndStart();
    assert(std::abs(int32_t(delayed.nodes[0]->session.timeLeftMs())-int32_t(delayed.nodes[1]->session.timeLeftMs()))<=150);
    assert(delayed.nodes[0]->session.timeLeftMs()<59500); // Late delivery never grants a fresh duration.
    Network wrappedGuest(2,0,0,0,{2,1},{65000,0xfffff000u});wrappedGuest.joinAndStart();
    assert(std::abs(int32_t(wrappedGuest.nodes[0]->session.timeLeftMs())-int32_t(wrappedGuest.nodes[1]->session.timeLeftMs()))<=150);
    std::puts("PASS millisecond clocks at 60/30/20 FPS in both host roles, different boot times, clock wrap and delayed round commits");
}
void testDownloadRoom() {
    constexpr uint32_t nonce=0x781bc134;
    Network net(2);
    net.nodes[0]->session.requireDownloadGuest(nonce);
    net.nodes[1]->session.setDownloadGuest(nonce+1);
    uint8_t stale[sessionwire::HELLO_BYTES+8]{};stale[0]=sessionwire::Hello;
    std::memcpy(stale+1,"OldGuest",8);write32(stale+NAME_LIMIT+2,presetPhotoId(0));stale[NAME_LIMIT+6]=1;
    write32(stale+sessionwire::HELLO_TAG,0x8251);write32(stale+sessionwire::HELLO_BYTES,nonce);
    write32(stale+sessionwire::HELLO_BYTES+4,DOWNLOAD_BUILD+1);
    assert(net.nodes[1]->session.transport.queue(0,stale,sizeof(stale),net.now));
    for(int i=0;i<100;++i)net.tick();
    assert(net.nodes[0]->session.count==1 && net.nodes[1]->session.state==State::Joining);
    net.nodes[1]->session.setDownloadGuest(nonce+1);
    for(int i=0;i<100;++i)net.tick();
    assert(net.nodes[0]->session.count==1);
    net.nodes[1]->session.setDownloadGuest(nonce);
    net.until([&]{return net.allState(State::Lobby) && net.nodes[0]->session.count==2;});
    net.nodes[1]->session.setReady(true);
    net.until([&]{return net.nodes[0]->session.canStart();});
    assert(net.nodes[0]->session.playerSynchronized(1));
    net.packets.clear();net.nodes[0]->session.beginHost(0x11223344,"LocalHost",net.now);
    net.nodes[1]->session.beginClient("LocalGuest",net.now);
    net.until([&]{return net.allState(State::Lobby) && net.nodes[0]->session.count==2;});
    std::puts("PASS Download Play room rejects wrong-token/wrong-build limited guests, accepts a matching guest, synchronizes clocks and clears binding for ordinary rooms");
}
void testPortraitSharing(){
    Network net(8,12,20,3);std::array<std::unique_ptr<MiiPhoto>,8> expected;
    for(int i=0;i<8;++i){
        expected[i]=std::make_unique<MiiPhoto>(presetPhoto(unsigned(i)));
        // Valid, distinct images created without linking the Mii editor.
        expected[i]->pixels[100+i]=presetPhoto(0).pixels[48*96+48];
        assert(net.nodes[i]->session.setPhoto(*expected[i]));
        net.nodes[i]->session.transport.setPacketBudget(1);
    }
    net.until([&]{return net.allState(State::Lobby)&&net.nodes[0]->session.count==8;});
    for(int i=1;i<8;++i)net.nodes[i]->session.setReady(true);
    assert(!net.nodes[0]->session.canStart()); // Custom photo transfer is a Start barrier.
    net.until([&]{return net.nodes[0]->session.canStart();});
    for(auto& n:net.nodes)for(int slot=0;slot<8;++slot){
        const char* name=n->session.players[slot].name;int source=!std::strcmp(name,"Host")?0:name[5]-'0';
        assert(n->session.photosReady());assert(n->session.photoProgress(slot)==100);
        assert(!std::memcmp(n->session.playerPhoto(slot).pixels,expected[source]->pixels,MII_PHOTO_PIXELS));
    }
    // A host edit invalidates its previous photo receipts even while guests
    // remain ready. Then reuse a departed guest's endpoint with a new picture.
    expected[0]->pixels[200]=expected[1]->pixels[48*96+48];assert(net.nodes[0]->session.setPhoto(*expected[0]));assert(!net.nodes[0]->session.canStart());
    net.until([&]{return net.nodes[0]->session.canStart();});
    for(auto& n:net.nodes)assert(photoHash(n->session.playerPhoto(0))==photoHash(*expected[0]));
    net.nodes[3]->session.abort("Changing profile");net.until([&]{return net.nodes[0]->session.count==7;});
    expected[3]->pixels[210]=expected[2]->pixels[48*96+48];net.nodes[3]->session.beginClient("Guest3",net.now);assert(net.nodes[3]->session.setPhoto(*expected[3]));
    net.until([&]{return net.nodes[0]->session.count==8 && net.nodes[3]->session.state==State::Lobby;});net.nodes[3]->session.setReady(true);
    net.until([&]{return net.nodes[0]->session.canStart();});
    for(auto& n:net.nodes){int found=-1;for(int i=0;i<8;++i)if(!std::strcmp(n->session.players[i].name,"Guest3"))found=i;assert(found>=0);assert(photoHash(n->session.playerPhoto(found))==photoHash(*expected[3]));}
    assert(net.nodes[0]->session.start());
    net.until([&]{return net.allState(State::Playing);});
    MiiPhoto bad=presetPhoto(0);bad.pixels[0]=1;
    assert(!net.nodes[0]->session.setPhoto(bad));
    std::puts("PASS eight distinct portraits: guest uploads, host redistribution, exact pixel equality, loss/duplicates/corruption, one-packet budget, host edit/guest rejoin and Start barrier");
}

void testLatePacketsOnRejoin(){
    Network net(2);
    net.until([&]{return net.allState(State::Lobby) && net.nodes[0]->session.count==2 && !net.nodes[1]->session.transport.busy(0);});
    // Hold an actual, valid packet from the old connection until the host
    // has removed that player. It must not claim the empty endpoint again.
    uint8_t heartbeat=15;assert(net.nodes[1]->session.transport.queue(0,&heartbeat,1,net.now));
    std::vector<uint8_t> delayed;
    net.until([&]{for(auto i=net.packets.begin();i!=net.packets.end();++i){
        if(i->from==1 && i->bytes.size()==HEADER_BYTES+1 && i->bytes[5]==1 && i->bytes[HEADER_BYTES]==heartbeat){delayed=i->bytes;net.packets.erase(i);return true;}
    }return false;});
    net.nodes[1]->session.abort("Changing profile");
    net.until([&]{return net.nodes[0]->session.count==1;});
    net.nodes[0]->session.input(1,delayed.data(),delayed.size(),net.now);
    net.nodes[1]->session.beginClient("Rejoined",net.now);
    assert(net.nodes[1]->session.setPhoto(presetPhoto(3)));
    net.until([&]{return net.allState(State::Lobby) && net.nodes[0]->session.count==2;},2000);
    assert(!std::strcmp(net.nodes[0]->session.players[1].name,"Rejoined"));
    std::puts("PASS delayed packet from a departed player cannot block a fresh Hello or profile on the same endpoint");
}

int main(int argc,char** argv) {
    if(argc==2 && !std::strcmp(argv[1],"--download-room")){testDownloadRoom();return 0;}
    if(argc==2 && !std::strcmp(argv[1],"--rejoin")){testLatePacketsOnRejoin();return 0;}
    testLatePacketsOnRejoin();testPortraitSharing();testCanvas();testImageCodec();testHardwareTimeModel();testTimers();testCachedRevealBarrier();
    for (int n = 2; n <= 8; ++n) play(n, 0, 0, 0);
    play(4, 18, 25, 5); play(8, 10, 12, 2);
    play(8,10,12,2,1,true);
    testRepeatedMatches(); testDisconnect(); testGuestEnd(); testLobbyLeave(); testMalformed();testDownloadRoom();
    std::puts("All portable game/transport tests passed.");
}

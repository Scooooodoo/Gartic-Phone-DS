#pragma once
#include "session.hpp"
#include "download_play.hpp"
#include "session_messages.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <deque>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace gp;
struct Network;
struct Node { Session session; Network* net; int index; uint32_t epoch=0; int period=1; };
struct Packet { int from, to, endpoint; uint32_t due; std::vector<uint8_t> bytes; };
struct Network {
    std::vector<std::unique_ptr<Node>> nodes;
    std::deque<Packet> packets;
    std::mt19937 rng{92173};
    uint32_t now = 1;
    uint32_t steps=0;
    uint32_t commitDelay=0;
    uint16_t mask = 1;
    int loss = 0, duplicates = 0, corrupt = 0;
    bool displayEnabled = true;
    bool blockModeReady=false;
    size_t largestObject = 0;
    static bool send(void* context, int peer, const uint8_t* data, size_t size) {
        Node* node = static_cast<Node*>(context); Network& net = *node->net;
        if (size >= HEADER_BYTES && data[5] == 1) net.largestObject = std::max(net.largestObject, size_t(read32(data + 20)));
        if(net.blockModeReady && size>HEADER_BYTES && data[5]==1 && data[HEADER_BYTES]==gp::sessionwire::ModeReady)return true;
        int to = node->index ? 0 : peer;
        if (to < 0 || to >= int(net.nodes.size())) return false;
        if (int(net.rng() % 100) < net.loss) return true;
        Packet p{node->index, to, node->index ? node->index : 0, uint32_t(net.now + 17*(1 + net.rng() % 4)), std::vector<uint8_t>(data, data + size)};
        if(size>HEADER_BYTES && data[5]==1 && data[HEADER_BYTES]==6)p.due+=net.commitDelay;
        if (size > HEADER_BYTES && int(net.rng() % 1000) < net.corrupt) p.bytes[HEADER_BYTES] ^= 0x80;
        net.packets.push_back(p);
        if (int(net.rng() % 100) < net.duplicates) { p.due += 17*(2 + net.rng() % 4); net.packets.push_back(p); }
        return true;
    }
    Network(int count, int lossPercent = 0, int duplicatePercent = 0, int corruptionPermille = 0,
            std::vector<int> periods={},std::vector<uint32_t> epochs={})
        : loss(lossPercent), duplicates(duplicatePercent), corrupt(corruptionPermille) {
        for (int i = 0; i < count; ++i) {
            auto node = std::make_unique<Node>(); node->net = this; node->index = i;
            if(i<int(periods.size()))node->period=periods[i];
            if(i<int(epochs.size()))node->epoch=epochs[i];
            node->session.attach(node.get(), send);assert(node->session.setPhoto(presetPhoto(unsigned(i)))); nodes.push_back(std::move(node)); mask |= uint16_t(1u << i);
        }
        nodes[0]->session.beginHost(0x1294317, "Host", now+nodes[0]->epoch);
        for (int i = 1; i < count; ++i) { char name[11] = "Guest0"; name[5] = char('0' + i); nodes[i]->session.beginClient(name, now+nodes[i]->epoch); }
    }
    void tick() {
        now+=17;++steps;
        // Deliberately deliver packets out of their send order.
        for (auto it = packets.begin(); it != packets.end();) {
            if (clockDifference(now,it->due)>=0 && steps%nodes[it->to]->period==0) {
                auto p = std::move(*it); it = packets.erase(it);
                if ((mask & (1u << p.from)) && (mask & (1u << p.to))) nodes[p.to]->session.input(p.endpoint, p.bytes.data(), p.bytes.size(), now+nodes[p.to]->epoch);
            } else ++it;
        }
        for (auto& n : nodes) if ((mask & (1u << n->index)) && steps%n->period==0) n->session.tick(now+n->epoch, mask);
        // The native App confirms only after rendering the selected entry.
        if (displayEnabled) for (auto& n : nodes) if ((mask & (1u << n->index)) && steps%n->period==0) n->session.confirmRevealDisplayed();
    }
    template<class Predicate> void until(Predicate done, int limit = 50000) {
        while (limit-- > 0) { if (done()) return; tick(); }
        for (auto& node : nodes) std::fprintf(stderr, "node%d state%d stage%d chain%d count%d mask%02x err=%s tx=%d now=%u\n",
            node->index, int(node->session.state), node->session.stage, node->session.chain, node->session.count,
            node->session.submittedMask, node->session.error, node->session.transport.busy(0), now);
        assert(false && "Network scenario timed out");
    }
    bool allState(State state) const { for (const auto& n : nodes) if (n->session.state != state) return false; return true; }
    void joinAndStart() {
        until([&] { return allState(State::Lobby) && nodes[0]->session.count == nodes.size(); });
        for (size_t i = 1; i < nodes.size(); ++i) nodes[i]->session.setReady(true);
        until([&] { return nodes[0]->session.canStart(); });
        assert(nodes[0]->session.start());
        until([&] { return allState(State::Playing); });
        for(const auto& node:nodes)for(size_t i=0;i<nodes.size();++i){
            const char* name=node->session.players[i].name;unsigned source=!std::strcmp(name,"Host")?0u:unsigned(name[5]-'0');assert(source<nodes.size());
            assert(node->session.players[i].photoId==presetPhotoId(source));
            assert(photoHash(node->session.playerPhoto(int(i)))==presetPhotoId(source));
        }
    }
};

void imageFor(int stage, int author, uint8_t* image) {
    for (int i = 0; i < IMAGE_BYTES; ++i) image[i] = uint8_t((i * 131 + stage * 37 + author * 19) & 255);
}

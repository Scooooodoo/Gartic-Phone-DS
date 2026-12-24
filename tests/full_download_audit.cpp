// Production payload, independent receiver reconstruction, one outstanding
// radio command, per-recipient airtime and deterministic loss. This is a
// protocol/timing model, not a measurement of eight physical consoles.
#include "download_receiver_fixture.hpp"
#include <fstream>
#include <iterator>
#include <string>
struct FullTransfer:BroadcastTest {
    std::vector<uint8_t> bundle;
    FullTransfer(const char* path,unsigned n,bool drop):BroadcastTest(n,drop){
        std::ifstream file(path,std::ios::binary);assert(file);
        bundle.assign(std::istreambuf_iterator<char>(file),{});
        DownloadPackage production;assert(production.parse(bundle.data(),bundle.size()));
        boot.assign(production.bootstrap,production.bootstrap+production.bootSize);
        menu.assign(production.menu,production.menu+production.menuSize);
        guest.assign(production.guest,production.guest+production.guestSize);
        package=production;package.bootstrap=boot.data();package.menu=menu.data();package.guest=guest.data();
        host.cancel();assert(host.begin(package,now,n,this,send));
        for(unsigned i=0;i<n;++i){devices[i].blocks.assign(package.codeBlocks()+1,false);assert(host.observe(devices[i].aid,devices[i].mac));}
        frameStep=2;hardwareCredit=strictStages=true;delayLastLength=false;launchSpread=selectionSpread=0;
    }
    uint32_t window()const{
        uint32_t first=0xffffffff,last=0;
        for(unsigned i=0;i<count;++i){assert(host.peer(i).phases==15);first=std::min(first,host.peer(i).phaseAt[0]);last=std::max(last,host.peer(i).phaseAt[3]);}
        return last-first;
    }
};
int main(int argc,char** argv){
    assert(argc==2);std::puts("scenario,guests,window_ms,wire_packets,shared_boot_packets,shared_game_packets,saved_duplicate_packets");
    unsigned solo=0;
    for(bool loss:{false,true})for(unsigned n=1;n<=7;++n){
        FullTransfer t(argv[1],n,loss);t.run();
        if(!loss && n==1)solo=t.host.packets;
        if(!loss && n==7)assert(t.host.packets<2*solo);
        std::printf("%s,%u,%u,%u,%u,%u,%u\n",loss?"all-loss":"clean",n,t.window(),t.host.packets,t.sharedBoot,t.sharedGame,t.host.savedPackets);
    }
    FullTransfer weak(argv[1],7,true);weak.lossMask=1;weak.run();
    std::printf("one-weak,7,%u,%u,%u,%u,%u\n",weak.window(),weak.host.packets,weak.sharedBoot,weak.sharedGame,weak.host.savedPackets);
    FullTransfer late(argv[1],7,true);late.devices[6].bootDelay=10000;late.run();
    std::printf("late-receiver,7,%u,%u,%u,%u,%u\n",late.window(),late.host.packets,late.sharedBoot,late.sharedGame,late.host.savedPackets);
    std::puts("PASS production payload: all bytes reconstructed for one through seven receivers, loss, one weak receiver, late reconnects, actual masks and single-command airtime");
}

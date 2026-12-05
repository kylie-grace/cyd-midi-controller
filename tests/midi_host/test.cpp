// Actual complete adapter compiled with host-only SDK stand-ins.
#include "host.h"
#include <cstdio>
#include <cstring>
#include "../../midi_host.cpp"
#ifdef NDEBUG
#error Assertions must remain enabled
#endif
static unsigned groups=0;
void pass(const char* name) { std::printf("PASS %u: %s\n",++groups,name); }
void mount(uint8_t index=0,uint8_t outputs=1) {
    fakeMounted[index]=true;
    const tuh_midi_mount_cb_t info={1,1,1,outputs};
    tuh_midi_mount_cb(index,&info);
}
void framing() {
    using namespace cydmidiusb;
    for(uint8_t channel=0;channel<16;++channel) for(uint8_t high=8;high<=14;++high) {
        Packet packet={{0xAA,0xAA,0xAA,0xAA}};
        const uint8_t status=static_cast<uint8_t>((high<<4)|channel);
        assert(frame(status,127,64,packet));
        assert(packet.bytes[0]==high && packet.bytes[1]==status && packet.bytes[2]==127);
        assert(packet.bytes[3]==((high==12 || high==13)?0:64));
    }
    pass("all-channels-correct-CIN-and-two-versus-three-byte-padding");
    struct Common { uint8_t status,cin,length; };
    for(const auto message: {Common{0xF1,2,2},Common{0xF2,3,3},Common{0xF3,2,2},Common{0xF6,5,1}}) {
        Packet packet={}; assert(frame(message.status,1,2,packet));
        assert(packet.bytes[0]==message.cin && packet.bytes[1]==message.status);
        assert(packet.bytes[2]==(message.length>1?1:0) && packet.bytes[3]==(message.length>2?2:0));
    }
    for(const unsigned status: {0xF8,0xFA,0xFB,0xFC,0xFE,0xFF}) {
        Packet packet={}; assert(frame(static_cast<uint8_t>(status),255,255,packet));
        assert(packet.bytes[0]==15 && packet.bytes[1]==status && packet.bytes[2]==0 && packet.bytes[3]==0);
    }
    pass("system-common-realtime-and-clock-packets-have-correct-zero-padding");
    for(unsigned status=0;status<256;++status) {
        if(status>=128 && status<=239) continue;
        if(status==0xF1 || status==0xF2 || status==0xF3 || status==0xF6 || status==0xF8 || status==0xFA || status==0xFB || status==0xFC || status==0xFE || status==0xFF) continue;
        Packet packet={{1,2,3,4}},old=packet;
        assert(!frame(static_cast<uint8_t>(status),1,2,packet));
        assert(std::memcmp(&packet,&old,sizeof(packet))==0);
    }
    Packet packet={};
    assert(!frame(0x90,128,0,packet) && !frame(0x90,1,128,packet));
    assert(frame(0xC0,1,255,packet) && packet.bytes[3]==0);
    pass("invalid-data-running-status-sysex-and-undefined-statuses-rejected-without-output");
}
int main() {
    using namespace cydmidiusb;
    framing();
    assert(!connected() && readyToStop() && !send(0x90,60,100) && accepted.empty());
    fakeHost=true; assert(!begin() && phyCreates==0); fakeHost=false;
    fakeDevice=true; assert(!begin() && phyCreates==0); fakeDevice=false;
    pass("unavailable-and-another-existing-usb-stack-never-send-or-take-over");
    fakePhyCreate=-1; assert(!begin()); fakePhyCreate=ESP_OK;
    fakeInit=false; fakePartialInit=true;
    assert(!begin() && !fakeHost && phyDeletes==1);
    fakeInit=true; fakePartialInit=false;
    assert(begin() && !connected());
    mount(0,0); assert(!connected());
    mount(); assert(connected());
    const auto initialInits=hostInits; assert(begin() && hostInits==initialInits);
    pass("initialization-failure-cleanup-and-output-capable-mount-selection");
    assert(send(0x90,60,100) && accepted.size()==1 && !readyToStop());
    assert(accepted.back().bytes[0]==9 && accepted.back().bytes[1]==0x90);
    tuh_midi_tx_cb(1,4); assert(!readyToStop());
    tuh_midi_tx_cb(0,0); assert(!readyToStop());
    tuh_midi_tx_cb(0,4); assert(readyToStop());
    pass("accepted-packet-completion-accounting-ignores-other-interfaces-and-zero-length");
    const auto count=accepted.size(); fakeAccept=false;
    assert(!send(0x80,60,0) && accepted.size()==count && readyToStop());
    fakeAccept=true; assert(send(0x80,60,0) && accepted.size()==count+1);
    assert(!readyToStop()); tuh_midi_tx_cb(0,4); assert(readyToStop());
    pass("full-fifo-false-is-nonmutating-and-safe-to-retry-once");
    assert(send(0x90,62,100));
    fakeMounted[0]=false; tuh_midi_umount_cb(0);
    assert(!connected() && readyToStop());
    const auto detachedCount=accepted.size(); poll(); mount(); poll();
    assert(accepted.size()==detachedCount && readyToStop());
    pass("detach-drops-accounting-and-never-replays-packets-on-remount");
    fakeDeinit=false; const auto deleted=phyDeletes;
    assert(!end() && phyDeletes==deleted && !connected() && !begin());
    fakeDeinit=true; assert(end() && phyDeletes==deleted+1 && !fakeHost);
    assert(end());
    pass("teardown-failure-retains-phy-and-retry-releases-host-before-phy");
    assert(begin()); mount();
    fakePhyDelete=-1; assert(!end() && !fakeHost && !begin());
    fakePhyDelete=ESP_OK; assert(end());
    pass("phy-cleanup-failure-is-visible-and-retriable");
    std::printf("GROUPS_PASSED=%u\n",groups);
}

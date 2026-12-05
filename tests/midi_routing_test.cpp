// Exact extracted production routing/panic functions; no SDK or real transport.
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "midi_host.h"
#ifdef NDEBUG
#error Assertions must stay enabled
#endif
using byte=uint8_t;
using esp_gatt_if_t=uint8_t;
constexpr esp_gatt_if_t ESP_GATT_IF_NONE=0xFF;
struct BLECharacteristic { uint16_t getHandle() const { return 42; } };
struct BLE2902 { bool notifications=true; bool getNotifications() const { return notifications; } };
static BLECharacteristic characteristic;
static BLE2902 cccd;
BLECharacteristic* pCharacteristic=&characteristic;
BLE2902* midiCccd=&cccd;
std::atomic<bool> deviceConnected{false};
std::atomic<uint32_t> bleRoute{0x00FF0000U};
esp_gatt_if_t midiGattsIf=ESP_GATT_IF_NONE;
uint16_t midiConnId=0;
uint8_t midiPacket[]={0x80,0x80,0,0x60,0x7F};
static uint32_t clockNow=0;
static unsigned delayCalls=0,pollCalls=0,attempts=0;
static bool usbConnected=false,usbFull=false,detachAfterAttempt=false;
static unsigned failuresRemaining=0;
struct Event { uint32_t at; std::vector<uint8_t> data; };
static std::vector<Event> acceptedUsb,acceptedBle;
static std::vector<uint32_t> attemptTimes;
unsigned long millis() { return clockNow; }
void delay(uint32_t value) { ++delayCalls; clockNow+=value; }
int esp_ble_gatts_send_indicate(esp_gatt_if_t interfaceId,uint16_t connectionId,
                               uint16_t handle,size_t length,uint8_t* bytes,bool confirm) {
    assert(interfaceId==7 && connectionId==9 && handle==42 && !confirm && length==5);
    acceptedBle.push_back({clockNow,std::vector<uint8_t>(bytes,bytes+length)});
    return 0;
}
namespace cydmidiusb {
void poll() { ++pollCalls; if(detachAfterAttempt && attempts) usbConnected=false; }
bool connected() { return usbConnected; }
bool send(uint8_t status,uint8_t data1,uint8_t data2) {
    ++attempts; attemptTimes.push_back(clockNow);
    if(!usbConnected || usbFull) return false;
    if(failuresRemaining) { --failuresRemaining; return false; }
    Packet packet={}; assert(frame(status,data1,data2,packet));
    acceptedUsb.push_back({clockNow,std::vector<uint8_t>(packet.bytes,packet.bytes+4)});
    return true;
}
}
// Contains exact functions, including their original #if branches.
#pragma warning(push)
// Original panic loop validates i in [0,127]; MSVC does not infer byte range.
#pragma warning(disable:4244)
#include "production-routing.h"
#pragma warning(pop)
static unsigned groups=0;
void pass(const char* name) { std::printf("PASS %u: %s\n",++groups,name); }
void reset(bool usb,bool ble) {
    clockNow=0; delayCalls=pollCalls=attempts=0;
    usbConnected=usb; usbFull=detachAfterAttempt=false; failuresRemaining=0;
    acceptedUsb.clear(); acceptedBle.clear(); attemptTimes.clear();
    deviceConnected=ble; bleRoute=(7U<<16)|9U; midiGattsIf=7; midiConnId=9;
    pCharacteristic=&characteristic; midiCccd=&cccd; cccd.notifications=true;
}
void checkNote() {
    for(const auto& event:acceptedUsb) assert((event.data==std::vector<uint8_t>{9,0x90,60,100}));
    for(const auto& event:acceptedBle) assert((event.data==std::vector<uint8_t>{0x80,0x80,0x90,60,100}));
}
void checkPanic(const std::vector<Event>& events,bool usb) {
    assert(events.size()==129);
    const size_t offset=usb?1:2;
    assert(events[0].data[offset]==0xB0 && events[0].data[offset+1]==123 && events[0].data[offset+2]==0);
    for(unsigned note=0;note<128;++note) {
        const auto& event=events[note+1];
        assert(event.data[offset]==0x80 && event.data[offset+1]==note && event.data[offset+2]==0);
        if(note) assert(uint32_t(event.at-events[note].at)>=2);
    }
}
int main() {
    reset(true,false); sendMIDI(0x90,60,100); checkNote();
    assert(acceptedUsb.size()==1 && acceptedBle.empty() && attempts==1 && delayCalls==0);
    pass("usb-only-routes-without-ble-or-retry-after-acceptance");
    reset(false,true); sendMIDI(0x90,60,100); checkNote();
    assert(acceptedUsb.empty() && acceptedBle.size()==1 && attempts==0);
    pass("ble-only-routes-without-usb-attempt");
    reset(true,true); sendMIDI(0x90,60,100); checkNote();
    assert(acceptedUsb.size()==1 && acceptedBle.size()==1 && attempts==1);
    pass("both-transports-receive-one-identical-midi-message");
    reset(false,false); sendMIDI(0x90,60,100);
    assert(acceptedUsb.empty() && acceptedBle.empty() && attempts==0);
    pass("disconnected-transports-produce-no-output");
    reset(true,true); cccd.notifications=false; sendMIDI(0x90,60,100);
    assert(acceptedUsb.size()==1 && acceptedBle.empty());
    reset(true,true); bleRoute=0x00FF0000U; sendMIDI(0x90,60,100);
    assert(acceptedUsb.size()==1 && acceptedBle.empty());
    reset(true,true); pCharacteristic=nullptr; sendMIDI(0x90,60,100);
    assert(acceptedUsb.size()==1 && acceptedBle.empty());
    pass("ble-unsubscribed-invalid-route-or-missing-characteristic-keeps-usb-path");
    reset(true,true); usbFull=true; sendMIDI(0x90,60,100); checkNote();
    assert(acceptedUsb.empty() && acceptedBle.size()==1 && attempts==4 && delayCalls==3 && clockNow==3);
    assert((attemptTimes==std::vector<uint32_t>{0,1,2,3}));
    pass("permanent-full-fifo-retries-for-three-paced-milliseconds-then-still-sends-ble-once");
    reset(true,true); failuresRemaining=2; sendMIDI(0x90,60,100); checkNote();
    assert(attempts==3 && delayCalls==2 && acceptedUsb.size()==1 && acceptedBle.size()==1);
    pass("transient-full-fifo-accepts-once-and-never-retries-success");
    reset(true,true); failuresRemaining=2; detachAfterAttempt=true; sendMIDI(0x90,60,100);
    // The while condition invokes send before its connection check; the adapter
    // rejects that final unavailable call without accepting any bytes.
    assert(!usbConnected && attempts==2 && acceptedUsb.empty() && acceptedBle.size()==1);
    pass("disconnect-during-retry-accepts-no-usb-bytes-and-keeps-ble-output");
    reset(true,true); usbFull=true; clockNow=UINT32_MAX-1; sendMIDI(0x90,60,100);
    assert(clockNow==1 && attempts==4 && acceptedUsb.empty() && acceptedBle.size()==1);
    pass("retry-deadline-survives-uint32-millis-wrap");
    reset(true,true); stopAllModes();
    checkPanic(acceptedUsb,true); checkPanic(acceptedBle,false);
    assert(attempts==129 && delayCalls==128 && clockNow==256 && pollCalls>=257);
    pass("panic-sends-cc123-plus-all-128-note-offs-once-with-two-ms-pacing-and-usb-polls");
    reset(false,true); stopAllModes();
    checkPanic(acceptedBle,false);
    assert(acceptedUsb.empty() && attempts==0 && clockNow==256 && pollCalls>=257);
    pass("ble-only-panic-retains-all-original-note-offs-and-pacing");
    reset(true,true); usbFull=true; stopAllModes();
    checkPanic(acceptedBle,false);
    assert(acceptedUsb.empty() && attempts==4*129 && clockNow==3*129+256 && pollCalls>=257);
    pass("full-usb-panic-remains-bounded-and-never-starves-the-ble-panic-sequence");
    std::printf("GROUPS_PASSED=%u\n",groups);
}

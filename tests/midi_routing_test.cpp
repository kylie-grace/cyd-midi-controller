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
constexpr uint16_t BLE_HS_CONN_HANDLE_NONE=0xFFFF;
struct ble_gap_conn_desc { uint16_t conn_handle=9; };
struct BLECharacteristic {
    std::vector<uint8_t> value;
    unsigned writes=0;
    uint16_t getHandle() const { return 42; }
    void setValue(uint8_t* data,size_t length) { ++writes; value.assign(data,data+length); }
};
struct BLEServer {
    unsigned updates=0;
    uint16_t getConnId() const { return 9; }
    void updateConnParams(uint16_t handle,uint16_t low,uint16_t high,uint16_t latency,uint16_t timeout) {
        assert(handle==9 && low==9 && high==12 && latency==0 && timeout==400); ++updates;
    }
};
struct BLEServerCallbacks { virtual ~BLEServerCallbacks()=default; };
struct BLECharacteristicCallbacks {
    virtual ~BLECharacteristicCallbacks()=default;
    virtual void onSubscribe(BLECharacteristic*,ble_gap_conn_desc*,uint16_t) {}
};
struct BLEDevice { static void startAdvertising() {} };
static BLECharacteristic characteristicFixture;
BLECharacteristic* pCharacteristic=&characteristicFixture;
std::atomic<bool> deviceConnected{false};
std::atomic<bool> bleUiChanged{false};
std::atomic<uint16_t> bleNotifyConnection{BLE_HS_CONN_HANDLE_NONE};
uint8_t midiPacket[]={0x80,0x80,0,0x60,0x7F};
static uint32_t clockNow=0;
static unsigned delayCalls=0,pollCalls=0,attempts=0;
static bool usbConnected=false,usbFull=false,detachAfterAttempt=false;
static unsigned failuresRemaining=0;
static unsigned mbufAllocated=0,mbufConsumed=0;
static bool allocationFails=false;
static int notifyResult=0;
struct Event { uint32_t at; std::vector<uint8_t> data; };
static std::vector<Event> acceptedUsb,acceptedBle;
static std::vector<uint32_t> attemptTimes;
unsigned long millis() { return clockNow; }
void delay(uint32_t value) { ++delayCalls; clockNow+=value; }
struct os_mbuf { std::vector<uint8_t> data; };
os_mbuf* ble_hs_mbuf_from_flat(const void* data,uint16_t length) {
    if(allocationFails) return nullptr;
    assert(length==5); ++mbufAllocated;
    const auto* bytes=static_cast<const uint8_t*>(data);
    return new os_mbuf{std::vector<uint8_t>(bytes,bytes+length)};
}
int ble_gatts_notify_custom(uint16_t connectionId,uint16_t handle,os_mbuf* buffer) {
    assert(connectionId==9 && handle==42 && buffer);
    if(notifyResult==0) acceptedBle.push_back({clockNow,buffer->data});
    delete buffer; ++mbufConsumed; // API consumes the mbuf even on failure.
    return notifyResult;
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
    deviceConnected=ble; bleNotifyConnection=ble?9:BLE_HS_CONN_HANDLE_NONE;
    bleUiChanged=false; pCharacteristic=&characteristicFixture;
    characteristicFixture.value.clear(); characteristicFixture.writes=0;
    mbufAllocated=mbufConsumed=0; allocationFails=false; notifyResult=0;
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
    reset(true,true); bleNotifyConnection=BLE_HS_CONN_HANDLE_NONE; sendMIDI(0x90,60,100);
    assert(acceptedUsb.size()==1 && acceptedBle.empty());
    reset(true,true); pCharacteristic=nullptr; sendMIDI(0x90,60,100);
    assert(acceptedUsb.size()==1 && acceptedBle.empty());
    pass("ble-unsubscribed-or-missing-characteristic-keeps-usb-path");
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
    assert(mbufAllocated==mbufConsumed);

    reset(true,false);
    MIDICallbacks serverCallbacks; BLEServer server;
    serverCallbacks.onConnect(&server);
    assert(deviceConnected.load() && bleNotifyConnection==BLE_HS_CONN_HANDLE_NONE && server.updates==1);
    sendMIDI(0x90,60,100);
    assert(acceptedUsb.size()==1 && acceptedBle.empty() && mbufAllocated==0);
    MIDICharacteristicCallbacks characteristicCallbacks;
    ble_gap_conn_desc desc;
    characteristicCallbacks.onSubscribe(pCharacteristic,&desc,1);
    sendMIDI(0x90,60,100);
    assert(acceptedUsb.size()==2 && acceptedBle.size()==1 && mbufAllocated==mbufConsumed);
    assert(characteristicFixture.writes==0 && characteristicFixture.value.empty());
    pass("connect-alone-does-not-notify-and-actual-notification-subscription-enables-owned-buffer-send");
    characteristicCallbacks.onSubscribe(pCharacteristic,&desc,2); // indications only
    sendMIDI(0x90,60,100);
    assert(acceptedBle.size()==1 && bleNotifyConnection==BLE_HS_CONN_HANDLE_NONE);
    characteristicCallbacks.onSubscribe(pCharacteristic,&desc,3);
    characteristicCallbacks.onSubscribe(pCharacteristic,&desc,0);
    sendMIDI(0x90,60,100);
    assert(acceptedBle.size()==1);
    pass("indications-only-and-unsubscribe-do-not-leak-midi-notifications");
    characteristicCallbacks.onSubscribe(pCharacteristic,&desc,1);
    ble_gap_conn_desc other; other.conn_handle=10;
    characteristicCallbacks.onSubscribe(pCharacteristic,&other,0);
    assert(bleNotifyConnection==9);
    BLECharacteristic otherCharacteristic;
    characteristicCallbacks.onSubscribe(&otherCharacteristic,&desc,0);
    characteristicCallbacks.onSubscribe(pCharacteristic,nullptr,0);
    assert(bleNotifyConnection==9);
    serverCallbacks.onDisconnect(&server);
    assert(!deviceConnected.load() && bleNotifyConnection==BLE_HS_CONN_HANDLE_NONE && bleUiChanged.load());
    characteristicCallbacks.onSubscribe(pCharacteristic,&desc,1);
    assert(bleNotifyConnection==BLE_HS_CONN_HANDLE_NONE);
    sendMIDI(0x90,60,100); assert(acceptedBle.size()==1);
    pass("unrelated-unsubscribe-is-ignored-and-disconnect-clears-subscription-without-usb-use-in-callbacks");
    reset(true,true); allocationFails=true; sendMIDI(0x90,60,100);
    assert(acceptedUsb.size()==1 && acceptedBle.empty() && mbufAllocated==0 && mbufConsumed==0);
    reset(true,true); notifyResult=-1; sendMIDI(0x90,60,100);
    assert(acceptedUsb.size()==1 && acceptedBle.empty() && mbufAllocated==1 && mbufConsumed==1);
    pass("allocation-and-notify-failures-preserve-usb-and-consume-notification-buffer-exactly-once");
    reset(false,true);
    characteristicFixture.value={0x90,60,100};
    characteristicCallbacks.onRead(&characteristicFixture);
    assert(characteristicFixture.value.empty() && characteristicFixture.writes==1);
    sendMIDI(0x90,60,100); sendMIDI(0x80,60,0);
    assert(acceptedBle.size()==2 && acceptedBle[0].data[2]==0x90 && acceptedBle[1].data[2]==0x80);
    assert(characteristicFixture.value.empty() && characteristicFixture.writes==1 && mbufAllocated==mbufConsumed);
    pass("read-remains-empty-and-back-to-back-midi-uses-independent-owned-buffers");
    std::printf("GROUPS_PASSED=%u\n",groups);
}

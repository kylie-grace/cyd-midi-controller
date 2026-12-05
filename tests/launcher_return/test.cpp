// Actual complete return implementation with SDK/device/clock stand-ins.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef NDEBUG
#error Assertions must remain enabled
#endif

constexpr int ESP_OK = 0, ESP_FAIL = -1;
constexpr int ESP_PARTITION_TYPE_APP = 0;
constexpr int ESP_PARTITION_SUBTYPE_APP_TEST = 0x20;
constexpr int ESP_SLEEP_WAKEUP_TIMER = 4;
struct esp_partition_t { uint32_t address = 0x10000, size = 0x180000; };
// Only fields read by production are represented. This tests the guard logic,
// not the SDK image-header ABI or physical flash parsing.
struct esp_image_header_t { uint8_t magic = 0xE9, segment_count = 1; uint16_t chip_id = 9; };
struct Message { uint8_t status, note, velocity; };
struct Host {
    esp_partition_t partition;
    esp_image_header_t header;
    bool present = true, readOk = true, neverReady = false, hostEndOk = true;
    int timerResult = ESP_OK;
    unsigned reads = 0, searches = 0, polls = 0, readyAfter = 3, delays = 0;
    unsigned timerCalls = 0, disableCalls = 0, hostEnds = 0, sleeps = 0;
    uint32_t now = 1000;
    uint64_t timerUs = 0;
    bool timerArmed = false;
    bool usbConnected = false, neverAccept = false, immediateCompletion = false;
    unsigned sendCalls = 0, fifoCapacity = 129, outstanding = 0, drainPerPoll = 1;
    unsigned detachAtPoll = UINT32_MAX, sendMilliseconds = 0, lastSendExtraMs = 0;
    std::vector<Message> accepted;
    std::vector<std::string> actions;
} host;

const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *label) {
    assert(type == ESP_PARTITION_TYPE_APP && subtype == ESP_PARTITION_SUBTYPE_APP_TEST && label == nullptr);
    ++host.searches;
    return host.present ? &host.partition : nullptr;
}
int esp_partition_read(const esp_partition_t *part, size_t offset, void *data, size_t bytes) {
    assert(part == &host.partition && offset == 0 && bytes == sizeof(esp_image_header_t));
    ++host.reads;
    if (!host.readOk) return ESP_FAIL;
    std::memcpy(data, &host.header, bytes);
    return ESP_OK;
}
uint32_t millis() { return host.now; }
void delay(unsigned long milliseconds) {
    assert(milliseconds == 1);
    host.now += static_cast<uint32_t>(milliseconds);
    ++host.delays;
}
void stopAllModes() { host.actions.push_back("panic"); }
namespace cydmidiusb {
bool connected() { return host.usbConnected; }
bool send(uint8_t status, uint8_t note, uint8_t velocity) {
    ++host.sendCalls;
    assert((status == 0xB0 && note == 123) || (status == 0x80 && note < 128));
    assert(velocity == 0); // Never retry or replay a Note On while returning.
    if (!host.usbConnected || host.neverAccept || host.outstanding >= host.fifoCapacity) {
        host.actions.push_back("full");
        return false;
    }
    host.accepted.push_back({status, note, velocity});
    if (!host.immediateCompletion) ++host.outstanding;
    host.now += host.sendMilliseconds;
    if (host.accepted.size() == 129) host.now += host.lastSendExtraMs;
    host.actions.push_back("send");
    return true;
}
bool readyToStop() { return !host.neverReady && host.polls >= host.readyAfter && host.outstanding == 0; }
void poll() {
    ++host.polls;
    host.actions.push_back("drain");
    if (host.polls >= host.detachAtPoll) {
        host.usbConnected = false;
        host.outstanding = 0; // Driver detach discards that device's accepted queue.
        host.actions.push_back("detach");
    } else if (host.usbConnected) {
        host.outstanding -= std::min(host.outstanding, host.drainPerPoll);
    }
}
bool end() { ++host.hostEnds; host.actions.push_back("host end"); return host.hostEndOk; }
}
int esp_sleep_enable_timer_wakeup(uint64_t microseconds) {
    ++host.timerCalls;
    host.timerUs = microseconds;
    host.actions.push_back("timer");
    if (host.timerResult == ESP_OK) host.timerArmed = true;
    return host.timerResult;
}
int esp_sleep_disable_wakeup_source(int source) {
    assert(source == ESP_SLEEP_WAKEUP_TIMER);
    ++host.disableCalls;
    host.timerArmed = false;
    host.actions.push_back("cancel timer");
    return ESP_OK;
}
namespace BLEDevice {
void deinit(bool releaseMemory) { assert(releaseMemory); host.actions.push_back("BLE end"); }
}
void cydBoardEnd() { host.actions.push_back("board end"); }
void esp_deep_sleep_start() {
    assert(host.timerArmed && host.timerUs == 100000);
    ++host.sleeps;
    host.actions.push_back("sleep");
}

#define CYD_RETURN_HOST_TEST 1
#include "launcher_return.cpp"

unsigned groups = 0;
void pass(const char *name) { std::printf("PASS %u: %s\n", ++groups, name); }
void reset() { host = Host{}; }
void blocked() {
    assert(!cydReturnToLauncher());
    assert(host.actions.empty() && host.sleeps == 0 && host.timerCalls == 0 && host.hostEnds == 0);
}
void success(unsigned drains) {
    const uint32_t started = host.now;
    assert(cydReturnToLauncher());
    std::vector<std::string> expected = {"panic"};
    expected.insert(expected.end(), drains, "drain");
    expected.insert(expected.end(), {"timer", "host end", "BLE end", "board end", "sleep"});
    assert(host.actions == expected);
    assert(host.polls == drains && host.delays == drains && static_cast<uint32_t>(host.now - started) == drains);
    assert(host.timerCalls == 1 && host.timerUs == 100000 && host.disableCalls == 0 && host.sleeps == 1);
    assert(host.sendCalls == 0); // Return still works with no USB target.
}
void checkedPackets(size_t count) {
    assert(host.accepted.size() == count);
    for (size_t i = 0; i < count; ++i) {
        const auto message = host.accepted[i];
        assert(message.status == (i == 0 ? 0xB0 : 0x80));
        assert(message.note == (i == 0 ? 123 : i - 1));
        assert(message.velocity == 0);
    }
}
void finished() {
    assert(host.actions.front() == "panic" && host.outstanding == 0 && host.sleeps == 1);
    const auto timer = std::find(host.actions.begin(), host.actions.end(), "timer");
    const std::vector<std::string> suffix = {"timer", "host end", "BLE end", "board end", "sleep"};
    assert(std::vector<std::string>(timer, host.actions.end()) == suffix);
    assert(std::find(timer, host.actions.end(), "send") == host.actions.end());
}
int main() {
    reset(); host.present = false; blocked(); assert(host.reads == 0);
    pass("missing APP_TEST refuses return before changing app or USB state");
    reset(); host.readOk = false; blocked(); assert(host.reads == 1);
    pass("unreadable header refuses return without side effects");
    reset(); host.header.magic = 0; blocked();
    pass("bad image magic refuses return");
    reset(); host.header.chip_id = 0; blocked();
    reset(); host.header.chip_id = 8; blocked();
    pass("wrong chip including non-S3 refuses return");
    reset(); host.partition.address = 0x20000; blocked(); assert(host.reads == 0);
    reset(); host.partition.address = 0; blocked(); assert(host.reads == 0);
    pass("wrong Launcher address refuses return before reading image");
    reset(); host.partition.size = 0xFFFF; blocked(); assert(host.reads == 0);
    reset(); host.partition.size = 0; blocked(); assert(host.reads == 0);
    pass("undersized or empty APP_TEST slot refuses return");
    reset(); host.header.segment_count = 0; blocked();
    reset(); host.header.segment_count = 17; blocked();
    pass("zero or excessive image segments refuse return");
    for (const uint8_t segments : {uint8_t{1}, uint8_t{16}}) {
        reset(); host.header.segment_count = segments; host.partition.size = 0x10000;
        assert(cydLauncherAvailable()); assert(host.actions.empty());
    }
    pass("valid segment boundaries and minimum slot guard accepted without writes");
    reset(); success(3);
    pass("success orders panic drain timer USB BLE board shutdown and sleep");
    reset(); host.readyAfter = 0; success(0);
    pass("already-drained USB skips wait and follows same shutdown order");
    reset(); host.neverReady = true; const uint32_t start = host.now;
    assert(!cydReturnToLauncher());
    assert(host.polls == 500 && host.delays == 500 && static_cast<uint32_t>(host.now - start) == 500);
    assert(host.timerCalls == 0 && host.hostEnds == 0 && host.sleeps == 0);
    assert(host.actions.front() == "panic" && host.actions.back() == "drain");
    pass("USB drain timeout is bounded at500ms and prevents shutdown or sleep");
    reset(); host.neverReady = true; host.now = UINT32_MAX - 200; const uint32_t wrapStart = host.now;
    assert(!cydReturnToLauncher());
    assert(host.polls == 500 && static_cast<uint32_t>(host.now - wrapStart) == 500);
    assert(host.now < wrapStart && host.timerCalls == 0 && host.sleeps == 0);
    pass("drain timeout remains bounded across uint32 clock rollover");
    reset(); host.readyAfter = 500; success(500);
    reset(); host.readyAfter = 501;
    assert(!cydReturnToLauncher() && host.polls == 500 && host.timerCalls == 0 && host.sleeps == 0);
    pass("drain readiness at deadline succeeds while a later readiness is refused");
    reset(); host.timerResult = ESP_FAIL;
    assert(!cydReturnToLauncher());
    assert(host.timerCalls == 1 && host.hostEnds == 0 && host.disableCalls == 0 && host.sleeps == 0);
    assert(host.actions.back() == "timer");
    pass("timer failure prevents USB BLE board teardown and sleep");
    reset(); host.hostEndOk = false;
    assert(!cydReturnToLauncher());
    assert(host.hostEnds == 1 && host.disableCalls == 1 && !host.timerArmed && host.sleeps == 0);
    const std::vector<std::string> failedEnd = {"panic", "drain", "drain", "drain", "timer", "host end", "cancel timer"};
    assert(host.actions == failedEnd);
    pass("USB host teardown failure cancels timer and keeps BLE board and app awake");
    reset(); host.usbConnected = true;
    assert(cydReturnToLauncher()); checkedPackets(129); finished();
    assert(host.polls == 129 && host.delays == 129 && host.sendCalls == 129);
    pass("connected USB accepts CC123 and every channel-zero NoteOff then drains before shutdown");
    reset(); host.usbConnected = true; host.fifoCapacity = 2;
    assert(cydReturnToLauncher()); checkedPackets(129); finished();
    assert(host.sendCalls > 129 && host.polls == 129 && host.delays == 129);
    pass("full FIFO retries only rejected off packets until all129 are accepted once");
    reset(); host.usbConnected = true; host.neverAccept = true; host.readyAfter = 0;
    assert(!cydReturnToLauncher()); checkedPackets(0);
    assert(host.polls == 500 && host.sendCalls == 500 && host.timerCalls == 0 && host.sleeps == 0);
    pass("connected permanently-full FIFO blocks return even when accepted-byte drain reports empty");
    reset(); host.usbConnected = true; host.fifoCapacity = 1; host.drainPerPoll = 0;
    assert(!cydReturnToLauncher()); checkedPackets(1);
    assert(host.polls == 500 && host.timerCalls == 0 && host.hostEnds == 0 && host.sleeps == 0);
    pass("partial panic acceptance cannot masquerade as a successful silence sweep");
    reset(); host.usbConnected = true; host.neverAccept = true; host.detachAtPoll = 7;
    assert(cydReturnToLauncher()); checkedPackets(0); finished();
    assert(!host.usbConnected && host.polls == 7 && host.sendCalls == 7);
    pass("detach makes unsendable panic unreachable without blocking no-device return");
    reset(); host.usbConnected = true; host.fifoCapacity = 4; host.detachAtPoll = 3;
    assert(cydReturnToLauncher()); assert(!host.accepted.empty() && host.accepted.size() < 129);
    checkedPackets(host.accepted.size()); finished();
    const auto detach = std::find(host.actions.begin(), host.actions.end(), "detach");
    assert(std::find(detach, host.actions.end(), "send") == host.actions.end());
    pass("detach after partial acceptance discards pending bytes and never replays messages");
    reset(); host.usbConnected = true; host.sendMilliseconds = 3;
    assert(!cydReturnToLauncher()); checkedPackets(129);
    assert(host.now == 1500 && host.polls == 113 && host.outstanding == 16 && host.timerCalls == 0 && host.sleeps == 0);
    pass("panic queueing and final drain share one500ms deadline");
    reset(); host.usbConnected = true; host.sendMilliseconds = 5;
    assert(!cydReturnToLauncher()); checkedPackets(100);
    assert(host.now == 1500 && host.timerCalls == 0 && host.sleeps == 0);
    pass("slow successful sends cannot overrun the deadline to finish a partial sweep");
    reset(); host.usbConnected = true; host.immediateCompletion = true; host.readyAfter = 0; host.lastSendExtraMs = 501;
    assert(!cydReturnToLauncher()); checkedPackets(129);
    assert(host.now == 1501 && host.timerCalls == 0 && host.sleeps == 0);
    pass("last-send clock overrun refuses sleep even with all bytes already drained");
    reset(); host.usbConnected = true; host.neverAccept = true; host.now = UINT32_MAX - 200;
    const uint32_t panicWrap = host.now;
    assert(!cydReturnToLauncher()); checkedPackets(0);
    assert(static_cast<uint32_t>(host.now - panicWrap) == 500 && host.sendCalls == 500 && host.timerCalls == 0 && host.sleeps == 0);
    pass("checked panic retry deadline is also safe across clock rollover");
    std::printf("groups=%u\n", groups);
}

// Complete production wrappers with exact SDK callback declarations (generated
// from installed3.3.12 headers) and recording persistence stand-ins.
#include "sdk_abi.h"
#include <cassert>
#include <climits>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <type_traits>

#ifdef NDEBUG
#error Assertions must remain enabled
#endif

struct ble_hs_cfg ble_hs_cfg{};
unsigned realErases = 0, realInitializers = 0, oldReads = 0, oldWrites = 0, oldDeletes = 0;
const esp_partition_t *lastPartition = nullptr;
size_t lastOffset = 0, lastSize = 0;
esp_err_t delegateResult = 0x7654;
extern "C" esp_err_t __real_esp_partition_erase_range(const esp_partition_t *part, size_t offset, size_t size) {
    ++realErases; lastPartition = part; lastOffset = offset; lastSize = size;
    return delegateResult;
}
extern "C" void __real_ble_store_config_init(void) { ++realInitializers; }
int oldRead(int, const union ble_store_key *, union ble_store_value *) { ++oldReads; return 0; }
int oldWrite(int, const union ble_store_value *) { ++oldWrites; return 0; }
int oldDelete(int, const union ble_store_key *) { ++oldDeletes; return 0; }

#define CYD_SAFETY_HOST_TEST 1
#include "persistent_safety.cpp"

static_assert(std::is_same<decltype(&__wrap_esp_partition_erase_range), decltype(&esp_partition_erase_range)>::value,
              "Erase wrapper must retain the actual SDK declaration's argument/return types");
static_assert(std::is_same<decltype(&noBondRead), ble_store_read_fn *>::value, "Read callback ABI changed");
static_assert(std::is_same<decltype(&noBondWrite), ble_store_write_fn *>::value, "Write callback ABI changed");
static_assert(std::is_same<decltype(&noBondDelete), ble_store_delete_fn *>::value, "Delete callback ABI changed");

unsigned groups = 0;
void pass(const char *label) { std::printf("PASS %u: %s\n", ++groups, label); }
void delegate(const esp_partition_t *part, size_t offset, size_t size) {
    const unsigned before = realErases;
    assert(__wrap_esp_partition_erase_range(part, offset, size) == delegateResult);
    assert(realErases == before + 1 && lastPartition == part && lastOffset == offset && lastSize == size);
}
void callbacks(int type) {
    union ble_store_key key;
    union ble_store_value value;
    std::memset(&key, 0xA5, sizeof(key));
    std::memset(&value, 0x6C, sizeof(value));
    const auto oldKey = key;
    const auto oldValue = value;
    assert(ble_hs_cfg.store_read_cb(type, &key, &value) == BLE_HS_ENOENT);
    assert(ble_hs_cfg.store_write_cb(type, &value) == BLE_HS_ENOTSUP);
    assert(ble_hs_cfg.store_delete_cb(type, &key) == BLE_HS_ENOENT);
    assert(std::memcmp(&key, &oldKey, sizeof(key)) == 0);
    assert(std::memcmp(&value, &oldValue, sizeof(value)) == 0);
    assert(ble_hs_cfg.store_read_cb(type, nullptr, nullptr) == BLE_HS_ENOENT);
    assert(ble_hs_cfg.store_write_cb(type, nullptr) == BLE_HS_ENOTSUP);
    assert(ble_hs_cfg.store_delete_cb(type, nullptr) == BLE_HS_ENOENT);
}
int main() {
    for (unsigned type = 0; type < 256; ++type) {
        for (unsigned subtype = 0; subtype < 256; ++subtype) {
            esp_partition_t part{};
            part.type = static_cast<uint8_t>(type); part.subtype = static_cast<uint8_t>(subtype);
            const auto copy = part;
            const bool protectedData = type == ESP_PARTITION_TYPE_DATA &&
                (subtype == ESP_PARTITION_SUBTYPE_DATA_NVS || subtype == ESP_PARTITION_SUBTYPE_DATA_NVS_KEYS);
            const unsigned before = realErases;
            if (protectedData) {
                assert(__wrap_esp_partition_erase_range(&part, 0x1000, 0x2000) == ESP_ERR_NOT_ALLOWED);
                assert(realErases == before);
            } else delegate(&part, 0x1000, 0x2000);
            assert(std::memcmp(&part, &copy, sizeof(part)) == 0);
        }
    }
    pass("all256 partition types and subtypes protect only DATA NVS and NVS_KEYS");
    const size_t ranges[][2] = {{0,0}, {0,0x1000}, {1,7}, {SIZE_MAX,1}, {SIZE_MAX,SIZE_MAX}};
    for (uint8_t subtype : {uint8_t{ESP_PARTITION_SUBTYPE_DATA_NVS}, uint8_t{ESP_PARTITION_SUBTYPE_DATA_NVS_KEYS}}) {
        esp_partition_t part{}; part.type = ESP_PARTITION_TYPE_DATA; part.subtype = subtype;
        for (const auto &range : ranges) {
            const auto before = realErases;
            assert(__wrap_esp_partition_erase_range(&part, range[0], range[1]) == ESP_ERR_NOT_ALLOWED);
            assert(realErases == before);
        }
    }
    pass("NVS protection includes zero-length unaligned and overflowing ranges without delegation");
    esp_partition_t custom{}; custom.type = ESP_PARTITION_TYPE_DATA; custom.subtype = 0x40;
    for (const auto &range : ranges) delegate(&custom, range[0], range[1]);
    pass("custom owned data retains unchanged pointer offset and size delegation");
    for (const auto &range : ranges) delegate(nullptr, range[0], range[1]);
    pass("null partition arguments retain native validation and unchanged range arguments");
    for (const auto result : {esp_err_t{0}, esp_err_t{-1}, esp_err_t{0x102}, esp_err_t{0x10D}}) {
        delegateResult = result; delegate(&custom, 11, 33);
    }
    pass("native erase success and failure codes are preserved verbatim");

    ble_hs_cfg.before = 0x12345678; ble_hs_cfg.after = 0x87654321;
    std::memset(ble_hs_cfg.other, 0x7B, sizeof(ble_hs_cfg.other));
    ble_hs_cfg.store_read_cb = oldRead; ble_hs_cfg.store_write_cb = oldWrite; ble_hs_cfg.store_delete_cb = oldDelete;
    __wrap_ble_store_config_init();
    assert(ble_hs_cfg.store_read_cb == noBondRead && ble_hs_cfg.store_write_cb == noBondWrite && ble_hs_cfg.store_delete_cb == noBondDelete);
    assert(realInitializers == 0 && oldReads == 0 && oldWrites == 0 && oldDeletes == 0);
    assert(ble_hs_cfg.before == 0x12345678 && ble_hs_cfg.after == 0x87654321);
    for (const auto byte : ble_hs_cfg.other) assert(byte == 0x7B);
    pass("store initialization installs all callbacks without real initialization or unrelated config changes");
    for (int type = 0; type < 256; ++type) callbacks(type);
    callbacks(-1); callbacks(INT_MIN); callbacks(INT_MAX);
    assert(realInitializers == 0 && oldReads == 0 && oldWrites == 0 && oldDeletes == 0);
    pass("all object types refuse persistence and leave key and output value bytes untouched including nulls");
    const auto read = ble_hs_cfg.store_read_cb;
    const auto write = ble_hs_cfg.store_write_cb;
    const auto remove = ble_hs_cfg.store_delete_cb;
    __wrap_ble_store_config_init();
    assert(ble_hs_cfg.store_read_cb == read && ble_hs_cfg.store_write_cb == write && ble_hs_cfg.store_delete_cb == remove);
    assert(realInitializers == 0);
    pass("repeated initialization remains session-only without loading or mutating shared bonds");
    std::printf("groups=%u\n", groups);
}

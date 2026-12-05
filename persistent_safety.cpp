// SPDX-License-Identifier: MIT
// App-only safeguards for coexistence with Launcher and other firmwares.
// Link with --wrap=esp_partition_erase_range and --wrap=ble_store_config_init.
#if defined(CYD_FREENOVE) || defined(CYD_SAFETY_HOST_TEST)
#if !defined(CYD_SAFETY_HOST_TEST)
#include <esp_partition.h>
#include <host/ble_hs.h>
#endif

extern "C" esp_err_t __real_esp_partition_erase_range(const esp_partition_t *partition,
                                                    size_t offset, size_t size);

extern "C" esp_err_t __wrap_esp_partition_erase_range(const esp_partition_t *partition,
                                                    size_t offset, size_t size) {
    // Arduino's startup recovery must not erase another app's NVS or keys.
    if (partition && partition->type == ESP_PARTITION_TYPE_DATA &&
        (partition->subtype == ESP_PARTITION_SUBTYPE_DATA_NVS ||
         partition->subtype == ESP_PARTITION_SUBTYPE_DATA_NVS_KEYS))
        return ESP_ERR_NOT_ALLOWED;
    return __real_esp_partition_erase_range(partition, offset, size);
}

namespace {
int noBondRead(int, const union ble_store_key *, union ble_store_value *) {
    return BLE_HS_ENOENT;
}
int noBondWrite(int, const union ble_store_value *) {
    return BLE_HS_ENOTSUP;
}
int noBondDelete(int, const union ble_store_key *) {
    return BLE_HS_ENOENT;
}
} // namespace

extern "C" void __wrap_ble_store_config_init(void) {
    // Install before the host starts. Do not initialize/load the SDK's shared
    // nimble_bond store; this app uses nonbonded, unencrypted MIDI sessions.
    ble_hs_cfg.store_read_cb = noBondRead;
    ble_hs_cfg.store_write_cb = noBondWrite;
    ble_hs_cfg.store_delete_cb = noBondDelete;
}
#endif // CYD_FREENOVE || CYD_SAFETY_HOST_TEST

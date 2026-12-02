// SPDX-License-Identifier: MIT
#include "EspApplicationStore.h"
#include "esp_system.h"
#if defined(ARDUINO)
#include <Preferences.h>
#else
#include "nvs.h"
#include "nvs_flash.h"
#endif

namespace MotorControlCANExample {
namespace {
const char* const STORE_NAMESPACE = "mcc_app";
const char* const SLOT_KEYS[] = {"axis_a", "axis_b"};
}
bool EspApplicationStore::initialize() noexcept {
#if defined(ARDUINO)
    initialized_ = true; // The Arduino core initializes the default partition.
#else
    initialized_ = nvs_flash_init() == ESP_OK;
#endif
    return initialized_;
}
AxisSettingsStorage EspApplicationStore::settings() noexcept {
    AxisSettingsStorage hooks;
    hooks.context = this;
    hooks.read = read;
    hooks.write = write;
    return hooks;
}
ApplicationEventStore EspApplicationStore::events() noexcept {
    ApplicationEventStore hooks;
    hooks.context = this;
    hooks.write = writeEvents;
    return hooks;
}
RecordStoreStatus EspApplicationStore::read(void* p, uint8_t slot, uint8_t* data, size_t capacity, size_t& size) {
    auto& self = *static_cast<EspApplicationStore*>(p);
    if (!self.initialized_ || slot >= 2 || !data || !capacity) return RecordStoreStatus::FAILED;
#if defined(ARDUINO)
    Preferences preferences;
    if (!preferences.begin(STORE_NAMESPACE, true)) return RecordStoreStatus::NOT_FOUND;
    if (!preferences.isKey(SLOT_KEYS[slot])) { preferences.end(); return RecordStoreStatus::NOT_FOUND; }
    const size_t length = preferences.getBytesLength(SLOT_KEYS[slot]);
    if (length > capacity) { preferences.end(); return RecordStoreStatus::TOO_LARGE; }
    const size_t read = length ? preferences.getBytes(SLOT_KEYS[slot], data, length) : 0;
    preferences.end();
    if (!read || read != length) return RecordStoreStatus::FAILED;
#else
    nvs_handle_t handle;
    esp_err_t error = nvs_open(STORE_NAMESPACE, NVS_READONLY, &handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) return RecordStoreStatus::NOT_FOUND;
    if (error != ESP_OK) return RecordStoreStatus::FAILED;
    size_t length = capacity;
    error = nvs_get_blob(handle, SLOT_KEYS[slot], data, &length);
    nvs_close(handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) return RecordStoreStatus::NOT_FOUND;
    if (error == ESP_ERR_NVS_INVALID_LENGTH) return RecordStoreStatus::TOO_LARGE;
    if (error != ESP_OK || !length) return RecordStoreStatus::FAILED;
#endif
    size = length;
    return RecordStoreStatus::OK;
}
bool EspApplicationStore::writeBlob(const char* key, const uint8_t* data, size_t size) {
    if (!initialized_ || !data || !size) return false;
#if defined(ARDUINO)
    Preferences preferences;
    if (!preferences.begin(STORE_NAMESPACE, false)) return false;
    const bool ok = preferences.putBytes(key, data, size) == size;
    preferences.end();
    return ok;
#else
    nvs_handle_t handle;
    if (nvs_open(STORE_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t error = nvs_set_blob(handle, key, data, size);
    if (error == ESP_OK) error = nvs_commit(handle);
    nvs_close(handle);
    return error == ESP_OK;
#endif
}
RecordStoreStatus EspApplicationStore::write(void* p, uint8_t slot, const uint8_t* data, size_t size) {
    return slot < 2 && static_cast<EspApplicationStore*>(p)->writeBlob(SLOT_KEYS[slot], data, size)
        ? RecordStoreStatus::OK : RecordStoreStatus::FAILED;
}
bool EspApplicationStore::writeEvents(void* p, const uint8_t* data, size_t size) {
    return static_cast<EspApplicationStore*>(p)->writeBlob("events", data, size);
}
void EspApplicationStore::recordReset(ApplicationEventLog& log, uint64_t nowUs) noexcept {
    const auto raw = esp_reset_reason();
    McuResetReason reason = McuResetReason::OTHER;
    switch (raw) {
    case ESP_RST_UNKNOWN: reason = McuResetReason::UNKNOWN; break;
    case ESP_RST_POWERON: reason = McuResetReason::POWER_ON; break;
    case ESP_RST_BROWNOUT: reason = McuResetReason::BROWNOUT; break;
    case ESP_RST_PANIC: reason = McuResetReason::PANIC; break;
    case ESP_RST_TASK_WDT: reason = McuResetReason::TASK_WATCHDOG; break;
    case ESP_RST_INT_WDT: reason = McuResetReason::INTERRUPT_WATCHDOG; break;
    case ESP_RST_WDT: reason = McuResetReason::OTHER_WATCHDOG; break;
    case ESP_RST_SW: reason = McuResetReason::SOFTWARE; break;
    default: break;
    }
    log.recordReset(reason, uint32_t(raw), nowUs);
}
} // namespace MotorControlCANExample

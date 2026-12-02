// SPDX-License-Identifier: MIT
#include "AxisSettingsStore.h"
#include <MotorControlCAN/profiles/lichuan_c/Records.h>
#include <cstring>
#include <type_traits>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
constexpr uint32_t MAGIC = 0x3153434d; // MCS1, little endian.
constexpr uint32_t PAYLOAD_SIZE = 552;
constexpr size_t HEADER_SIZE = 16, CRC_AT = AXIS_SETTINGS_RECORD_SIZE - 4;
static_assert(HEADER_SIZE + PAYLOAD_SIZE <= CRC_AT, "Settings payload fits record");

// Serialize values explicitly, including signed values as two's complement little endian.
// No native struct padding, endianness, enum layout or bool representation is persisted.
struct Writer {
    uint8_t* cursor;
    explicit Writer(uint8_t* bytes) : cursor(bytes) {}
    void word(uint32_t value, size_t width) {
        for (size_t i = 0; i < width; ++i) {
            *cursor++ = uint8_t(value);
            value >>= 8;
        }
    }
    template <typename T> void field(const T& value) { word(static_cast<uint32_t>(value), sizeof(T)); }
    void field(const bool& value) { word(value ? 1u : 0u, 1); }
    void field(const char& value) { word(static_cast<uint8_t>(value), 1); }
};
struct Reader {
    const uint8_t* cursor;
    bool valid = true;
    explicit Reader(const uint8_t* bytes) : cursor(bytes) {}
    uint32_t word(size_t width) {
        uint32_t value = 0;
        for (size_t i = 0; i < width; ++i)
            value |= uint32_t(*cursor++) << (8 * i);
        return value;
    }
    template <typename T> void field(T& value) {
        uint32_t raw = word(sizeof(T));
        if (std::is_signed<T>::value) {
            const uint64_t modulus = uint64_t(1) << (8 * sizeof(T));
            const int64_t signedValue = raw >= modulus / 2 ? int64_t(raw) - int64_t(modulus) : raw;
            value = static_cast<T>(signedValue);
        } else {
            value = static_cast<T>(raw);
        }
    }
    void field(bool& value) {
        const uint32_t raw = word(1);
        valid = valid && raw <= 1;
        value = raw != 0;
    }
    void field(char& value) {
        const uint32_t raw = word(1);
        valid = valid && raw <= 127;
        value = static_cast<char>(raw <= 127 ? raw : 0);
    }
};
template <typename Codec, typename Scale> void transferScale(Codec& c, Scale& s) {
    c.field(s.numerator);
    c.field(s.denominator);
    c.field(s.source);
}
template <typename Codec, typename Settings> void transferAxis(Codec& c, Settings& a) {
    for (auto& ch : a.name) c.field(ch);
    c.field(a.nodeId);
    c.field(a.profile);
    c.field(a.required);
    transferScale(c, a.units.commandStepsPerMotorTurn);
    transferScale(c, a.units.motorTurnsPerLoadTurn);
    transferScale(c, a.units.fullStepsPerMotorTurn);
    transferScale(c, a.units.millimetresPerLoadTurn);
    transferScale(c, a.units.encoder.countsPerUnit);
    c.field(a.units.encoder.basis);
    c.field(a.units.encoder.sourceId);
    c.field(a.units.encoder.polarity);
    c.field(a.units.commandPolarity);
    c.field(a.minimumSteps);
    c.field(a.maximumSteps);
    c.field(a.maximumRpm);
    c.field(a.expectedIdentity.deviceType);
    c.field(a.expectedIdentity.hardwareVersion);
    c.field(a.expectedIdentity.softwareVersion);
    c.field(a.expectedIdentity.vendorId);
    c.field(a.expectedIdentity.productCode);
    c.field(a.expectedIdentity.revision);
    c.field(a.expectedIdentity.modelCode);
    c.field(a.expectedIdentity.firmwareCode);
    c.field(a.mode);
    c.field(a.accelerationMs);
    c.field(a.decelerationMs);
    c.field(a.heartbeat);
    for (auto& function : a.inputFunctions) c.field(function);
    c.field(a.inputPolarity);
    for (auto& p : a.rpdo) {
        c.field(p.countRaw);
        for (auto& word : p.words) c.field(word);
    }
    for (auto& p : a.tpdo) {
        c.field(p.countRaw);
        for (auto& word : p.words) c.field(word);
    }
    c.field(a.expectMode);
    c.field(a.expectRamps);
    c.field(a.expectInputs);
    c.field(a.expectHeartbeat);
    c.field(a.expectRpdoMask);
    c.field(a.expectTpdoMask);
}
uint32_t checksum(const uint8_t* bytes) {
    return L::crc32Ieee(0, reinterpret_cast<const char*>(bytes), CRC_AT);
}
bool uniform(const uint8_t* bytes, size_t size, uint8_t value) {
    for (size_t i = 0; i < size; ++i)
        if (bytes[i] != value)
            return false;
    return true;
}
bool validName(const char (&name)[16]) {
    if (!name[0])
        return false;
    bool ended = false;
    for (char ch : name) {
        if (!ch) {
            ended = true;
            continue;
        }
        if (ended || !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                       (ch >= '0' && ch <= '9') || ch == '_' || ch == '-'))
            return false;
    }
    return ended;
}
} // namespace

AxisSettingsTable defaultAxisSettings() noexcept {
    AxisSettingsTable table;
    for (unsigned i = 0; i < AXIS_SETTINGS_CAPACITY; ++i) {
        AxisSettings& a = table.axes[i];
        std::memcpy(a.name, "axis1", 6);
        a.name[4] = char('1' + i);
        a.nodeId = uint8_t(i + 1);
        a.expectedIdentity = L::measuredIdentity();
        // Cold recipe: 2026-11-02 final-node1/final-node2 readbacks match EDS mode and ramps.
        // 2026-11-16 campaign found producer heartbeat 0 on both specimens.
        a.expectMode = a.expectRamps = a.expectHeartbeat = a.expectInputs = true;
        a.mode = 0;
        a.accelerationMs = a.decelerationMs = 100;
        a.heartbeat = 0;
        // 2026-12-01 prompt 77, both restored baseline DI configurations.
        a.inputFunctions[0] = 1;
        a.inputFunctions[1] = 2;
        a.inputFunctions[2] = 3;
        // Both specimens: 2026-11-16-p51-final-communication, all eight raw maps.
        // These differ from the EDS defaults and establish expected register contents only.
        a.expectRpdoMask = a.expectTpdoMask = 0x0f;
        a.rpdo[0].countRaw = 4;
        a.rpdo[0].words[0] = 0x60400010;
        a.rpdo[0].words[1] = 0x60600008;
        a.rpdo[0].words[2] = 0x60980008;
        a.rpdo[0].words[3] = 0x607a0020;
        a.tpdo[0].countRaw = 3;
        a.tpdo[0].words[0] = 0x60410010;
        a.tpdo[0].words[1] = 0x60610008;
        a.tpdo[0].words[2] = 0x60640020;
    }
    return table;
}
bool validAxisSettings(const AxisSettingsTable& table) noexcept {
    for (unsigned i = 0; i < AXIS_SETTINGS_CAPACITY; ++i) {
        const AxisSettings& a = table.axes[i];
        if (!validName(a.name) || !a.nodeId || a.nodeId > 127 ||
            a.profile != M::DriveProfile::LICHUAN_C || !M::validateUnitConfig(a.units) ||
            a.minimumSteps > a.maximumSteps || !a.maximumRpm ||
            !a.expectedIdentity.deviceType || !a.expectedIdentity.vendorId ||
            (a.expectRpdoMask & 0xf0) || (a.expectTpdoMask & 0xf0))
            return false;
        for (unsigned j = 0; j < i; ++j)
            if (a.nodeId == table.axes[j].nodeId || !std::strcmp(a.name, table.axes[j].name))
                return false;
    }
    return true;
}
bool encodeAxisSettings(const AxisSettingsTable& table, uint32_t generation,
                        uint8_t (&bytes)[AXIS_SETTINGS_RECORD_SIZE]) noexcept {
    if (!generation || !validAxisSettings(table)) return false;
    std::memset(bytes, 0, sizeof bytes);
    Writer c(bytes);
    c.field(MAGIC);
    c.field(AXIS_SETTINGS_RECORD_VERSION);
    c.field(AXIS_SETTINGS_SCHEMA_VERSION);
    c.field(generation);
    c.field(PAYLOAD_SIZE);
    for (const AxisSettings& a : table.axes) transferAxis(c, a);
    // The fixed schema includes a zero reserved tail; the CRC covers every preceding byte.
    Writer crc(bytes + CRC_AT);
    crc.field(checksum(bytes));
    return true;
}
AxisSettingsRecordStatus decodeAxisSettings(const uint8_t* bytes, size_t size,
                                            AxisSettingsTable& table, uint32_t& generation) noexcept {
    using Result = AxisSettingsRecordStatus;
    if (!bytes || size != AXIS_SETTINGS_RECORD_SIZE) return Result::INVALID_SIZE;
    if (uniform(bytes, size, 0) || uniform(bytes, size, 0xff)) return Result::MISSING;
    Reader c(bytes);
    if (c.word(4) != MAGIC) return Result::INVALID_MAGIC;
    if (c.word(2) != AXIS_SETTINGS_RECORD_VERSION || c.word(2) != AXIS_SETTINGS_SCHEMA_VERSION)
        return Result::INVALID_VERSION;
    const uint32_t serial = c.word(4), payload = c.word(4);
    Reader crc(bytes + CRC_AT);
    if (crc.word(4) != checksum(bytes)) return Result::INVALID_CHECKSUM;
    if (!serial || payload != PAYLOAD_SIZE || !uniform(bytes + HEADER_SIZE + PAYLOAD_SIZE,
                                                         CRC_AT - HEADER_SIZE - PAYLOAD_SIZE, 0))
        return Result::INVALID_TABLE;
    AxisSettingsTable candidate;
    for (AxisSettings& a : candidate.axes) transferAxis(c, a);
    if (!c.valid || c.cursor != bytes + HEADER_SIZE + PAYLOAD_SIZE || !validAxisSettings(candidate))
        return Result::INVALID_TABLE;
    table = candidate;
    generation = serial;
    return Result::OK;
}
const char* axisSettingsRecordStatusName(AxisSettingsRecordStatus status) noexcept {
    switch (status) {
    case AxisSettingsRecordStatus::OK: return "ok";
    case AxisSettingsRecordStatus::MISSING: return "missing";
    case AxisSettingsRecordStatus::INVALID_SIZE: return "invalid_size";
    case AxisSettingsRecordStatus::INVALID_MAGIC: return "invalid_magic";
    case AxisSettingsRecordStatus::INVALID_VERSION: return "invalid_version";
    case AxisSettingsRecordStatus::INVALID_CHECKSUM: return "invalid_checksum";
    case AxisSettingsRecordStatus::INVALID_TABLE: return "invalid_table";
    case AxisSettingsRecordStatus::FAILED: return "failed";
    }
    return "unknown";
}
const char* axisSettingsSaveStatusName(AxisSettingsSaveStatus status) noexcept {
    switch (status) {
    case AxisSettingsSaveStatus::OK: return "ok";
    case AxisSettingsSaveStatus::REFUSED: return "refused";
    case AxisSettingsSaveStatus::INVALID_TABLE: return "invalid_table";
    case AxisSettingsSaveStatus::FAILED: return "failed";
    case AxisSettingsSaveStatus::EXHAUSTED: return "exhausted";
    }
    return "unknown";
}
AxisSettingsRecordStatus AxisSettingsStore::readSlot(uint8_t slot, AxisSettingsTable& output,
                                                    uint32_t& generation) noexcept {
    using Result = AxisSettingsRecordStatus;
    if (!storage_.read) return Result::FAILED;
    size_t size = 0;
    switch (storage_.read(storage_.context, slot, bytes_, sizeof bytes_, size)) {
    case RecordStoreStatus::OK: return decodeAxisSettings(bytes_, size, output, generation);
    case RecordStoreStatus::NOT_FOUND: return Result::MISSING;
    case RecordStoreStatus::TOO_LARGE: return Result::INVALID_SIZE;
    case RecordStoreStatus::FAILED: return Result::FAILED;
    }
    return Result::FAILED;
}
AxisSettingsLoadReport AxisSettingsStore::scan() noexcept {
    AxisSettingsLoadReport report;
    for (uint8_t slot = 0; slot < 2; ++slot) {
        uint32_t generation = 0;
        report.slotStatus[slot] = readSlot(slot, scratch_, generation);
        if (report.slotStatus[slot] != AxisSettingsRecordStatus::OK) continue;
        if (generation > report.generation) {
            selected_ = scratch_;
            report.selectedSlot = int8_t(slot);
            report.generation = generation;
        } else if (generation == report.generation) {
            report.ambiguous = true;
            report.selectedSlot = -1;
            report.generation = 0;
        }
    }
    if (report.selectedSlot < 0) selected_ = defaultAxisSettings();
    return report;
}
AxisSettingsLoadReport AxisSettingsStore::load(AxisSettingsTable& output) noexcept {
    const AxisSettingsLoadReport report = scan();
    output = selected_;
    return report;
}
AxisSettingsSaveStatus AxisSettingsStore::save(const AxisSettingsTable& table, bool allReleased,
                                             bool syncRunning) noexcept {
    using Result = AxisSettingsSaveStatus;
    if (!allReleased || syncRunning) return Result::REFUSED;
    if (!validAxisSettings(table)) return Result::INVALID_TABLE;
    if (!storage_.write) return Result::FAILED;
    const AxisSettingsLoadReport current = scan();
    // A read error can hide a newer record; do not overwrite an unknown slot in that case.
    if (current.ambiguous || current.slotStatus[0] == AxisSettingsRecordStatus::FAILED ||
        current.slotStatus[1] == AxisSettingsRecordStatus::FAILED) return Result::FAILED;
    if (current.generation == UINT32_MAX) return Result::EXHAUSTED;
    const uint8_t slot = current.selectedSlot == 0 ? 1 : 0;
    const uint32_t generation = current.generation + 1;
    if (!encodeAxisSettings(table, generation, bytes_)) return Result::INVALID_TABLE;
    const uint32_t expectedCrc = checksum(bytes_);
    if (storage_.write(storage_.context, slot, bytes_, sizeof bytes_) != RecordStoreStatus::OK)
        return Result::FAILED;
    uint32_t found = 0;
    if (readSlot(slot, scratch_, found) != AxisSettingsRecordStatus::OK || found != generation ||
        checksum(bytes_) != expectedCrc) return Result::FAILED;
    return Result::OK;
}
} // namespace MotorControlCANExample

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
constexpr uint32_t LEGACY_PAYLOAD = 552;
constexpr size_t LEGACY_SIZE = 640;
constexpr uint32_t BASE_PAYLOAD = LEGACY_PAYLOAD + 20;
// Schema 3 appends each motion lane's PDO policies and ranges (transferRanges) after the compact
// declarations, inside the reserved tail, so the record size does not change.
constexpr uint32_t RANGE_PAYLOAD = 22 * AXIS_SETTINGS_CAPACITY;
constexpr uint32_t PAYLOAD_SIZE = BASE_PAYLOAD + 36 * EXTRA_NODE_SETTINGS + RANGE_PAYLOAD;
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
    void field(const ExpectPolicy& value) { word(static_cast<uint8_t>(value), 1); }
};
struct Reader {
    const uint8_t* cursor;
    bool valid = true;
    bool legacyPolicies = false; ///< Schemas 1 and 2 stored each comparison as a bool.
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
    void field(ExpectPolicy& value) {
        const uint32_t raw = word(1);
        if (legacyPolicies) {
            // An enabled schema 1/2 comparison blocked motion on any difference: EXACT.
            valid = valid && raw <= 1;
            value = raw == 1 ? ExpectPolicy::EXACT : ExpectPolicy::OFF;
            return;
        }
        valid = valid && raw <= uint32_t(ExpectPolicy::RANGE);
        value = raw <= uint32_t(ExpectPolicy::RANGE) ? ExpectPolicy(raw) : ExpectPolicy::OFF;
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
template <typename Codec, typename Settings> void transferRanges(Codec& c, Settings& a) {
    c.field(a.expectRpdo);
    c.field(a.expectTpdo);
    c.field(a.accelerationMinMs);
    c.field(a.accelerationMaxMs);
    c.field(a.decelerationMinMs);
    c.field(a.decelerationMaxMs);
    c.field(a.heartbeatMin);
    c.field(a.heartbeatMax);
}
template <typename Codec, typename Node> void transferPolicy(Codec& c, Node& row) {
    c.field(row.role);
    c.field(row.enabled);
    c.field(row.periodMs);
    c.field(row.staleMs);
}
template <typename Codec, typename Node> void transferNode(Codec& c, Node& row) {
    c.field(row.nodeId);
    c.field(row.profile);
    transferPolicy(c, row);
    auto& id = row.expectedIdentity;
    c.field(id.deviceType);
    c.field(id.hardwareVersion);
    c.field(id.softwareVersion);
    c.field(id.vendorId);
    c.field(id.productCode);
    c.field(id.revision);
    c.field(id.modelCode);
    c.field(id.firmwareCode);
}
uint32_t checksum(const uint8_t* bytes, size_t count = CRC_AT) {
    return L::crc32Ieee(0, reinterpret_cast<const char*>(bytes), count);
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
bool validNode(const RuntimeNodeEntry& n) {
    return n.nodeId <= 127 && n.profile == M::DriveProfile::LICHUAN_C && n.role <= NodeRole::MONITOR_ONLY &&
        n.periodMs && n.staleMs && (!n.nodeId || (n.expectedIdentity.deviceType && n.expectedIdentity.vendorId));
}
// A range is meaningful for the numeric ramp times and heartbeat word only; mode, DI words and PDO
// map words are codes, where only equality means anything.
bool validExpectations(const AxisSettings& a) {
    const ExpectPolicy last = ExpectPolicy::RANGE;
    return a.expectRamps <= last && a.expectHeartbeat <= last && a.expectMode < last && a.expectInputs < last &&
        a.expectRpdo < last && a.expectTpdo < last && !(a.expectRpdoMask & 0xf0) && !(a.expectTpdoMask & 0xf0) &&
        a.accelerationMinMs <= a.accelerationMaxMs && a.decelerationMinMs <= a.decelerationMaxMs &&
        a.heartbeatMin <= a.heartbeatMax;
}
bool validRecipe(const AxisSettings& a) {
    return validNode(a) && (!a.nodeId || (validName(a.name) && M::validateUnitConfig(a.units) &&
        a.minimumSteps <= a.maximumSteps && a.maximumRpm && validExpectations(a)));
}
bool uniqueNode(uint8_t (&seen)[16], uint8_t node) {
    if (!node) return true;
    const uint8_t bit = uint8_t(1u << (node % 8));
    if (seen[node / 8] & bit) return false;
    seen[node / 8] |= bit;
    return true;
}
void defaults(AxisSettingsTable& table) {
    for (auto& row : table.extra) row = RuntimeNodeEntry();
    for (unsigned i = 0; i < AXIS_SETTINGS_CAPACITY; ++i) {
        AxisSettings& a = table.axes[i];
        a = AxisSettings();
        if (i >= RuntimeNodeTable::CAPACITY) continue;
        std::memcpy(a.name, "axis1", 6);
        a.name[4] = char('1' + i);
        a.nodeId = uint8_t(i + 1);
        a.expectedIdentity = L::measuredIdentity();
        // Test-bench recipe: the reference values below are reported, never enforced. The bench
        // drives' mode, ramps and heartbeat change between runs (2026-12-14: 6083/6084 500, 1017
        // 1000), so an exact expectation would only block motion. A fixed machine sets EXACT or
        // RANGE for its commissioned values. The product identity is still compared exactly.
        // Reference values: 2026-11-02 final-node1/final-node2 readbacks match EDS mode and ramps;
        // the 2026-11-16 campaign found producer heartbeat 0 on both specimens.
        a.expectMode = a.expectRamps = a.expectHeartbeat = a.expectInputs = ExpectPolicy::REPORT;
        a.expectRpdo = a.expectTpdo = ExpectPolicy::REPORT;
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
}
} // namespace

const char* expectPolicyName(ExpectPolicy policy) noexcept {
    switch (policy) {
    case ExpectPolicy::OFF: return "off";
    case ExpectPolicy::REPORT: return "report";
    case ExpectPolicy::EXACT: return "exact";
    case ExpectPolicy::RANGE: return "range";
    }
    return "unknown";
}
bool parseExpectPolicy(const char* text, ExpectPolicy& policy) noexcept {
    for (uint8_t i = 0; text && i <= uint8_t(ExpectPolicy::RANGE); ++i) {
        if (!std::strcmp(text, expectPolicyName(ExpectPolicy(i)))) {
            policy = ExpectPolicy(i);
            return true;
        }
    }
    return false;
}
AxisSettingsTable defaultAxisSettings() noexcept {
    AxisSettingsTable table;
    defaults(table);
    return table;
}
bool axisSettingsNode(const AxisSettingsTable& table, unsigned slot, RuntimeNodeEntry& out) noexcept {
    if (slot >= RuntimeNodeTable::CAPACITY) return false;
    out = slot < AXIS_SETTINGS_CAPACITY ? static_cast<const RuntimeNodeEntry&>(table.axes[slot]) :
        table.extra[slot - AXIS_SETTINGS_CAPACITY];
    out.generation = 0;
    return true;
}
bool setAxisSettingsNode(AxisSettingsTable& table, unsigned slot, const RuntimeNodeEntry& row) noexcept {
    if (slot >= RuntimeNodeTable::CAPACITY || !validNode(row)) return false;
    RuntimeNodeEntry next = row.nodeId ? row : RuntimeNodeEntry();
    next.generation = 0;
    if (slot >= AXIS_SETTINGS_CAPACITY) {
        table.extra[slot - AXIS_SETTINGS_CAPACITY] = next;
        return true;
    }
    AxisSettings& a = table.axes[slot];
    const auto& id = a.expectedIdentity;
    const auto& changed = next.expectedIdentity;
    if (!next.nodeId || a.nodeId != next.nodeId || id.deviceType != changed.deviceType ||
        id.vendorId != changed.vendorId || id.productCode != changed.productCode || id.modelCode != changed.modelCode) {
        a = AxisSettings();
        if (next.nodeId) {
            std::memcpy(a.name, "axis1", 6);
            a.name[4] = char('1' + slot);
        }
    }
    static_cast<RuntimeNodeEntry&>(a) = next;
    return true;
}
bool validAxisSettings(const AxisSettingsTable& table) noexcept {
    uint8_t seen[16] = {};
    for (unsigned i = 0; i < AXIS_SETTINGS_CAPACITY; ++i) {
        const AxisSettings& a = table.axes[i];
        if (!validRecipe(a) || !uniqueNode(seen, a.nodeId) || (i >= RuntimeNodeTable::CAPACITY && a.nodeId))
            return false;
        if (i && a.nodeId && table.axes[0].nodeId && !std::strcmp(a.name, table.axes[0].name)) return false;
    }
    for (const auto& n : table.extra) if (!validNode(n) || !uniqueNode(seen, n.nodeId)) return false;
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
    for (const AxisSettings& a : table.axes) transferPolicy(c, a);
    for (const auto& row : table.extra) transferNode(c, row);
    for (const AxisSettings& a : table.axes) transferRanges(c, a);
    // The fixed schema includes a zero reserved tail; the CRC covers every preceding byte.
    Writer crc(bytes + CRC_AT);
    crc.field(checksum(bytes));
    return true;
}
namespace {
// The first pass validates the entire record with one rich row's scratch. Only a second,
// infallible pass publishes fields. Storage on the worker stack is independent of capacity.
bool readPayload(const uint8_t* payload, unsigned schema, unsigned extras, AxisSettingsTable* output) {
    Reader recipe(payload), policy(payload + LEGACY_PAYLOAD), nodes(payload + BASE_PAYLOAD),
        ranges(payload + BASE_PAYLOAD + 36 * extras);
    recipe.legacyPolicies = schema < 3;
    const bool legacy = schema == 1;
    uint8_t seen[16] = {};
    char firstName[16] = {};
    for (unsigned lane = 0; lane < AXIS_SETTINGS_CAPACITY; ++lane) {
        AxisSettings row;
        transferAxis(recipe, row);
        if (!legacy) transferPolicy(policy, row);
        if (schema >= 3) {
            transferRanges(ranges, row);
        } else {
            // Schemas 1 and 2 compared every selected map exactly and had no ranges.
            row.expectRpdo = row.expectRpdoMask ? ExpectPolicy::EXACT : ExpectPolicy::OFF;
            row.expectTpdo = row.expectTpdoMask ? ExpectPolicy::EXACT : ExpectPolicy::OFF;
        }
        if (!recipe.valid || !policy.valid || !ranges.valid || !validRecipe(row) || (legacy && !row.nodeId) ||
            (row.nodeId && lane >= RuntimeNodeTable::CAPACITY) || !uniqueNode(seen, row.nodeId))
            return false;
        if (row.nodeId) {
            if (!lane) std::memcpy(firstName, row.name, sizeof firstName);
            else if (!std::strcmp(firstName, row.name)) return false;
        }
        if (output) output->axes[lane] = row;
    }
    for (unsigned i = 0; i < EXTRA_NODE_SETTINGS; ++i) {
        RuntimeNodeEntry row;
        if (i < extras) transferNode(nodes, row);
        if (!nodes.valid || !validNode(row) || !uniqueNode(seen, row.nodeId)) return false;
        if (output) output->extra[i] = row;
    }
    return true;
}
bool overlaps(const void* a, size_t aSize, const void* b, size_t bSize) {
    const uintptr_t x = reinterpret_cast<uintptr_t>(a), y = reinterpret_cast<uintptr_t>(b);
    return x <= y ? y - x < aSize : x - y < bSize;
}
}
AxisSettingsRecordStatus decodeAxisSettings(const uint8_t* bytes, size_t size,
                                            AxisSettingsTable& table, uint32_t& generation) noexcept {
    using Result = AxisSettingsRecordStatus;
    if (!bytes || size < LEGACY_SIZE || size > AXIS_SETTINGS_RECORD_SIZE || (size - LEGACY_SIZE) % 36)
        return Result::INVALID_SIZE;
    if (uniform(bytes, size, 0) || uniform(bytes, size, 0xff)) return Result::MISSING;
    Reader c(bytes);
    if (c.word(4) != MAGIC) return Result::INVALID_MAGIC;
    if (c.word(2) != AXIS_SETTINGS_RECORD_VERSION) return Result::INVALID_VERSION;
    const unsigned schema = c.word(2);
    if (schema < 1 || schema > AXIS_SETTINGS_SCHEMA_VERSION) return Result::INVALID_VERSION;
    if (schema == 1 && size != LEGACY_SIZE) return Result::INVALID_SIZE;
    const uint32_t serial = c.word(4), payload = c.word(4);
    const size_t crcAt = size - 4;
    Reader crc(bytes + crcAt);
    if (crc.word(4) != checksum(bytes, crcAt)) return Result::INVALID_CHECKSUM;
    const unsigned extras = unsigned((size - LEGACY_SIZE) / 36);
    const uint32_t expected = schema == 1 ? LEGACY_PAYLOAD :
        BASE_PAYLOAD + 36 * extras + (schema >= 3 ? RANGE_PAYLOAD : 0);
    if (!serial || payload != expected || !uniform(bytes + HEADER_SIZE + expected, crcAt - HEADER_SIZE - expected, 0) ||
        overlaps(bytes, size, &table, sizeof table) || overlaps(bytes, size, &generation, sizeof generation) ||
        overlaps(&generation, sizeof generation, &table, sizeof table) ||
        !readPayload(bytes + HEADER_SIZE, schema, extras, nullptr))
        return Result::INVALID_TABLE;
    readPayload(bytes + HEADER_SIZE, schema, extras, &table);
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
    if (report.selectedSlot < 0) defaults(selected_);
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

/** @file AxisSettingsStore.h
 * @brief Bounded example application configuration and a versioned A/B record store.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "RecordStore.h"
#include "RuntimeNodeTable.h"
#include <array>
#include <MotorControlCAN/Discovery.h>
#include <MotorControlCAN/Units.h>
#include <MotorControlCAN/profiles/lichuan_c/Communication.h>

namespace MotorControlCANExample {
constexpr unsigned AXIS_SETTINGS_CAPACITY = 2; ///< Rich startup/readback recipes on the two motion lanes.
constexpr uint16_t AXIS_SETTINGS_RECORD_VERSION = 1; ///< Little-endian envelope version.
/** Schema 3 adds expectation policies and ranges. Schema 1 loads as enabled controlled nodes; schemas 1
 * and 2 load each enabled comparison as ExpectPolicy::EXACT and each disabled one as ExpectPolicy::OFF. */
constexpr uint16_t AXIS_SETTINGS_SCHEMA_VERSION = 3;
constexpr unsigned EXTRA_NODE_SETTINGS = RuntimeNodeTable::CAPACITY > AXIS_SETTINGS_CAPACITY ?
    RuntimeNodeTable::CAPACITY - AXIS_SETTINGS_CAPACITY : 0; ///< Compact declarations after the motion lanes.
constexpr size_t AXIS_SETTINGS_RECORD_SIZE = 640 + 36 * EXTRA_NODE_SETTINGS; ///< Includes reserved tail and CRC.

/** How checked startup treats one group of read drive configuration values. The product identity
 * is always compared exactly; these policies cover the other groups. */
enum class ExpectPolicy : uint8_t {
    OFF,    ///< Not read and not compared.
    REPORT, ///< Read and compared with the table's value; a difference is listed but never blocks motion.
    EXACT,  ///< Read; any difference from the table's value is a blocking mismatch.
    RANGE   ///< Read; a value outside the table's inclusive range is a blocking mismatch. Ramps and heartbeat only.
};
/** @param policy Expectation policy. @return "off", "report", "exact", "range" or "unknown". */
const char* expectPolicyName(ExpectPolicy policy) noexcept;
/** @param text Policy name as expectPolicyName prints it. @param policy Output, unchanged on refusal.
 * @return True for one of the four names. */
bool parseExpectPolicy(const char* text, ExpectPolicy& policy) noexcept;

/** Expected application configuration, independent from observations or qualification. A fixed
 * machine can expect its commissioned values exactly or within ranges; a test bench whose drives
 * change between runs reports differences without blocking (the default recipe). */
struct AxisSettings : RuntimeNodeEntry {
    char name[16] = {}; ///< Unique nonempty ASCII token, NUL terminated and zero padded.
    bool required = true; ///< Missing required axis prevents application readiness.
    MotorControlCAN::UnitConfig units; ///< Explicit scale/gearing and provenance, unknown by default.
    int32_t minimumSteps = INT32_MIN; ///< Host command-coordinate lower bound, native increments.
    int32_t maximumSteps = INT32_MAX; ///< Host command-coordinate upper bound, native increments.
    uint32_t maximumRpm = 3000; ///< Application speed cap in motor RPM, never a motion qualification.
    int8_t mode = 0; ///< Expected 6061 raw mode report.
    uint32_t accelerationMs = 0; ///< Expected 6083 ramp time, milliseconds (REPORT and EXACT).
    uint32_t decelerationMs = 0; ///< Expected 6084 ramp time, milliseconds (REPORT and EXACT).
    uint32_t accelerationMinMs = 0; ///< Inclusive lowest accepted 6083 ramp time for RANGE, milliseconds.
    uint32_t accelerationMaxMs = UINT32_MAX; ///< Inclusive highest accepted 6083 ramp time for RANGE, milliseconds.
    uint32_t decelerationMinMs = 0; ///< Inclusive lowest accepted 6084 ramp time for RANGE, milliseconds.
    uint32_t decelerationMaxMs = UINT32_MAX; ///< Inclusive highest accepted 6084 ramp time for RANGE, milliseconds.
    uint16_t heartbeat = 0; ///< Expected raw 1017 producer heartbeat word (REPORT and EXACT).
    uint16_t heartbeatMin = 0; ///< Inclusive lowest accepted raw 1017 word for RANGE.
    uint16_t heartbeatMax = UINT16_MAX; ///< Inclusive highest accepted raw 1017 word for RANGE.
    uint16_t inputFunctions[7] = {}; ///< Expected 2400:02..08 raw DI assignments.
    uint16_t inputPolarity = 0; ///< Expected complete raw 2400:01 polarity word.
    MotorControlCAN::LICHUAN_C::PdoMappingObservation rpdo[4]; ///< Expected raw RPDO maps, slots 1..4.
    MotorControlCAN::LICHUAN_C::PdoMappingObservation tpdo[4]; ///< Expected raw TPDO maps, slots 1..4.
    ExpectPolicy expectMode = ExpectPolicy::OFF; ///< 6061 mode report; RANGE is invalid.
    ExpectPolicy expectRamps = ExpectPolicy::OFF; ///< 6083/6084 ramp times.
    ExpectPolicy expectInputs = ExpectPolicy::OFF; ///< 2400 DI functions and polarity; RANGE is invalid.
    ExpectPolicy expectHeartbeat = ExpectPolicy::OFF; ///< 1017 producer heartbeat word. Always read for the report.
    ExpectPolicy expectRpdo = ExpectPolicy::OFF; ///< RPDO maps selected by expectRpdoMask; RANGE is invalid.
    ExpectPolicy expectTpdo = ExpectPolicy::OFF; ///< TPDO maps selected by expectTpdoMask; RANGE is invalid.
    uint8_t expectRpdoMask = 0; ///< Bits 0..3 select which RPDO map records expectRpdo covers.
    uint8_t expectTpdoMask = 0; ///< Bits 0..3 select which TPDO map records expectTpdo covers.
};
/** Saved declarations in stable slot order. No row represents live evidence or permission to operate. */
struct AxisSettingsTable {
    AxisSettings axes[AXIS_SETTINGS_CAPACITY]; ///< Includes each motion lane's expected configuration.
    std::array<RuntimeNodeEntry, EXTRA_NODE_SETTINGS> extra; ///< Other slots store declarations alone.
};
/** @param table Stored declarations. @param slot Runtime table slot. @param out Copied declaration,
 * including an empty slot as nodeId zero. @return False outside capacity, with output unchanged. */
bool axisSettingsNode(const AxisSettingsTable& table, unsigned slot, RuntimeNodeEntry& out) noexcept;
/** Copy a declaration into the pending table. The boot-local generation is discarded. A changed
 * address or product starts with a fresh motion recipe requiring explicit machine configuration.
 * @param table Pending settings. @param slot Runtime slot. @param row Declaration, nodeId zero to clear.
 * @return False unchanged for an invalid declaration or slot. Check validAxisSettings before use or save. */
bool setAxisSettingsNode(AxisSettingsTable& table, unsigned slot, const RuntimeNodeEntry& row) noexcept;
/** @return The two-node example recipe with measured product identity and reviewed readback expectations.
 * No device observation, configuration or permission to operate is created. */
AxisSettingsTable defaultAxisSettings() noexcept;
/** @param table Candidate of fixed size. @return True for structurally valid, unique entries with
 * supported family, valid scale/limits and valid expectation selectors: known policies, RANGE only for
 * ramps and heartbeat, each range minimum at most its maximum, map masks within bits 0..3. No I/O. */
bool validAxisSettings(const AxisSettingsTable& table) noexcept;

/** Individual persisted record validation. */
enum class AxisSettingsRecordStatus : uint8_t {
    OK, ///< Entire validated envelope, payload and CRC.
    MISSING, ///< Absent record or entire medium erased to 0/0xff.
    INVALID_SIZE, ///< Record byte length differs from the schema's fixed size.
    INVALID_MAGIC, ///< Wrong envelope identity.
    INVALID_VERSION, ///< Record or schema version unsupported.
    INVALID_CHECKSUM, ///< CRC-32 mismatch.
    INVALID_TABLE, ///< Invalid generation, payload or nonzero reserved bytes.
    FAILED ///< Medium refused or read failed.
};
/** Encode one fixed-size canonical record. @param table Valid application settings.
 * @param generation Nonzero monotonically increasing record serial.
 * @param bytes Destination of AXIS_SETTINGS_RECORD_SIZE bytes, borrowed, unchanged on refusal.
 * @return True if the complete little-endian record was published. No I/O. */
bool encodeAxisSettings(const AxisSettingsTable& table, uint32_t generation,
                        uint8_t (&bytes)[AXIS_SETTINGS_RECORD_SIZE]) noexcept;
/** Decode a canonical record. @param bytes Borrowed bytes; never retained.
 * @param size Exact size in bytes. @param table Output unchanged on any failure.
 * @param generation Output unchanged on any failure. @return Complete record validation. No I/O. */
AxisSettingsRecordStatus decodeAxisSettings(const uint8_t* bytes, size_t size,
                                            AxisSettingsTable& table, uint32_t& generation) noexcept;
/** Byte storage supplied by the example platform. A slot is 0 (A) or 1 (B). */
struct AxisSettingsStorage {
    void* context = nullptr; ///< Borrowed stationary platform context.
    /** Read a record with at most capacity bytes, publishing size only on OK. */
    RecordStoreStatus (*read)(void*, uint8_t slot, uint8_t* bytes, size_t capacity, size_t& size) = nullptr;
    /** Replace only the selected slot; preserve the other slot. Called only with safe write premises. */
    RecordStoreStatus (*write)(void*, uint8_t slot, const uint8_t* bytes, size_t size) = nullptr;
};
/** Explicit boot/load report, including degraded A/B state. */
struct AxisSettingsLoadReport {
    AxisSettingsRecordStatus slotStatus[2] = {AxisSettingsRecordStatus::MISSING, AxisSettingsRecordStatus::MISSING}; ///< A/B validation.
    int8_t selectedSlot = -1; ///< A=0, B=1, or defaults=-1.
    uint32_t generation = 0; ///< Chosen record serial, zero for defaults.
    bool ambiguous = false; ///< Both valid records carried the same serial; defaults loaded.
};
/** Result of one explicit application save. */
enum class AxisSettingsSaveStatus : uint8_t {
    OK, ///< New slot written and validated by readback.
    REFUSED, ///< Safe flash-write premises absent.
    INVALID_TABLE, ///< Candidate rejected unchanged; no I/O.
    FAILED, ///< Medium or ambiguous record history; previous slot is untouched.
    EXHAUSTED ///< Record serial exhausted; no wrap or write.
};
/** @param status Validation result. @return Static printable name. */
const char* axisSettingsRecordStatusName(AxisSettingsRecordStatus status) noexcept;
/** @param status Save result. @return Static printable name. */
const char* axisSettingsSaveStatusName(AxisSettingsSaveStatus status) noexcept;

/** Stationary single-context A/B store. Owns fixed scratch storage and borrows platform hooks.
 * Select newest valid serial; ignore a corrupt slot when its other slot is valid. If neither
 * is valid or both valid serials are identical, defaults are published without any write.
 */
class AxisSettingsStore {
  public:
    /** @param storage Optional platform hooks, borrowed context must outlive this store. No I/O. */
    explicit AxisSettingsStore(const AxisSettingsStorage& storage = AxisSettingsStorage()) noexcept : storage_(storage) {}
    /** @param output Loaded table, always assigned (including defaults). @return Per-slot outcome. */
    AxisSettingsLoadReport load(AxisSettingsTable& output) noexcept;
    /** @param table Valid candidate. @param allReleased Fresh positive application release evidence
     * for every configured axis (unknown or stale evidence must be false).
     * @param syncRunning True for active or pending SYNC transmission.
     * @return Save status. Caller serializes all enable/queue/SYNC work against this entire call.
     * The newest valid slot stays intact while the other is replaced and verified. No automatic retry.
     */
    AxisSettingsSaveStatus save(const AxisSettingsTable& table, bool allReleased, bool syncRunning) noexcept;
  private:
    AxisSettingsStorage storage_;
    uint8_t bytes_[AXIS_SETTINGS_RECORD_SIZE] = {};
    AxisSettingsTable scratch_;
    AxisSettingsTable selected_;
    AxisSettingsRecordStatus readSlot(uint8_t slot, AxisSettingsTable& output, uint32_t& generation) noexcept;
    AxisSettingsLoadReport scan() noexcept;
};
} // namespace MotorControlCANExample

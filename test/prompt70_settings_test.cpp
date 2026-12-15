// SPDX-License-Identifier: MIT
#include "AxisSettingsStore.h"
#include <MotorControlCAN/profiles/lichuan_c/Records.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); std::abort(); } } while (false)

using namespace MotorControlCANExample;
namespace M = MotorControlCAN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
using Record = AxisSettingsRecordStatus;
using Save = AxisSettingsSaveStatus;
constexpr unsigned lastLane = RuntimeNodeTable::CAPACITY > 1 ? 1u : 0u;
struct FakeStore {
    uint8_t slots[2][AXIS_SETTINGS_RECORD_SIZE] = {};
    size_t size[2] = {};
    bool failRead[2] = {}, tearWrite = false, corruptWrite = false;
    unsigned writes = 0;
    static RecordStoreStatus read(void* context, uint8_t slot, uint8_t* bytes, size_t capacity, size_t& size) {
        auto& self = *static_cast<FakeStore*>(context);
        CHECK(slot < 2 && capacity >= AXIS_SETTINGS_RECORD_SIZE);
        if (self.failRead[slot]) return RecordStoreStatus::FAILED;
        if (!self.size[slot]) return RecordStoreStatus::NOT_FOUND;
        std::memcpy(bytes, self.slots[slot], self.size[slot]);
        size = self.size[slot];
        return RecordStoreStatus::OK;
    }
    static RecordStoreStatus write(void* context, uint8_t slot, const uint8_t* bytes, size_t size) {
        auto& self = *static_cast<FakeStore*>(context);
        CHECK(slot < 2 && size == AXIS_SETTINGS_RECORD_SIZE);
        ++self.writes;
        self.size[slot] = self.tearWrite ? size / 2 : size;
        std::memcpy(self.slots[slot], bytes, self.size[slot]);
        if (self.corruptWrite) self.slots[slot][84] ^= 1;
        return self.tearWrite ? RecordStoreStatus::FAILED : RecordStoreStatus::OK;
    }
    AxisSettingsStorage storage() {
        AxisSettingsStorage hooks;
        hooks.context = this;
        hooks.read = read;
        hooks.write = write;
        return hooks;
    }
};
void reseal(uint8_t* bytes) {
    constexpr size_t at = AXIS_SETTINGS_RECORD_SIZE - 4;
    uint32_t crc = L::crc32Ieee(0, reinterpret_cast<const char*>(bytes), at);
    for (unsigned i = 0; i < 4; ++i) {
        bytes[at + i] = uint8_t(crc);
        crc >>= 8;
    }
}
void codec() {
    AxisSettingsTable table = defaultAxisSettings();
    CHECK(validAxisSettings(table));
    for (const auto& defaults : table.axes) {
        if (!defaults.nodeId) continue;
        CHECK(defaults.expectRpdoMask == 0x0f && defaults.expectTpdoMask == 0x0f);
        // The default recipe reports differences and never blocks on them (2026-12-15).
        for (ExpectPolicy policy : {defaults.expectMode, defaults.expectRamps, defaults.expectInputs,
                                    defaults.expectHeartbeat, defaults.expectRpdo, defaults.expectTpdo})
            CHECK(policy == ExpectPolicy::REPORT);
        CHECK(defaults.rpdo[0].countRaw == 4 && defaults.rpdo[0].words[0] == 0x60400010 &&
              defaults.rpdo[0].words[1] == 0x60600008 && defaults.rpdo[0].words[2] == 0x60980008 &&
              defaults.rpdo[0].words[3] == 0x607a0020);
        CHECK(defaults.tpdo[0].countRaw == 3 && defaults.tpdo[0].words[0] == 0x60410010 &&
              defaults.tpdo[0].words[1] == 0x60610008 && defaults.tpdo[0].words[2] == 0x60640020 &&
              defaults.tpdo[0].words[3] == 0);
        for (unsigned map = 1; map < 4; ++map) {
            CHECK(defaults.rpdo[map].countRaw == 0 && defaults.tpdo[map].countRaw == 0);
            for (unsigned word = 0; word < 4; ++word)
                CHECK(defaults.rpdo[map].words[word] == 0 && defaults.tpdo[map].words[word] == 0);
        }
    }
    auto& axis = table.axes[lastLane];
    axis.nodeId = 127;
    axis.required = false;
    axis.units.commandStepsPerMotorTurn = M::UnitScale(51200, 1, M::ScaleSource::READBACK);
    axis.units.motorTurnsPerLoadTurn = M::UnitScale(10, 3, M::ScaleSource::ASSUMED);
    axis.units.commandPolarity = -1;
    axis.minimumSteps = -800;
    axis.maximumSteps = 1200;
    axis.maximumRpm = 60;
    axis.mode = 3;
    axis.accelerationMs = 600;
    axis.heartbeat = 200;
    axis.inputFunctions[4] = 8;
    axis.expectRpdoMask = 1;
    axis.rpdo[0].countRaw = 1;
    axis.rpdo[0].words[0] = 0x60400010;
    axis.expectMode = ExpectPolicy::EXACT;
    axis.expectRamps = ExpectPolicy::RANGE;
    axis.expectInputs = ExpectPolicy::OFF;
    axis.expectHeartbeat = ExpectPolicy::RANGE;
    axis.expectRpdo = ExpectPolicy::EXACT;
    axis.expectTpdo = ExpectPolicy::OFF;
    axis.accelerationMinMs = 200;
    axis.accelerationMaxMs = 4000000000u;
    axis.decelerationMinMs = 7;
    axis.decelerationMaxMs = 7;
    axis.heartbeatMin = 900;
    axis.heartbeatMax = 1100;
    uint8_t bytes[AXIS_SETTINGS_RECORD_SIZE], again[AXIS_SETTINGS_RECORD_SIZE];
    // A range on a code field, a reversed range or an unknown policy is no valid recipe.
    for (unsigned bad = 0; bad < 4; ++bad) {
        AxisSettingsTable wrong = table;
        auto& w = wrong.axes[lastLane];
        if (bad == 0) w.expectMode = ExpectPolicy::RANGE;
        if (bad == 1) w.expectTpdo = ExpectPolicy::RANGE;
        if (bad == 2) w.heartbeatMin = 1101;
        if (bad == 3) w.expectInputs = ExpectPolicy(4);
        CHECK(!validAxisSettings(wrong) && !encodeAxisSettings(wrong, 27, bytes));
    }
    CHECK(encodeAxisSettings(table, 27, bytes));
    CHECK(bytes[0] == 'M' && bytes[1] == 'C' && bytes[2] == 'S' && bytes[3] == '1');
    AxisSettingsTable decoded;
    uint32_t generation = 0;
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::OK && generation == 27);
    CHECK(decoded.axes[lastLane].units.commandPolarity == -1 && decoded.axes[lastLane].minimumSteps == -800);
    CHECK(decoded.axes[lastLane].units.motorTurnsPerLoadTurn.denominator == 3 && !decoded.axes[lastLane].required);
    CHECK(decoded.axes[lastLane].rpdo[0].words[0] == 0x60400010 && decoded.axes[lastLane].inputFunctions[4] == 8);
    const auto& back = decoded.axes[lastLane];
    CHECK(back.expectMode == ExpectPolicy::EXACT && back.expectRamps == ExpectPolicy::RANGE);
    CHECK(back.expectInputs == ExpectPolicy::OFF && back.expectHeartbeat == ExpectPolicy::RANGE);
    CHECK(back.expectRpdo == ExpectPolicy::EXACT && back.expectTpdo == ExpectPolicy::OFF);
    CHECK(back.accelerationMinMs == 200 && back.accelerationMaxMs == 4000000000u);
    CHECK(back.decelerationMinMs == 7 && back.decelerationMaxMs == 7);
    CHECK(back.heartbeatMin == 900 && back.heartbeatMax == 1100);
    CHECK(encodeAxisSettings(decoded, generation, again) && !std::memcmp(bytes, again, sizeof bytes));
    bytes[6] ^= 4; // Schema 7 does not exist.
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::INVALID_VERSION);
    CHECK(generation == 27 && decoded.axes[lastLane].nodeId == 127);
    bytes[6] ^= 4;
    // Schema 3 stores each policy as one byte; 4 is unknown even with a correct checksum.
    const size_t lastPolicy = 16 + 276 * (lastLane + 1) - 6;
    CHECK(bytes[lastPolicy] == uint8_t(ExpectPolicy::EXACT) && bytes[lastPolicy + 1] == uint8_t(ExpectPolicy::RANGE));
    bytes[lastPolicy] = 4;
    reseal(bytes);
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::INVALID_TABLE);
    bytes[lastPolicy] = uint8_t(ExpectPolicy::EXACT);
    reseal(bytes);
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::OK);
    bytes[24] ^= 1;
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::INVALID_CHECKSUM);
    bytes[24] ^= 1;
    // Even a correctly checksummed noncanonical payload must be refused.
    bytes[16 + 18] = 2; // First lane required flag must be 0 or 1.
    reseal(bytes);
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::INVALID_TABLE);
    CHECK(generation == 27 && decoded.axes[lastLane].nodeId == 127);
    std::memset(bytes, 0xff, sizeof bytes);
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::MISSING);
    std::memset(bytes, 0, sizeof bytes);
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::MISSING);
    CHECK(decodeAxisSettings(bytes, sizeof bytes - 1, decoded, generation) == Record::INVALID_SIZE);
    table.axes[0].nodeId = table.axes[lastLane].nodeId;
    if (!lastLane) table.axes[1].nodeId = 127; // A populated second row is beyond this build's capacity.
    CHECK(!encodeAxisSettings(table, 28, bytes));
    for (uint8_t byte : bytes) CHECK(byte == 0);
}
void storage() {
    FakeStore fake;
    AxisSettingsStore store(fake.storage());
    AxisSettingsTable table;
    AxisSettingsLoadReport report = store.load(table);
    CHECK(report.selectedSlot == -1 && report.generation == 0);
    CHECK(report.slotStatus[0] == Record::MISSING && report.slotStatus[1] == Record::MISSING);
    CHECK(table.axes[0].nodeId == 1 && table.axes[lastLane].nodeId == lastLane + 1);
    table.axes[lastLane].required = false;
    CHECK(store.save(table, false, false) == Save::REFUSED);
    CHECK(store.save(table, true, true) == Save::REFUSED && fake.writes == 0);
    CHECK(store.save(table, true, false) == Save::OK && fake.writes == 1);
    table.axes[lastLane].required = true;
    table.axes[lastLane].nodeId = 7;
    CHECK(store.save(table, true, false) == Save::OK && fake.writes == 2);
    AxisSettingsStore rebooted(fake.storage());
    report = rebooted.load(table);
    CHECK(report.selectedSlot == 1 && report.generation == 2 && table.axes[lastLane].nodeId == 7);
    fake.slots[1][100] ^= 1;
    report = rebooted.load(table);
    CHECK(report.selectedSlot == 0 && report.generation == 1 && report.slotStatus[1] == Record::INVALID_CHECKSUM);
    CHECK(table.axes[lastLane].nodeId == lastLane + 1 && !table.axes[lastLane].required);
    fake.slots[0][4] ^= 1; // Unsupported envelope version; both slots now invalid.
    report = rebooted.load(table);
    CHECK(report.selectedSlot == -1 && report.generation == 0 && report.slotStatus[0] == Record::INVALID_VERSION);
    CHECK(table.axes[lastLane].nodeId == lastLane + 1 && table.axes[lastLane].required);
    CHECK(rebooted.save(table, true, false) == Save::OK);
    fake.tearWrite = true;
    table.axes[0].nodeId = 8;
    CHECK(rebooted.save(table, true, false) == Save::FAILED);
    report = rebooted.load(table);
    CHECK(report.selectedSlot == 0 && table.axes[0].nodeId == 1 && report.slotStatus[1] == Record::INVALID_SIZE);
    fake.tearWrite = false;
    fake.corruptWrite = true;
    CHECK(rebooted.save(table, true, false) == Save::FAILED);
    fake.corruptWrite = false;
    fake.failRead[1] = true;
    const unsigned writes = fake.writes;
    CHECK(rebooted.save(table, true, false) == Save::FAILED && fake.writes == writes);
    fake.failRead[1] = false;
    CHECK(encodeAxisSettings(table, UINT32_MAX, fake.slots[0]));
    CHECK(rebooted.save(table, true, false) == Save::EXHAUSTED && fake.writes == writes);
    CHECK(encodeAxisSettings(table, UINT32_MAX, fake.slots[1]));
    fake.size[1] = AXIS_SETTINGS_RECORD_SIZE;
    report = rebooted.load(table);
    CHECK(report.ambiguous && report.selectedSlot == -1 && report.generation == 0);
    CHECK(rebooted.save(table, true, false) == Save::FAILED && fake.writes == writes);
}
void previousSchema() {
    // Frozen bytes from db6115a9's encoder. Generation 77, optional node 61, first axis minimum -800.
    static const char hex[] =
        "4d435331010001004d00000028020000617869733100000000000000000000000100010000000001"
        "00000000000000000100000000000000000100000000000000000100000000000000000100000000"
        "00000000000101e0fcffffffffff7fb80b0000920104000c00200000100000010000000000000000"
        "04000200640000006400000000000100020003000000000000000000000004100040600800606008"
        "00986020007a60000000000000000000000000000000000000000000000000000000000000000000"
        "00000000000000000000000000000000000003100041600800616020006460000000000000000000"
        "00000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "000000000000010101010f0f617869733200000000000000000000003d0000000000000100000000"
        "00000000010000000000000000010000000000000000010000000000000000010000000000000000"
        "00010100000080ffffff7fb80b0000920104000c0020000010000001000000000000000004000200"
        "64000000640000000000010002000300000000000000000000000410004060080060600800986020"
        "007a6000000000000000000000000000000000000000000000000000000000000000000000000000"
        "00000000000000000000000000000310004160080061602000646000000000000000000000000000"
        "00000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "0000010101010f0f0000000000000000000000000000000000000000000000000000000000000000"
        "000000000000000000000000000000000000000000000000000000000000000000000000f071a524";
    static_assert(sizeof hex == 640 * 2 + 1, "Original two-axis record");
    const auto digit = [](char ch) { return ch <= '9' ? ch - '0' : ch - 'a' + 10; };
    FakeStore fake;
    for (unsigned i = 0; i < 640; ++i)
        fake.slots[0][i] = uint8_t(16 * digit(hex[2 * i]) + digit(hex[2 * i + 1]));
    fake.size[0] = 640;
    AxisSettingsStore store(fake.storage());
    AxisSettingsTable t;
    const auto load = store.load(t);
    if (RuntimeNodeTable::CAPACITY == 1) {
        CHECK(load.slotStatus[0] == Record::INVALID_TABLE && !load.generation);
        return;
    }
    CHECK(load.selectedSlot == 0 && load.generation == 77 && fake.writes == 0);
    CHECK(t.axes[0].minimumSteps == -800 && t.axes[1].nodeId == 61 && !t.axes[1].required);
    CHECK(t.axes[1].rpdo[0].words[3] == 0x607a0020 && t.axes[0].expectedIdentity.deviceType == 0x40192);
    for (const auto& a : t.axes)
        CHECK(a.enabled && a.role == NodeRole::CONTROLLED && a.periodMs == 5000 && a.staleMs == 15000);
    auto declaration = static_cast<RuntimeNodeEntry>(t.axes[1]);
    declaration.enabled = false;
    declaration.role = NodeRole::MONITOR_ONLY;
    declaration.periodMs = 7;
    declaration.staleMs = 123;
    declaration.generation = 902;
    CHECK(setAxisSettingsNode(t, 1, declaration) && !t.axes[1].required && t.axes[1].expectRpdoMask == 15);
    if (RuntimeNodeTable::CAPACITY > 2) {
        declaration.nodeId = 99;
        CHECK(setAxisSettingsNode(t, RuntimeNodeTable::CAPACITY - 1, declaration));
    }
    CHECK(setAxisSettingsNode(t, 0, RuntimeNodeEntry()));
    CHECK(store.save(t, true, false) == Save::OK && fake.writes == 1 && fake.slots[0][6] == 1);
    AxisSettingsStore reboot(fake.storage());
    CHECK(reboot.load(t).generation == 78 && !t.axes[0].nodeId);
    CHECK(axisSettingsNode(t, 1, declaration) && declaration.nodeId == 61 && !declaration.enabled &&
          declaration.role == NodeRole::MONITOR_ONLY && declaration.periodMs == 7 && declaration.staleMs == 123 &&
          !declaration.generation);
    CHECK(t.axes[1].rpdo[0].words[3] == 0x607a0020 && !t.axes[1].required);
    if (RuntimeNodeTable::CAPACITY > 2)
        CHECK(axisSettingsNode(t, RuntimeNodeTable::CAPACITY - 1, declaration) && declaration.nodeId == 99 &&
              !declaration.enabled && declaration.role == NodeRole::MONITOR_ONLY && declaration.staleMs == 123);
}
// Frozen bytes from 5cd2a111's schema 2 encoder (two SDO channels): generation 91, the default recipe
// with every comparison enabled, except lane 1 without inputs, RPDO maps 1 and 3 and no TPDO maps,
// 6083 500 and 1017 1000. An enabled bool comparison blocked motion on any difference, so it loads as
// EXACT; disabled ones load as OFF, and the ranges take their accept-all defaults.
void schemaTwo() {
    static const char hex[] =
        "4d435331010002005b0000003c020000617869733100000000000000000000000100010000000001"
        "00000000000000000100000000000000000100000000000000000100000000000000000100000000"
        "00000000000101e0fcffffffffff7fb80b0000920104000c00200000100000010000000000000000"
        "04000200640000006400000000000100020003000000000000000000000004100040600800606008"
        "00986020007a60000000000000000000000000000000000000000000000000000000000000000000"
        "00000000000000000000000000000000000003100041600800616020006460000000000000000000"
        "00000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "000000000000010101010f0f61786973320000000000000000000000020001000000000100000000"
        "00000000010000000000000000010000000000000000010000000000000000010000000000000000"
        "00010100000080ffffff7fb80b0000920104000c0020000010000001000000000000000004000200"
        "f401000064000000e803010002000300000000000000000000000410004060080060600800986020"
        "007a6000000000000000000000000000000000000000000000000000000000000000000000000000"
        "00000000000000000000000000000310004160080061602000646000000000000000000000000000"
        "00000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "0000010100010500000188130000983a0000000188130000983a0000000000000000000000000000"
        "00000000000000000000000000000000000000000000000000000000000000000000000038b3bbf1";
    static_assert(sizeof hex == 640 * 2 + 1, "Schema 2 two-axis record");
    if (AXIS_SETTINGS_RECORD_SIZE != 640 || RuntimeNodeTable::CAPACITY != 2)
        return; // The record's size and second lane belong to a two-channel build.
    const auto digit = [](char ch) { return ch <= '9' ? ch - '0' : ch - 'a' + 10; };
    uint8_t bytes[AXIS_SETTINGS_RECORD_SIZE];
    for (unsigned i = 0; i < 640; ++i)
        bytes[i] = uint8_t(16 * digit(hex[2 * i]) + digit(hex[2 * i + 1]));
    CHECK(bytes[6] == 2 && bytes[7] == 0);
    AxisSettingsTable t;
    uint32_t generation = 0;
    CHECK(decodeAxisSettings(bytes, sizeof bytes, t, generation) == Record::OK && generation == 91);
    const auto& a = t.axes[0];
    const auto& b = t.axes[1];
    CHECK(a.minimumSteps == -800 && a.accelerationMs == 100 && b.accelerationMs == 500 && b.heartbeat == 1000);
    for (ExpectPolicy policy : {a.expectMode, a.expectRamps, a.expectInputs, a.expectHeartbeat, a.expectRpdo,
                                a.expectTpdo, b.expectMode, b.expectRamps, b.expectHeartbeat, b.expectRpdo})
        CHECK(policy == ExpectPolicy::EXACT);
    CHECK(b.expectInputs == ExpectPolicy::OFF && b.expectTpdo == ExpectPolicy::OFF);
    CHECK(b.expectRpdoMask == 5 && !b.expectTpdoMask && a.expectTpdoMask == 15);
    for (const auto& lane : t.axes)
        CHECK(!lane.accelerationMinMs && lane.accelerationMaxMs == UINT32_MAX && !lane.decelerationMinMs &&
              lane.decelerationMaxMs == UINT32_MAX && !lane.heartbeatMin && lane.heartbeatMax == UINT16_MAX);
    // Saving it again writes schema 3 with the same meaning.
    uint8_t again[AXIS_SETTINGS_RECORD_SIZE];
    AxisSettingsTable reread;
    CHECK(encodeAxisSettings(t, 92, again) && again[6] == 3);
    CHECK(decodeAxisSettings(again, sizeof again, reread, generation) == Record::OK && generation == 92);
    CHECK(reread.axes[1].expectInputs == ExpectPolicy::OFF && reread.axes[1].expectRamps == ExpectPolicy::EXACT);
    // A schema 2 flag was a bool: 2 is refused there although schema 3 would read it as EXACT.
    const size_t flag = 16 + 276 - 6;
    CHECK(bytes[flag] == 1);
    bytes[flag] = 2;
    reseal(bytes);
    CHECK(decodeAxisSettings(bytes, sizeof bytes, t, generation) == Record::INVALID_TABLE && generation == 92);
}
}
int main() {
    codec();
    storage();
    previousSchema();
    schemaTwo();
}

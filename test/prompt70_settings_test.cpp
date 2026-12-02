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
        CHECK(defaults.expectRpdoMask == 0x0f && defaults.expectTpdoMask == 0x0f);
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
    auto& axis = table.axes[1];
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
    uint8_t bytes[AXIS_SETTINGS_RECORD_SIZE], again[AXIS_SETTINGS_RECORD_SIZE];
    CHECK(encodeAxisSettings(table, 27, bytes));
    CHECK(bytes[0] == 'M' && bytes[1] == 'C' && bytes[2] == 'S' && bytes[3] == '1');
    AxisSettingsTable decoded;
    uint32_t generation = 0;
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::OK && generation == 27);
    CHECK(decoded.axes[1].units.commandPolarity == -1 && decoded.axes[1].minimumSteps == -800);
    CHECK(decoded.axes[1].units.motorTurnsPerLoadTurn.denominator == 3 && !decoded.axes[1].required);
    CHECK(decoded.axes[1].rpdo[0].words[0] == 0x60400010 && decoded.axes[1].inputFunctions[4] == 8);
    CHECK(encodeAxisSettings(decoded, generation, again) && !std::memcmp(bytes, again, sizeof bytes));
    bytes[6] ^= 1;
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::INVALID_VERSION);
    CHECK(generation == 27 && decoded.axes[1].nodeId == 127);
    bytes[6] ^= 1;
    bytes[24] ^= 1;
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::INVALID_CHECKSUM);
    bytes[24] ^= 1;
    // Even a correctly checksummed noncanonical payload must be refused.
    bytes[16 + 18] = 2; // First lane required flag must be 0 or 1.
    reseal(bytes);
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::INVALID_TABLE);
    CHECK(generation == 27 && decoded.axes[1].nodeId == 127);
    std::memset(bytes, 0xff, sizeof bytes);
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::MISSING);
    std::memset(bytes, 0, sizeof bytes);
    CHECK(decodeAxisSettings(bytes, sizeof bytes, decoded, generation) == Record::MISSING);
    CHECK(decodeAxisSettings(bytes, sizeof bytes - 1, decoded, generation) == Record::INVALID_SIZE);
    table.axes[0].nodeId = table.axes[1].nodeId;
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
    CHECK(table.axes[0].nodeId == 1 && table.axes[1].nodeId == 2);
    table.axes[1].required = false;
    CHECK(store.save(table, false, false) == Save::REFUSED);
    CHECK(store.save(table, true, true) == Save::REFUSED && fake.writes == 0);
    CHECK(store.save(table, true, false) == Save::OK && fake.writes == 1);
    table.axes[1].required = true;
    table.axes[1].nodeId = 7;
    CHECK(store.save(table, true, false) == Save::OK && fake.writes == 2);
    AxisSettingsStore rebooted(fake.storage());
    report = rebooted.load(table);
    CHECK(report.selectedSlot == 1 && report.generation == 2 && table.axes[1].nodeId == 7);
    fake.slots[1][100] ^= 1;
    report = rebooted.load(table);
    CHECK(report.selectedSlot == 0 && report.generation == 1 && report.slotStatus[1] == Record::INVALID_CHECKSUM);
    CHECK(table.axes[1].nodeId == 2 && !table.axes[1].required);
    fake.slots[0][4] ^= 1; // Unsupported envelope version; both slots now invalid.
    report = rebooted.load(table);
    CHECK(report.selectedSlot == -1 && report.generation == 0 && report.slotStatus[0] == Record::INVALID_VERSION);
    CHECK(table.axes[1].nodeId == 2 && table.axes[1].required);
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
}
int main() {
    codec();
    storage();
}

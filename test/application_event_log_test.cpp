// SPDX-License-Identifier: MIT
#include "ApplicationEventLog.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace E = MotorControlCANExample;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); std::abort(); } } while (false)

namespace {
struct FakeStore {
    unsigned calls = 0;
    bool succeed = true;
    uint8_t bytes[E::APPLICATION_EVENT_BYTES] = {};

    static bool write(void* context, const uint8_t* bytes, size_t size) {
        auto& self = *static_cast<FakeStore*>(context);
        CHECK(size == sizeof self.bytes);
        ++self.calls;
        std::memcpy(self.bytes, bytes, size);
        return self.succeed;
    }
};

void newestEntriesAndReset() {
    E::ApplicationEventLog log;
    CHECK(!log.resetKnown() && !log.size() && !log.event(0));
    log.recordReset(E::McuResetReason::TASK_WATCHDOG, 6, 0);
    CHECK(log.resetKnown() && log.resetReason() == E::McuResetReason::TASK_WATCHDOG);
    CHECK(log.rawResetReason() == 6 && log.event(0)->channel == E::APPLICATION_EVENT_BUS);
    CHECK(log.event(0)->kind == E::ApplicationEventKind::RESET && log.event(0)->atUs == 0);
    for (uint32_t i = 0; i < 36; ++i)
        log.append(E::ApplicationEventKind::EMCY, 100 + i, uint8_t(i % 2), i);
    CHECK(log.size() == E::APPLICATION_EVENT_CAPACITY);
    CHECK(log.overwritten() == 37 - E::APPLICATION_EVENT_CAPACITY);
    for (size_t i = 0; i < log.size(); ++i) {
        const auto& event = *log.event(i);
        CHECK(event.detail == 36 - E::APPLICATION_EVENT_CAPACITY + i);
        CHECK(event.atUs == event.detail + 100 && event.channel == event.detail % 2);
    }
    CHECK(!log.event(E::APPLICATION_EVENT_CAPACITY));
    log.clear();
    CHECK(!log.size() && !log.overwritten() && log.resetKnown());
    CHECK(log.rawResetReason() == 6 && log.resetReason() == E::McuResetReason::TASK_WATCHDOG);
    log.append(E::ApplicationEventKind::STOP, 200);
    CHECK(log.size() == 1 && log.event(0)->kind == E::ApplicationEventKind::STOP);
}

void guardedSnapshot() {
    E::ApplicationEventLog log;
    FakeStore fake;
    E::ApplicationEventStore store;
    store.context = &fake;
    store.write = FakeStore::write;
    log.recordReset(E::McuResetReason::BROWNOUT, 0x01234567u, 0);
    log.clear();
    log.append(E::ApplicationEventKind::EMCY, UINT64_C(0x0102030405060708), 1, 0x11223344u);
    CHECK(log.save(store, false, false) == E::ApplicationEventSaveStatus::NOT_RELEASED);
    CHECK(log.save(store, true, true) == E::ApplicationEventSaveStatus::SYNC_RUNNING);
    CHECK(log.save(E::ApplicationEventStore{}, true, false) == E::ApplicationEventSaveStatus::UNAVAILABLE);
    CHECK(fake.calls == 0);
    CHECK(log.save(store, true, false) == E::ApplicationEventSaveStatus::OK && fake.calls == 1);
    const uint8_t expected[] = {'M', 'C', 'L', 'G', 1, 1, 1, uint8_t(E::McuResetReason::BROWNOUT),
                                0x67, 0x45, 0x23, 0x01, 0, 0, 0, 0,
                                uint8_t(E::ApplicationEventKind::EMCY), 1, 0x44, 0x33, 0x22, 0x11,
                                8, 7, 6, 5, 4, 3, 2, 1};
    CHECK(std::memcmp(fake.bytes, expected, sizeof expected) == 0);
    for (size_t byte = sizeof expected; byte < sizeof fake.bytes; ++byte)
        CHECK(fake.bytes[byte] == 0);
    fake.succeed = false;
    CHECK(log.save(store, true, false) == E::ApplicationEventSaveStatus::FAILED && fake.calls == 2);
    CHECK(log.size() == 1 && log.event(0)->detail == 0x11223344u && log.resetKnown());
}
// The snapshot stores the kind as its number, so a new kind is appended (backlog S74 added lane_returned).
void namesAndNumbers() {
    const char* names[] = {"reset", "emcy", "alarm", "presence_lost", "presence_returned", "self_repair", "stop",
                           "drive_reboot", "startup", "lane_returned"};
    for (unsigned kind = 0; kind < sizeof names / sizeof names[0]; ++kind)
        CHECK(!std::strcmp(E::applicationEventName(E::ApplicationEventKind(kind)), names[kind]));
    CHECK(uint8_t(E::ApplicationEventKind::LANE_RETURNED) == 9);
    CHECK(!std::strcmp(E::applicationEventName(E::ApplicationEventKind(10)), "unknown"));
}
} // namespace

int main() {
    newestEntriesAndReset();
    guardedSnapshot();
    namesAndNumbers();
    return 0;
}

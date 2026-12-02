// SPDX-License-Identifier: MIT
// Fake controller/server vectors derived from the pinned CO_SDOserver.h wire tables.
#include "SdoClient.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;

namespace {
unsigned checks = 0;
#define CHECK(condition) do { ++checks; if (!(condition)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); std::abort(); } } while (false)
// Cases on slot 1 (a second node, or a second channel of node 1) need a capacity set with two
// channels; a one-channel set runs the rest on slot 0. Further channels stay unconfigured.
constexpr bool PAIRED_CHANNELS = C::SdoClient::CHANNELS >= 2;

C::SdoChannel route(uint8_t node = 1) {
    C::SdoChannel result;
    result.binding.logicalAxisId = 100u + node;
    result.binding.endpoint.profile = 1;
    result.binding.endpoint.address = node;
    result.binding.bindingGeneration = 2;
    result.binding.configurationGeneration = 3;
    result.clientToServerId = 0x600u + node;
    result.serverToClientId = 0x580u + node;
    return result;
}
C::SdoTransfer work(uint8_t size = 2, bool download = false, uint8_t node = 1) {
    // This synthetic server varies width and access at the same index to test
    // protocol forms. These transfers grant no Lichuan object permission.
    C::SdoTransfer result;
    result.channel = route(node);
    result.operation = 7; result.request = 11; result.step = 13;
    result.index = 0x6041; result.subindex = 0;
    result.direction = download ? C::SdoDirection::DOWNLOAD : C::SdoDirection::UPLOAD;
    result.size = size;
    result.deadlineUs = 100000;
    result.responseTimeoutUs = 1000;
    for (unsigned i = 0; i < sizeof result.data; ++i) result.data[i] = static_cast<uint8_t>(i + 1);
    return result;
}
M::Frame reply(uint8_t command, uint8_t node = 1, uint16_t index = 0x6041) {
    M::Frame result;
    result.id = 0x580u + node;
    result.dlc = result.payloadLength = 8;
    result.data[0] = command;
    result.data[1] = static_cast<uint8_t>(index);
    result.data[2] = static_cast<uint8_t>(index >> 8);
    return result;
}
M::Frame segment(uint8_t command, const uint8_t* data, unsigned count, uint8_t node = 1) {
    CHECK(count <= 7);
    M::Frame result = reply(command, node);
    // Segment bytes 1..7 are data/padding, never an index/subindex envelope.
    std::memset(result.data + 1, 0xa5, 7);
    if (count) std::memcpy(result.data + 1, data, count);
    return result;
}
bool sameFrame(const M::Frame& a, const M::Frame& b) {
    return a.id == b.id && a.dlc == b.dlc && a.payloadLength == b.payloadLength &&
        a.extended == b.extended && a.rtr == b.rtr && a.fd == b.fd && a.brs == b.brs &&
        a.esi == b.esi && std::memcmp(a.data, b.data, sizeof a.data) == 0;
}
bool sameId(C::SdoRequestId a, C::SdoRequestId b) {
    return a.owner == b.owner && a.channel == b.channel && a.generation == b.generation;
}
bool sameTx(C::SdoTxId a, C::SdoTxId b) {
    return sameId(a.request, b.request) && a.frame == b.frame;
}
C::SdoRequestId admit(C::SdoClient& client, const C::SdoTransfer& transfer, uint8_t slot = 0,
                      uint64_t now = 0) {
    C::SdoRequestId id;
    CHECK(client.admit(slot, transfer, now, id));
    CHECK(id.owner == &client && id.channel == slot && id.generation != 0);
    CHECK(!client.result(id));
    CHECK(!client.release(id));
    return id;
}
M::Frame take(C::SdoClient& client, uint64_t now, uint8_t slot = 0, C::SdoTxId* saved = nullptr) {
    M::Frame frame;
    C::SdoTxId id;
    CHECK(client.nextTx(slot, now, frame, id));
    CHECK(M::validateFrame(frame));
    CHECK(frame.dlc == 8 && frame.payloadLength == 8 && !frame.extended && !frame.rtr);
    if (saved) *saved = id;
    return frame;
}
void terminal(const C::SdoClient& client, C::SdoRequestId id, C::SdoOutcome outcome) {
    const C::SdoCompletion* result = client.result(id);
    CHECK(result && result->outcome == outcome);
    CHECK(result->transfer.operation == 7 && result->transfer.request == 11 && result->transfer.step == 13);
}

void admissionAndRoutes() {
    C::SdoClient client;
    C::SdoChannel invalid = route(); invalid.clientToServerId = 0x800;
    CHECK(!client.configure(0, invalid, true, true));
    CHECK(!client.configure(0, route(), true, false));
    CHECK(!client.configure(0, route(), false, false));
    CHECK(!client.configure(C::SdoClient::CHANNELS, route(), true, true));
    CHECK(client.configure(0, route(), true, true));
    CHECK(!client.configure(0, route(), true, true));
    if (PAIRED_CHANNELS) { // Identifier and binding exclusion across two slots.
        C::SdoChannel duplicate = route(2);
        duplicate.serverToClientId = route().serverToClientId;
        CHECK(!client.configure(1, duplicate, true, true));
        duplicate = route(2); duplicate.clientToServerId = route().serverToClientId;
        CHECK(!client.configure(1, duplicate, true, true));
        duplicate = route(2); duplicate.serverToClientId = route().clientToServerId;
        CHECK(!client.configure(1, duplicate, true, true));
        duplicate = route(2); duplicate.clientToServerId = route().clientToServerId;
        duplicate.binding.endpoint.profile = 99; duplicate.binding.endpoint.subaxis = 71;
        ++duplicate.binding.bindingGeneration; ++duplicate.binding.configurationGeneration;
        CHECK(!client.configure(1, duplicate, true, true));
        duplicate = route(2); ++duplicate.binding.endpoint.bus;
        CHECK(!client.configure(1, duplicate, true, true));
        CHECK(client.configure(1, route(2), true, true));
    }
    for (unsigned fault = 0; fault < 12; ++fault) {
        C::SdoTransfer bad = work();
        switch (fault) {
        case 0: bad.size = 0; break;
        case 1: bad.size = 33; break;
        case 2: bad.operation = 0; break;
        case 3: bad.request = 0; break;
        case 4: bad.step = 0; break;
        case 5: bad.noDeadline = true; break;
        case 6: bad.responseTimeoutUs = 0; break;
        case 7: bad.deadlineUs = 0; break;
        case 8: ++bad.channel.binding.configurationGeneration; break;
        case 9: ++bad.channel.clientToServerId; break;
        case 10: bad.direction = static_cast<C::SdoDirection>(255); break;
        default: bad.readEffect = static_cast<C::SdoReadEffect>(255); break;
        }
        C::SdoRequestId sentinel; sentinel.channel = 91; sentinel.generation = 123;
        const C::SdoRequestId before = sentinel;
        CHECK(!client.admit(0, bad, 0, sentinel)); CHECK(sameId(sentinel, before));
        CHECK(client.port(0)->accepted == 0);
    }
    C::SdoTransfer tooLarge = work(33, true);
    C::SdoRequestId sentinel;
    CHECK(!client.admit(0, tooLarge, 0, sentinel)); CHECK(client.port(0)->accepted == 0);
    const C::SdoRequestId first = admit(client, work());
    CHECK(!client.admit(0, work(), 0, sentinel));
    if (PAIRED_CHANNELS) {
        const C::SdoRequestId second = admit(client, work(2, false, 2), 1);
        CHECK(!client.admit(1, work(2, false, 2), 0, sentinel));
        CHECK(!client.release(second));
    }
    C::SdoClient foreign;
    CHECK(!foreign.result(first) && !foreign.release(first) && !foreign.cancel(first, 0));
    M::Frame output = reply(0xa5); C::SdoTxId tx; tx.frame = 91;
    const M::Frame original = output; const C::SdoTxId oldTx = tx;
    CHECK(!client.nextTx(99, 0, output, tx));
    CHECK(sameFrame(output, original) && sameTx(tx, oldTx));
}

void expeditedTransfers() {
    const uint8_t uploadCommands[] = {0x4f, 0x4b, 0x47, 0x43};
    const uint8_t downloadCommands[] = {0x2f, 0x2b, 0x27, 0x23};
    for (uint8_t width = 1; width <= 4; ++width) {
        for (unsigned unsized = 0; unsized < 2; ++unsized) {
            C::SdoClient client; CHECK(client.configure(0, route(), true, true));
            const C::SdoRequestId id = admit(client, work(width));
            C::SdoTxId tx; const M::Frame request = take(client, 0, 0, &tx);
            const uint8_t literal[] = {0x40, 0x41, 0x60, 0, 0, 0, 0, 0};
            CHECK(std::memcmp(request.data, literal, sizeof literal) == 0);
            CHECK(!client.result(id));
            if (!unsized) CHECK(client.confirmTx(tx, 1));
            CHECK(!client.result(id)); // CAN ACK is not SDO confirmation.
            M::Frame response = reply(unsized ? 0x42 : uploadCommands[width - 1]);
            const uint8_t bytes[] = {0x80, 0xff, 0x34, 0xf1};
            std::memcpy(response.data + 4, bytes, sizeof bytes);
            CHECK(client.receive(response, 2)); terminal(client, id, C::SdoOutcome::SUCCESS);
            const C::SdoCompletion saved = *client.result(id);
            CHECK(saved.queued && saved.transmissionPossible && saved.protocolAcknowledged);
            CHECK(saved.transmissionConfirmed == !unsized);
            CHECK(saved.size == width && std::memcmp(saved.data, bytes, width) == 0);
            CHECK(saved.replyValid && sameFrame(saved.reply, response));
            CHECK(saved.effectPossible && !saved.effectUncertain && !client.unresolved(0));
            CHECK(client.service(3000)); CHECK(!client.confirmTx(tx, 3000));
            CHECK(client.result(id)->outcome == saved.outcome && client.result(id)->completedUs == saved.completedUs);
            CHECK(sameFrame(client.result(id)->reply, saved.reply));
            CHECK(client.release(id) && !client.result(id) && !client.release(id));
        }
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(width, true);
        transfer.index = width == 4 ? 0x609a : 0x2000;
        const C::SdoRequestId id = admit(client, transfer);
        std::memset(transfer.data, 0, sizeof transfer.data);
        M::Frame request = take(client, 0);
        CHECK(request.data[0] == downloadCommands[width - 1]);
        CHECK(request.data[1] == (width == 4 ? 0x9a : 0) && request.data[2] == (width == 4 ? 0x60 : 0x20));
        for (unsigned i = 0; i < width; ++i) CHECK(request.data[4 + i] == i + 1);
        for (unsigned i = width; i < 4; ++i) CHECK(request.data[4 + i] == 0);
        M::Frame ack = reply(0x60, 1, width == 4 ? 0x609a : 0x2000);
        ack.data[4] = 0xa5; ack.data[7] = 0x5a; // Receive padding is opaque.
        CHECK(client.receive(ack, 1)); terminal(client, id, C::SdoOutcome::SUCCESS);
        CHECK(client.result(id)->protocolAcknowledged && client.result(id)->size == 0);
        CHECK(client.result(id)->effectPossible && !client.result(id)->effectUncertain);
        CHECK(client.result(id)->transfer.data[0] == 1);
    }
    // A reply before handoff disproves session freshness; staging cannot proceed.
    C::SdoClient client; CHECK(client.configure(0, route(), true, true));
    const C::SdoRequestId id = admit(client, work());
    CHECK(!client.receive(reply(0x4b), 0)); terminal(client, id, C::SdoOutcome::CORRELATION_LOST);
    CHECK(!client.port(0)->queueOccupied && client.port(0)->handedOff == 0);
    CHECK(client.unresolved(0) && !client.result(id)->transmissionPossible);
    M::Frame unsent; C::SdoTxId unsentId;
    CHECK(!client.nextTx(0, 1, unsent, unsentId));
}

void grantRaw(C::SdoClient& client, const C::SdoTransfer& transfer) {
    CHECK(client.configure(0, route(), false, true));
    C::NetworkRoute network;
    network.binding = route().binding;
    network.generation = 1;
    network.heartbeatId = 0x701;
    network.emcyId = 0x81;
    CHECK(client.configureNetwork(0, network, C::NetworkObserver(), 0));
    C::SdoRequestId rejected;
    CHECK(!client.admit(0, transfer, 0, rejected));
    CHECK(client.authorizeUploadExperiment(0, transfer, 1, 1, 0));
}

void boundedRawUploads() {
    CHECK(work().uploadSize == C::SdoUploadSize::EXACT);
    for (uint8_t width = 1; width <= 4; ++width) {
        C::SdoClient client;
        C::SdoTransfer transfer = work(32);
        transfer.uploadSize = C::SdoUploadSize::SERVER_INDICATED;
        grantRaw(client, transfer);
        C::SdoRequestId rejected;
        C::SdoTransfer changed = transfer;
        changed.uploadSize = C::SdoUploadSize::EXACT;
        CHECK(!client.admit(0, changed, 0, rejected));
        changed = transfer;
        --changed.size;
        CHECK(!client.admit(0, changed, 0, rejected));
        const C::SdoRequestId id = admit(client, transfer);
        take(client, 0);
        M::Frame response = reply(static_cast<uint8_t>(0x43 | ((4 - width) << 2)));
        const uint8_t bytes[] = {0x0c, 0x81, 0x42, 0xfe};
        std::memcpy(response.data + 4, bytes, 4);
        CHECK(client.receive(response, 1));
        terminal(client, id, C::SdoOutcome::SUCCESS);
        CHECK(client.result(id)->size == width && client.result(id)->transfer.size == 32);
        CHECK(!std::memcmp(client.result(id)->data, bytes, width));
        CHECK(client.result(id)->effectPossible && !client.result(id)->effectUncertain);
        CHECK(client.node(0)->sdo.present && !client.node(0)->serviceQualification.present);
        CHECK(client.release(id));
        CHECK(!client.admit(0, transfer, 2, rejected));
        CHECK(!client.admit(0, work(), 2, rejected));
        CHECK(!client.authorizeUploadExperiment(0, transfer, 1, 2, 2));
    }
    // Raw capacity is not an ordinary service permission, even on a confirmed channel.
    {
        C::SdoClient client;
        CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work();
        transfer.uploadSize = C::SdoUploadSize::SERVER_INDICATED;
        C::SdoRequestId rejected;
        CHECK(!client.admit(0, transfer, 0, rejected));
        transfer.direction = C::SdoDirection::DOWNLOAD;
        CHECK(!client.admit(0, transfer, 0, rejected));
        transfer.uploadSize = static_cast<C::SdoUploadSize>(255);
        CHECK(!client.admit(0, transfer, 0, rejected));
    }
    for (unsigned malformed = 0; malformed < 3; ++malformed) {
        C::SdoClient client;
        C::SdoTransfer transfer = work(malformed == 0 ? 1 : 4);
        transfer.uploadSize = C::SdoUploadSize::SERVER_INDICATED;
        grantRaw(client, transfer);
        const C::SdoRequestId id = admit(client, transfer);
        take(client, 0);
        CHECK(client.receive(reply(malformed == 0 ? 0x43 : malformed == 1 ? 0x42 : 0x4e), 1));
        terminal(client, id, C::SdoOutcome::CLIENT_ABORT);
        CHECK(client.result(id)->size == 0 && client.result(id)->replyValid);
        CHECK(client.result(id)->abortCode == (malformed == 0 ? 0x06070012u : 0x05040001u));
        CHECK(client.result(id)->effectUncertain && client.unresolved(0));
    }
    const uint8_t bytes[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    for (unsigned form = 0; form < 6; ++form) {
        C::SdoClient client;
        C::SdoTransfer transfer = work(8);
        transfer.uploadSize = C::SdoUploadSize::SERVER_INDICATED;
        grantRaw(client, transfer);
        const C::SdoRequestId id = admit(client, transfer);
        take(client, 0);
        M::Frame initial = reply(form == 1 || form == 3 || form == 5 ? 0x40 : 0x41);
        initial.data[4] = form == 2 ? 9 : form == 4 ? 5 : 4;
        CHECK(client.receive(initial, 1));
        if (form == 2) {
            terminal(client, id, C::SdoOutcome::CLIENT_ABORT);
            CHECK(client.result(id)->abortCode == 0x06070012u);
        } else {
            CHECK(take(client, 2).data[0] == 0x60);
            if (form == 3) {
                CHECK(client.receive(segment(0x00, bytes, 7), 3));
                CHECK(take(client, 4).data[0] == 0x70);
                CHECK(client.receive(segment(0x1b, bytes + 7, 2), 5));
            } else {
                CHECK(client.receive(segment(form == 5 ? 0x17 : 0x07, bytes, 4), 3));
            }
            terminal(client, id, form < 2 ? C::SdoOutcome::SUCCESS : C::SdoOutcome::CLIENT_ABORT);
            if (form < 2) {
                CHECK(client.result(id)->size == 4 && !std::memcmp(client.result(id)->data, bytes, 4));
                CHECK(!client.unresolved(0) && !client.node(0)->serviceQualification.present);
            } else {
                CHECK(client.result(id)->size == 0 && client.result(id)->effectUncertain);
                CHECK(client.result(id)->abortCode == (form == 3 ? 0x06070012u :
                                                       form == 4 ? 0x06070013u : 0x05030000u));
            }
        }
    }
    for (unsigned phase = 0; phase < 3; ++phase) {
        C::SdoClient client;
        C::SdoTransfer transfer = work(8);
        transfer.uploadSize = C::SdoUploadSize::SERVER_INDICATED;
        grantRaw(client, transfer);
        const C::SdoRequestId id = admit(client, transfer);
        if (phase) take(client, 0);
        if (phase == 2) {
            M::Frame initial = reply(0x41);
            initial.data[4] = 4;
            CHECK(client.receive(initial, 1));
            take(client, 2);
        }
        CHECK(client.cancel(id, 3));
        terminal(client, id, C::SdoOutcome::CANCELLED);
        CHECK(client.result(id)->size == 0 && client.result(id)->effectUncertain == (phase != 0));
        CHECK(client.unresolved(0) == (phase != 0));
    }
}

void segmentedUploads() {
    const uint8_t bytes[32] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,
                              17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32};
    for (uint8_t size = 1; size <= 32; ++size) {
        for (unsigned indicated = 0; indicated < 2; ++indicated) {
            C::SdoClient client; CHECK(client.configure(0, route(), true, true));
            const C::SdoRequestId id = admit(client, work(size));
            CHECK(take(client, 0).data[0] == 0x40);
            M::Frame initial = reply(indicated ? 0x41 : 0x40);
            initial.data[4] = indicated ? size : 0xa5;
            initial.data[5] = indicated ? 0 : 0x5a;
            CHECK(client.receive(initial, 1)); CHECK(!client.result(id));
            unsigned offset = 0, number = 0; uint64_t now = 2;
            while (offset < size) {
                const M::Frame request = take(client, now++);
                CHECK(request.data[0] == (number % 2 == 0 ? 0x60 : 0x70));
                for (unsigned i = 1; i < 8; ++i) CHECK(request.data[i] == 0);
                const unsigned count = size - offset < 7 ? size - offset : 7;
                const bool last = offset + count == size;
                const uint8_t command = static_cast<uint8_t>((number % 2 ? 0x10 : 0) | ((7 - count) << 1) | (last ? 1 : 0));
                CHECK(client.receive(segment(command, bytes + offset, count), now++));
                offset += count; ++number;
                if (!last) CHECK(!client.result(id));
            }
            terminal(client, id, C::SdoOutcome::SUCCESS);
            CHECK(client.result(id)->size == size && std::memcmp(client.result(id)->data, bytes, size) == 0);
            CHECK(!client.unresolved(0));
        }
    }
    // Valid short nonfinal segments exercise toggling within a two-byte scalar.
    C::SdoClient client; CHECK(client.configure(0, route(), true, true));
    const C::SdoRequestId id = admit(client, work(2));
    take(client, 0); M::Frame initial = reply(0x41); initial.data[4] = 2;
    CHECK(client.receive(initial, 1)); CHECK(take(client, 2).data[0] == 0x60);
    const uint8_t low = 0x34, high = 0x12;
    CHECK(client.receive(segment(0x0c, &low, 1), 3)); CHECK(!client.result(id));
    CHECK(take(client, 4).data[0] == 0x70);
    CHECK(client.receive(segment(0x1d, &high, 1), 5));
    terminal(client, id, C::SdoOutcome::SUCCESS);
    CHECK(client.result(id)->size == 2 && client.result(id)->data[0] == 0x34 && client.result(id)->data[1] == 0x12);
}

void segmentedDownloads() {
    for (uint8_t size = 5; size <= 32; ++size) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(size, true);
        const C::SdoRequestId id = admit(client, transfer);
        std::memset(transfer.data, 0, sizeof transfer.data);
        const M::Frame initial = take(client, 0);
        CHECK(initial.data[0] == 0x21 && initial.data[4] == size);
        CHECK(initial.data[5] == 0 && initial.data[6] == 0 && initial.data[7] == 0);
        CHECK(client.receive(reply(0x60), 1)); CHECK(!client.result(id));
        unsigned offset = 0, number = 0; uint64_t now = 2;
        while (offset < size) {
            const M::Frame request = take(client, now++);
            const unsigned count = size - offset < 7 ? size - offset : 7;
            const bool last = offset + count == size;
            const uint8_t command = static_cast<uint8_t>((number % 2 ? 0x10 : 0) | ((7 - count) << 1) | (last ? 1 : 0));
            CHECK(request.data[0] == command);
            for (unsigned i = 0; i < count; ++i) CHECK(request.data[i + 1] == offset + i + 1);
            CHECK(!client.result(id));
            CHECK(client.receive(reply(number % 2 ? 0x30 : 0x20), now++));
            offset += count; ++number;
            if (!last) CHECK(!client.result(id));
        }
        terminal(client, id, C::SdoOutcome::SUCCESS);
        CHECK(client.result(id)->protocolAcknowledged && !client.result(id)->effectUncertain);
    }
}

void abortWhileStaged() {
    const uint8_t bytes[] = {1,2,3,4,5,6,7};
    for (unsigned download = 0; download < 2; ++download) {
        for (unsigned progressed = 0; progressed < 2; ++progressed) {
            C::SdoClient client; CHECK(client.configure(0, route(), true, true));
            CHECK(client.configure(1, route(2), true, true));
            const C::SdoRequestId id = admit(client, work(16, download != 0));
            const C::SdoRequestId other = admit(client, work(2, false, 2), 1);
            take(client, 0); take(client, 0, 1);
            M::Frame initial = reply(download ? 0x60 : 0x41); initial.data[4] = 16;
            CHECK(client.receive(initial, 1));
            if (progressed) {
                take(client, 2);
                CHECK(client.receive(download ? reply(0x20) : segment(0x00, bytes, 7), 3));
            }
            CHECK(client.port(0)->queueOccupied);
            const StackFrame staged = client.port(0)->queued;
            M::Frame aborted = reply(0x80);
            aborted.data[4] = 0x67; aborted.data[5] = 0x45;
            aborted.data[6] = 0x23; aborted.data[7] = 0xf1;
            M::Frame wrong = aborted; ++wrong.data[3];
            CHECK(!client.receive(wrong, 4)); CHECK(!client.result(id));
            CHECK(client.port(0)->queueOccupied && client.port(0)->queued.ident == staged.ident);
            CHECK(std::memcmp(client.port(0)->queued.data, staged.data, 8) == 0);
            // A server may abort while waiting for a segment still in our local queue.
            CHECK(client.receive(aborted, 5)); terminal(client, id, C::SdoOutcome::SERVER_ABORT);
            const C::SdoCompletion saved = *client.result(id);
            CHECK(saved.abortValid && saved.abortCode == 0xf1234567u);
            CHECK(saved.replyValid && sameFrame(saved.reply, aborted));
            // A staged next segment means the abort answers no single confirmed frame, so this
            // abort quarantines. matchedAbortNeedsACleanChannel pins the open case.
            CHECK(saved.transmissionPossible && saved.effectUncertain && client.unresolved(0));
            CHECK(!saved.protocolAcknowledged && !saved.clientAbortQueued);
            CHECK(!client.port(0)->queueOccupied);
            CHECK(!client.unresolved(1));
            CHECK(client.receive(reply(0x4b, 2), 6)); terminal(client, other, C::SdoOutcome::SUCCESS);
            M::Frame output = reply(0xa5); const M::Frame before = output;
            C::SdoTxId tx; tx.frame = 91; const C::SdoTxId beforeTx = tx;
            CHECK(!client.nextTx(0, 7, output, tx));
            CHECK(sameFrame(output, before) && sameTx(tx, beforeTx));
            CHECK(client.service(10000));
            CHECK(client.result(id)->outcome == saved.outcome && client.result(id)->completedUs == saved.completedUs);
            CHECK(client.release(id)); C::SdoRequestId next;
            CHECK(!client.admit(0, work(), 10000, next));
        }
    }
    // Before the initial handoff, a matching abort cannot belong to this request.
    C::SdoClient client; CHECK(client.configure(0, route(), true, true));
    const C::SdoRequestId id = admit(client, work(8));
    CHECK(client.service(0)); CHECK(!client.receive(reply(0x80), 1));
    terminal(client, id, C::SdoOutcome::CORRELATION_LOST);
    CHECK(!client.port(0)->queueOccupied && !client.result(id)->transmissionPossible);
    CHECK(client.unresolved(0));
}

void confirmationAfterReply() {
    const uint8_t bytes[] = {1,2,3,4,5,6,7};
    for (unsigned download = 0; download < 2; ++download) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work(8, download != 0));
        C::SdoTxId first; take(client, 0, 0, &first);
        M::Frame initial = reply(download ? 0x60 : 0x41); initial.data[4] = 8;
        CHECK(client.receive(initial, 1)); CHECK(!client.result(id));
        // Controller reports can arrive after the peer's reply, before the next handoff.
        CHECK(client.confirmTx(first, 2));
        C::SdoTxId second; take(client, 3, 0, &second);
        CHECK(!client.confirmTx(first, 3));
        CHECK(client.receive(download ? reply(0x20) : segment(0x00, bytes, 7), 4));
        CHECK(client.confirmTx(second, 5));
        take(client, 6); CHECK(!client.confirmTx(second, 6));
        CHECK(client.receive(download ? reply(0x30) : segment(0x1d, bytes, 1), 7));
        terminal(client, id, C::SdoOutcome::SUCCESS);
        CHECK(client.result(id)->transmissionConfirmed);
    }
}

void malformedAndAbort() {
    const uint32_t codes[] = {0, 0x06020000u, 0x80000000u, 0xf1234567u, 0xffffffffu};
    for (unsigned i = 0; i < sizeof codes / sizeof codes[0]; ++i) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work(2, true)); take(client, 0);
        M::Frame abort = reply(0x80);
        for (unsigned b = 0; b < 4; ++b) abort.data[4 + b] = static_cast<uint8_t>(codes[i] >> (8 * b));
        M::Frame wrong = abort; ++wrong.data[1];
        CHECK(!client.receive(wrong, 1)); CHECK(!client.result(id));
        CHECK(client.receive(abort, 2)); terminal(client, id, C::SdoOutcome::SERVER_ABORT);
        CHECK(client.result(id)->abortValid && client.result(id)->abortCode == codes[i]);
        CHECK(!client.result(id)->protocolAcknowledged && client.result(id)->effectUncertain);
        CHECK(client.result(id)->effectPossible);
    }
    const uint8_t badCommands[] = {0x46, 0x44, 0x4a, 0x50, 0x60};
    for (unsigned i = 0; i < sizeof badCommands; ++i) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work()); take(client, 0);
        CHECK(client.receive(reply(badCommands[i]), 1));
        terminal(client, id, C::SdoOutcome::CLIENT_ABORT);
        CHECK(client.result(id)->size == 0 && client.unresolved(0));
    }
    {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work()); take(client, 0);
        M::Frame wrong = reply(0x4b); ++wrong.data[1];
        CHECK(!client.receive(wrong, 1)); CHECK(!client.result(id));
        wrong = reply(0x4b); ++wrong.data[3];
        CHECK(!client.receive(wrong, 2)); CHECK(!client.result(id));
        // The server's explicit four-byte size conflicts with the reviewed U16.
        CHECK(client.receive(reply(0x43), 3)); terminal(client, id, C::SdoOutcome::CLIENT_ABORT);
        CHECK(client.result(id)->size == 0 && client.unresolved(0));
    }
    for (unsigned fault = 0; fault < 4; ++fault) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work()); take(client, 0);
        M::Frame initial = reply(0x41); initial.data[4] = 2;
        CHECK(client.receive(initial, 1)); take(client, 2);
        const uint8_t bytes[] = {0x34, 0x12, 0x56};
        const uint8_t command = fault == 0 ? 0x1b : fault == 1 ? 0x0d : fault == 2 ? 0x09 : 0x21;
        CHECK(client.receive(segment(command, bytes, fault == 1 ? 1 : fault == 2 ? 3 : 2), 3));
        terminal(client, id, C::SdoOutcome::CLIENT_ABORT);
        const uint32_t expected = fault == 0 ? 0x05030000u : fault == 1 ? 0x06070013u : fault == 2 ? 0x06070012u : 0x05040001u;
        CHECK(client.result(id)->abortValid && client.result(id)->abortCode == expected);
        CHECK(client.result(id)->size == 0 && client.unresolved(0));
    }
    // Matching malformed lengths fail; unrelated frame formats are not stolen.
    C::SdoClient client; CHECK(client.configure(0, route(), true, true));
    const C::SdoRequestId id = admit(client, work()); take(client, 0);
    M::Frame frame = reply(0x4b); frame.extended = true;
    CHECK(!client.receive(frame, 1)); frame.extended = false; frame.rtr = true; frame.payloadLength = 0;
    CHECK(!client.receive(frame, 2)); frame.rtr = false; frame.payloadLength = frame.dlc = 7;
    CHECK(client.receive(frame, 3)); terminal(client, id, C::SdoOutcome::CLIENT_ABORT);
}

void deadlinesAndCancellation() {
    // Measure both clamp directions and the last representable processing tick.
    C::SdoTransfer boundary = work(2, true);
    boundary.responseTimeoutUs = 10;
    boundary.deadlineUs = 97;
    CHECK(C::serviceCutoff(boundary, 82) == 92);
    CHECK(C::serviceCutoff(boundary, 92) == 97);
    CHECK(!C::serviceDeadlineExpired(boundary, 96) && C::serviceDeadlineExpired(boundary, 97));
    boundary.deadlineUs = 0;
    boundary.noDeadline = true;
    CHECK(!C::serviceDeadlineExpired(boundary, UINT64_MAX));
    CHECK(C::serviceCutoff(boundary, UINT64_MAX - 2) == UINT64_MAX);
    {
        C::SdoClient client;
        CHECK(client.configure(0, route(), true, true));
        const auto id = admit(client, boundary, 0, UINT64_MAX - 2);
        CHECK(client.service(UINT64_MAX - 1) && !client.result(id));
        CHECK(client.service(UINT64_MAX));
        terminal(client, id, C::SdoOutcome::TIMEOUT);
        CHECK(!client.result(id)->transmissionPossible);
    }
    // A held adapter handoff shares the queue cutoff across both owners. An actual
    // submission starts the reply interval and changes the write's uncertainty.
    for (unsigned submission = 0; submission != 2; ++submission) {
        const bool submitted = submission != 0;
        C::SdoClient client;
        CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(2, true);
        transfer.noDeadline = true;
        transfer.deadlineUs = 0;
        transfer.responseTimeoutUs = 7;
        const auto id = admit(client, transfer, 0, 1000);
        C::SdoTxId tx;
        take(client, 1002, 0, &tx);
        CHECK(client.holdHandoff(tx));
        if (submitted)
            CHECK(client.noteSubmitted(tx, 1006));
        const uint64_t cutoff = submitted ? 1013 : 1007;
        CHECK(client.service(cutoff - 1) && !client.result(id));
        CHECK(client.service(cutoff));
        terminal(client, id, C::SdoOutcome::TIMEOUT);
        const auto& result = *client.result(id);
        CHECK(result.transfer.noDeadline && result.transfer.deadlineUs == 0);
        CHECK(result.completedUs == cutoff && result.effectUncertain == submitted);
        CHECK(result.transmissionPossible == submitted && !result.protocolAcknowledged);
        CHECK(!client.canTransmit(tx, cutoff) && client.unresolved(0) == submitted);
    }
    // Delayed first service cannot renew the queue budget fixed at admission.
    {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(2, true); transfer.responseTimeoutUs = 5;
        const C::SdoRequestId id = admit(client, transfer);
        CHECK(client.service(4)); CHECK(client.port(0)->queueOccupied);
        M::Frame output = reply(0xa5); const M::Frame before = output;
        C::SdoTxId tx; tx.frame = 91; const C::SdoTxId oldTx = tx;
        CHECK(!client.nextTx(0, 5, output, tx));
        CHECK(sameFrame(output, before) && sameTx(tx, oldTx));
        terminal(client, id, C::SdoOutcome::TIMEOUT);
        CHECK(client.result(id)->queued && !client.result(id)->transmissionPossible);
        CHECK(!client.result(id)->effectPossible && !client.result(id)->effectUncertain);
        CHECK(client.port(0)->handedOff == 0 && !client.port(0)->queueOccupied);
        CHECK(!client.unresolved(0));
    }
    // Retirable software staging never implies transmission; exact queue cutoff wins.
    {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(2, true); transfer.responseTimeoutUs = 5;
        const C::SdoRequestId id = admit(client, transfer);
        CHECK(client.service(0)); CHECK(client.port(0)->queueOccupied);
        CHECK(client.service(5)); terminal(client, id, C::SdoOutcome::TIMEOUT);
        CHECK(client.result(id)->queued && !client.result(id)->transmissionPossible && !client.result(id)->effectUncertain);
        CHECK(!client.result(id)->effectPossible);
        CHECK(!client.unresolved(0));
        M::Frame out = reply(0xa5); C::SdoTxId tx; tx.frame = 91;
        const M::Frame old = out; const C::SdoTxId oldTx = tx;
        CHECK(!client.nextTx(0, 5, out, tx)); CHECK(sameFrame(out, old) && sameTx(tx, oldTx));
    }
    for (unsigned phase = 0; phase < 3; ++phase) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work(2, true));
        if (phase) CHECK(client.service(0));
        if (phase == 2) take(client, 0);
        CHECK(client.cancel(id, 1)); terminal(client, id, C::SdoOutcome::CANCELLED);
        CHECK(client.result(id)->transmissionPossible == (phase == 2));
        CHECK(client.result(id)->effectPossible == (phase == 2));
        CHECK(client.result(id)->effectUncertain == (phase == 2));
        CHECK(client.unresolved(0) == (phase == 2));
        const uint32_t accepted = client.port(0)->accepted;
        CHECK(!client.cancel(id, 2)); CHECK(client.service(10000));
        CHECK(client.port(0)->accepted == accepted);
        CHECK(client.release(id));
        C::SdoRequestId next;
        CHECK(client.admit(0, work(2, true), 10000, next) == (phase != 2));
        if (phase == 2) CHECK(!client.receive(reply(0x60), 10001));
    }
    // Response time begins at possible TX; absent controller ACK cannot stall it.
    {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(2, true); transfer.responseTimeoutUs = 5;
        const C::SdoRequestId id = admit(client, transfer); take(client, 2);
        CHECK(client.service(6)); CHECK(!client.result(id));
        CHECK(!client.receive(reply(0x60), 7)); // Expiry closes the route before callback.
        terminal(client, id, C::SdoOutcome::TIMEOUT);
        CHECK(client.result(id)->effectUncertain && client.unresolved(0));
    }
    // Immutable admission deadline clamps delayed handoff, response and progress.
    {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(); transfer.deadlineUs = 10;
        const C::SdoRequestId id = admit(client, transfer); take(client, 8);
        CHECK(client.service(9)); CHECK(!client.result(id));
        CHECK(!client.cancel(id, 10)); terminal(client, id, C::SdoOutcome::TIMEOUT);
        CHECK(client.result(id)->completedUs == 10);
    }
    {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(); transfer.deadlineUs = 10;
        const C::SdoRequestId id = admit(client, transfer);
        M::Frame out; C::SdoTxId tx;
        CHECK(!client.nextTx(0, 10, out, tx)); terminal(client, id, C::SdoOutcome::TIMEOUT);
        CHECK(!client.result(id)->transmissionPossible && client.port(0)->handedOff == 0);
    }
    {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(10); transfer.deadlineUs = 10;
        const C::SdoRequestId id = admit(client, transfer); take(client, 0);
        M::Frame initial = reply(0x41); initial.data[4] = 10;
        CHECK(client.receive(initial, 1)); take(client, 2);
        const uint8_t bytes[] = {1,2,3,4,5,6,7,8,9,10};
        CHECK(client.receive(segment(0x00, bytes, 7), 8)); take(client, 9);
        // Progress did not renew the immutable overall deadline.
        CHECK(!client.receive(segment(0x19, bytes + 7, 3), 10));
        terminal(client, id, C::SdoOutcome::TIMEOUT);
        CHECK(client.result(id)->size == 0 && client.unresolved(0));
    }
    // Near UINT64_MAX cutoffs use subtraction/clamping; no addition may wrap.
    {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const uint64_t maximum = std::numeric_limits<uint64_t>::max();
        C::SdoTransfer transfer = work(); transfer.deadlineUs = maximum;
        const C::SdoRequestId id = admit(client, transfer, 0, maximum - 2);
        take(client, maximum - 2); CHECK(client.service(maximum - 1)); CHECK(!client.result(id));
        CHECK(client.service(maximum)); terminal(client, id, C::SdoOutcome::TIMEOUT);
        CHECK(!client.service(maximum - 1));
    }
}

void unsupportedAndEffects() {
    for (unsigned reviewed = 0; reviewed < 2; ++reviewed) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(); transfer.allowSegmentedUpload = false;
        transfer.readEffect = reviewed ? C::SdoReadEffect::REVIEWED_NON_CHANGING : C::SdoReadEffect::UNQUALIFIED;
        const C::SdoRequestId id = admit(client, transfer); take(client, 0);
        M::Frame initial = reply(0x41); initial.data[4] = 2;
        CHECK(client.receive(initial, 1)); terminal(client, id, C::SdoOutcome::UNSUPPORTED);
        const C::SdoCompletion saved = *client.result(id);
        CHECK(saved.transmissionPossible && saved.effectUncertain == !reviewed && saved.clientAbortQueued);
        CHECK(saved.effectPossible == !reviewed);
        CHECK(saved.abortValid && saved.abortCode == 0x06010000u && client.unresolved(0));
        // Adapter-owned output storage is forbidden, even for a cleanup frame.
        M::Frame& overlapping = const_cast<M::Frame&>(client.result(id)->reply);
        C::SdoTxId unchanged; unchanged.frame = 91;
        const C::SdoTxId old = unchanged;
        CHECK(!client.nextTx(0, 2, overlapping, unchanged));
        CHECK(sameFrame(client.result(id)->reply, saved.reply) && sameTx(unchanged, old));
        CHECK(client.release(id)); // Cleanup and quarantine outlive retained-result release.
        const M::Frame abort = take(client, 2);
        const uint8_t literal[] = {0x80, 0x41, 0x60, 0, 0, 0, 1, 6};
        CHECK(std::memcmp(abort.data, literal, sizeof literal) == 0);
        C::SdoRequestId next; CHECK(!client.admit(0, work(), 3, next));
        CHECK(client.service(100000)); CHECK(client.unresolved(0));
    }
    for (unsigned overallClamps = 0; overallClamps < 2; ++overallClamps) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work(); transfer.allowSegmentedUpload = false;
        transfer.deadlineUs = overallClamps ? 3 : 100;
        transfer.responseTimeoutUs = 3;
        const C::SdoRequestId id = admit(client, transfer); take(client, 0);
        M::Frame initial = reply(0x41); initial.data[4] = 2;
        CHECK(client.receive(initial, 1)); terminal(client, id, C::SdoOutcome::UNSUPPORTED);
        CHECK(client.result(id)->clientAbortQueued && client.port(0)->queueOccupied);
        CHECK(client.release(id));
        const uint64_t expiry = overallClamps ? 3 : 4;
        M::Frame sentinel = reply(0xa5); const M::Frame old = sentinel;
        C::SdoTxId tx; tx.frame = 99; const C::SdoTxId oldTx = tx;
        CHECK(!client.nextTx(0, expiry, sentinel, tx));
        CHECK(sameFrame(sentinel, old) && sameTx(tx, oldTx));
        CHECK(!client.port(0)->queueOccupied && client.port(0)->handedOff == 1);
        CHECK(client.unresolved(0));
        C::SdoRequestId refused; CHECK(!client.admit(0, work(), expiry, refused));
    }
    for (unsigned reviewed = 0; reviewed < 2; ++reviewed) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work();
        transfer.readEffect = reviewed ? C::SdoReadEffect::REVIEWED_NON_CHANGING : C::SdoReadEffect::UNQUALIFIED;
        const C::SdoRequestId id = admit(client, transfer); take(client, 0);
        CHECK(client.cancel(id, 1)); terminal(client, id, C::SdoOutcome::CANCELLED);
        CHECK(client.result(id)->effectPossible == !reviewed);
        CHECK(client.result(id)->effectUncertain == !reviewed);
        CHECK(client.unresolved(0)); // Harmless effect does not establish wire freshness.
    }
    // Only an explicit reviewed non-changing bootstrap upload can confirm a route.
    C::SdoClient client; CHECK(client.configure(0, route(), false, true));
    C::SdoRequestId id;
    CHECK(!client.admit(0, work(), 0, id));
    CHECK(!client.admit(0, work(2, true), 0, id));
    C::SdoTransfer transfer = work(); transfer.readEffect = C::SdoReadEffect::REVIEWED_NON_CHANGING;
    id = admit(client, transfer); take(client, 0);
    CHECK(client.receive(reply(0x4b), 1)); terminal(client, id, C::SdoOutcome::SUCCESS);
    CHECK(!client.result(id)->effectPossible && !client.result(id)->effectUncertain);
    CHECK(client.release(id)); CHECK(client.admit(0, work(2, true), 2, id));
}

// DEC-1. The effect stays possible on every path; only channel admission differs from UNQUALIFIED.
void acceptedUploads() {
    for (unsigned lost = 0; lost < 2; ++lost) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer transfer = work();
        transfer.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
        const C::SdoRequestId id = admit(client, transfer); take(client, 0);
        if (lost) { CHECK(client.service(1000)); terminal(client, id, C::SdoOutcome::TIMEOUT); }
        else { CHECK(client.cancel(id, 1)); terminal(client, id, C::SdoOutcome::CANCELLED); }
        CHECK(client.result(id)->effectPossible && client.result(id)->effectUncertain);
        CHECK(!client.result(id)->protocolAcknowledged && client.unresolved(0));
    }
    // With no network anchor, admission alone keeps acceptance to uploads.
    {
        C::SdoClient client; CHECK(client.configure(0, route(), false, true));
        C::SdoTransfer download = work(2, true);
        download.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
        C::SdoRequestId id;
        CHECK(!client.admit(0, download, 0, id));
        C::SdoTransfer upload = work();
        upload.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
        CHECK(client.checkAdmission(0, upload, 0));
    }
    // Each receive-time representation confirms the route. Contract change (bounds qualification,
    // decided from the 2026-11-03 S2 soaks): an ingress interval starting strictly after the
    // handoff now qualifies ordinary work as an exact capture does, aged from its lower bound.
    // Unknown time still qualifies nothing. network_receive_time_test covers the refusals.
    enum { UNKNOWN_TIME, EXACT_TIME, INTERVAL_TIME };
    for (unsigned known = UNKNOWN_TIME; known <= INTERVAL_TIME; ++known) {
        C::SdoClient client; CHECK(client.configure(0, route(), false, true));
        C::NetworkRoute network;
        network.binding = route().binding;
        network.generation = 1;
        network.heartbeatId = 0x701;
        network.emcyId = 0x81;
        CHECK(client.configureNetwork(0, network, C::NetworkObserver(), 0));
        C::SdoTransfer accepted = work();
        accepted.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
        // Nothing else starts on an unconfirmed route. Acceptance covers an upload, never a download.
        C::SdoRequestId id;
        CHECK(!client.admit(0, work(), 0, id));
        CHECK(!client.admit(0, work(2, true), 0, id));
        C::SdoTransfer bad = accepted; bad.direction = C::SdoDirection::DOWNLOAD;
        CHECK(!client.admit(0, bad, 0, id));
        bad = accepted; bad.readEffect = static_cast<C::SdoReadEffect>(3);
        CHECK(!client.admit(0, bad, 0, id));
        bad = accepted; bad.uploadSize = C::SdoUploadSize::SERVER_INDICATED; bad.size = 4;
        CHECK(!client.admit(0, bad, 0, id));
        CHECK(client.port(0)->handedOff == 0);
        id = admit(client, accepted);
        const M::Frame request = take(client, 0);
        const uint8_t upload[8] = {0x40, 0x41, 0x60, 0, 0, 0, 0, 0};
        CHECK(request.id == 0x601 && std::memcmp(request.data, upload, 8) == 0);
        M::Frame answer = reply(0x4b); answer.data[4] = 0x37; answer.data[5] = 0x80;
        CHECK(known == EXACT_TIME      ? client.receive(answer, 1, 1)
              : known == INTERVAL_TIME ? client.receive(answer, 1, 1, 1)
                                       : client.receive(answer, 1));
        terminal(client, id, C::SdoOutcome::SUCCESS);
        CHECK(client.result(id)->effectPossible && !client.result(id)->effectUncertain);
        CHECK(client.result(id)->size == 2 && client.result(id)->data[0] == 0x37);
        CHECK(client.release(id));
        // Confirmed, which claims no NMT state, heartbeat or other freshness.
        CHECK(client.node(0)->serviceQualification.present && client.node(0)->serviceFromSdo);
        CHECK(!client.node(0)->nmtTime.present && !client.unresolved(0));
        C::ServiceEligibility now;
        CHECK(C::serviceEligibility(*client.node(0), 1, now));
        CHECK(!now.exactNmtKnown && now.probeUpload && !now.pdoTransmit);
        CHECK(now.ordinarySdo == (known != UNKNOWN_TIME));
        CHECK(client.node(0)->serviceQualification.receivedTimeKnown == (known == EXACT_TIME));
        CHECK(client.node(0)->serviceQualification.receiveBoundsKnown == (known == INTERVAL_TIME));
        C::HeartbeatFreshness heartbeat = C::HeartbeatFreshness::FRESH;
        CHECK(C::heartbeatFreshness(*client.node(0), 1, 1000, heartbeat));
        CHECK(heartbeat == C::HeartbeatFreshness::PRODUCER_UNKNOWN);
        CHECK(client.checkAdmission(0, work(2, true), 1) == (known != UNKNOWN_TIME));
        CHECK(client.checkAdmission(0, work(), 1) == (known != UNKNOWN_TIME));
        CHECK(client.checkAdmission(0, accepted, 1));
        // Once the application's service age passes, ordinary work needs fresh evidence. An accepted
        // upload remains available to obtain it, because confirmation itself was never freshness.
        CHECK(client.setServiceAge(0, 5, 1));
        CHECK(C::serviceEligibility(*client.node(0), 7, now) && !now.ordinarySdo && now.probeUpload);
        CHECK(!client.checkAdmission(0, work(2, true), 7) && !client.checkAdmission(0, work(), 7));
        CHECK(client.checkAdmission(0, accepted, 7));
        // A node observed stopped refuses even the accepted upload.
        M::Frame stopped; stopped.id = 0x701; stopped.dlc = stopped.payloadLength = 1; stopped.data[0] = 4;
        CHECK(client.receive(stopped, 7, 7));
        CHECK(!client.checkAdmission(0, accepted, 7));
    }
}

void channelsAndFailure() {
    // Explicit controller refusal/failure preserves whether a handoff ever occurred.
    for (unsigned handedOff = 0; handedOff < 2; ++handedOff) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work(2, true));
        CHECK(client.service(0)); CHECK(client.port(0)->queueOccupied);
        if (handedOff) take(client, 0);
        CHECK(client.transportFailure(id, 1));
        terminal(client, id, C::SdoOutcome::TRANSPORT_ERROR);
        CHECK(client.result(id)->transmissionPossible == (handedOff != 0));
        CHECK(client.result(id)->effectPossible == (handedOff != 0));
        CHECK(client.result(id)->effectUncertain == (handedOff != 0));
        CHECK(!client.result(id)->protocolAcknowledged && !client.port(0)->queueOccupied);
        CHECK(client.port(0)->handedOff == handedOff);
    }
    C::SdoClient client;
    CHECK(client.configure(0, route(), true, true) && client.configure(1, route(2), true, true));
    const C::SdoRequestId first = admit(client, work(2, true));
    const C::SdoRequestId second = admit(client, work(2, false, 2), 1);
    take(client, 0, 0); C::SdoTxId secondTx; take(client, 0, 1, &secondTx);
    M::Frame heartbeat; heartbeat.id = 0x701; heartbeat.dlc = heartbeat.payloadLength = 1; heartbeat.data[0] = 5;
    CHECK(!client.receive(heartbeat, 1)); // The same receive owner can dispatch it elsewhere.
    M::Frame unrelated = reply(0x4b, 3); CHECK(!client.receive(unrelated, 2));
    CHECK(client.cancel(first, 3)); CHECK(client.unresolved(0) && !client.unresolved(1));
    CHECK(client.receive(reply(0x4b, 2), 4)); terminal(client, second, C::SdoOutcome::SUCCESS);
    CHECK(client.result(first)->outcome == C::SdoOutcome::CANCELLED);
    const C::SdoCompletion saved = *client.result(second);
    CHECK(client.busOff(5));
    // Contract change (W5): bus-off quarantines only possible work. The first route is still
    // unresolved from its cancel. The second finished, but its TX was never reported, so that
    // frame still counts as possible. controllerEventsSamplePossibleWork pins the reported case.
    CHECK(client.unresolved(0) && client.unresolved(1));
    CHECK(client.result(second)->outcome == saved.outcome && client.result(second)->completedUs == saved.completedUs);
    CHECK(!client.confirmTx(secondTx, 6));
    CHECK(!client.busOff(4));
    for (unsigned event = 0; event < 3; ++event) {
        C::SdoClient other; CHECK(other.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(other, work(2, true)); take(other, 0);
        if (event == 0) CHECK(other.busOff(1));
        else if (event == 1) CHECK(other.reboot(1, 1));
        else CHECK(other.transportFailure(id, 1));
        terminal(other, id, event == 0 ? C::SdoOutcome::BUS_OFF : event == 1 ? C::SdoOutcome::REBOOT : C::SdoOutcome::TRANSPORT_ERROR);
        CHECK(other.result(id)->effectUncertain && other.unresolved(0));
        const uint32_t accepted = other.port(0)->accepted;
        CHECK(other.release(id)); CHECK(other.service(10000));
        C::SdoRequestId refused; CHECK(!other.admit(0, work(2, true), 10000, refused));
        CHECK(other.port(0)->accepted == accepted);
    }
    // Reboot only invalidates that node, even when another node is active.
    C::SdoClient rebooted;
    CHECK(rebooted.configure(0, route(), true, true) && rebooted.configure(1, route(2), true, true));
    const C::SdoRequestId one = admit(rebooted, work());
    const C::SdoRequestId two = admit(rebooted, work(2, false, 2), 1);
    take(rebooted, 0, 0); take(rebooted, 0, 1);
    CHECK(rebooted.reboot(1, 1)); terminal(rebooted, one, C::SdoOutcome::REBOOT);
    CHECK(!rebooted.unresolved(1)); CHECK(rebooted.receive(reply(0x4b, 2), 2));
    terminal(rebooted, two, C::SdoOutcome::SUCCESS);
    CHECK(!rebooted.reboot(0, 3) && !rebooted.reboot(128, 3));

    // Synthetic CANopen routes serve the same node through two explicit channels.
    // Node reboot invalidates both; neither route derives node identity from COB-ID bits.
    C::SdoClient sameNode;
    C::SdoChannel custom = route();
    custom.binding.logicalAxisId = 1001;
    custom.binding.endpoint.channel = 1;
    custom.clientToServerId = 0x321;
    custom.serverToClientId = 0x456;
    CHECK(sameNode.configure(0, route(), true, true));
    CHECK(sameNode.configure(1, custom, true, true));
    const C::SdoRequestId primary = admit(sameNode, work());
    C::SdoTransfer customWork = work(); customWork.channel = custom;
    const C::SdoRequestId alternate = admit(sameNode, customWork, 1);
    CHECK(take(sameNode, 0, 0).id == 0x601);
    CHECK(take(sameNode, 0, 1).id == 0x321);
    CHECK(sameNode.reboot(1, 1));
    terminal(sameNode, primary, C::SdoOutcome::REBOOT);
    terminal(sameNode, alternate, C::SdoOutcome::REBOOT);
    CHECK(sameNode.unresolved(0) && sameNode.unresolved(1));
    CHECK(sameNode.result(alternate)->transfer.channel.binding.endpoint.address == 1);
    CHECK(sameNode.result(alternate)->transfer.channel.binding.endpoint.channel == 1);
    CHECK(sameNode.result(alternate)->transfer.channel.serverToClientId == 0x456);

    // A successful release permits fresh local work, but old handoff reports are stale.
    C::SdoClient reused; CHECK(reused.configure(0, route(), true, true));
    C::SdoRequestId old = admit(reused, work()); C::SdoTxId oldTx; take(reused, 0, 0, &oldTx);
    CHECK(reused.receive(reply(0x4b), 1)); CHECK(reused.release(old));
    const C::SdoRequestId fresh = admit(reused, work(), 0, 2);
    CHECK(fresh.generation != old.generation);
    CHECK(!reused.result(old) && !reused.release(old) && !reused.cancel(old, 2));
    CHECK(!reused.confirmTx(oldTx, 2));
    take(reused, 2);
    CHECK(!reused.service(1) && !reused.receive(reply(0x4b), 1));
    CHECK(!reused.result(fresh));
    CHECK(reused.receive(reply(0x4b), 3)); terminal(reused, fresh, C::SdoOutcome::SUCCESS);
}
void outerQueueDeadline() {
    C::SdoClient client;
    CHECK(client.configure(0, route(), true, true));
    const C::SdoTransfer transfer = work();
    CHECK(client.channel(0) && !client.channel(1));
    CHECK(client.checkAdmission(0, transfer, 0));
    C::SdoRequestId id;
    id.generation = 77;
    CHECK(!client.admit(0, transfer, 0, id, 0) && id.generation == 77);
    CHECK(client.admit(0, transfer, 0, id, 5));
    CHECK(client.checkAdmission(0, transfer, 0)); // Policy check deliberately ignores occupancy.
    C::SdoRequestId refused;
    refused.generation = 99;
    CHECK(!client.admit(0, transfer, 0, refused, 5) && refused.generation == 99);
    CHECK(client.service(4) && !client.result(id));
    CHECK(client.service(5));
    const C::SdoCompletion* e = client.result(id);
    CHECK(e && e->outcome == C::SdoOutcome::TIMEOUT && !e->transmissionPossible);
    CHECK(e->admittedUs == 0 && e->completedUs == 5 && e->transfer.responseTimeoutUs == 1000 &&
          e->transfer.deadlineUs == transfer.deadlineUs && !e->effectPossible);
    CHECK(client.release(id) && !client.unresolved(0));
    CHECK(client.checkAdmission(0, transfer, 5));
    CHECK(!client.checkAdmission(0, transfer, 4));

    // A looser outer cutoff cannot extend the native first-frame queue interval.
    C::SdoClient native;
    CHECK(native.configure(0, route(), true, true));
    CHECK(native.admit(0, transfer, 0, id, 2000));
    CHECK(native.service(1000));
    CHECK(native.result(id) && native.result(id)->outcome == C::SdoOutcome::TIMEOUT &&
          !native.result(id)->transmissionPossible);
}
// A matched abort leaves the route open only when it answers the one confirmed outstanding frame.
void matchedAbortNeedsACleanChannel() {
    M::Frame absent = reply(0x80);
    const uint8_t code[4] = {0x00, 0x00, 0x02, 0x06};
    std::memcpy(absent.data + 4, code, sizeof code);
    {   // The controller reported the frame, so the abort has the premise of a success.
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work(2, true));
        C::SdoTxId tx; take(client, 0, 0, &tx);
        CHECK(client.confirmTx(tx, 1));
        CHECK(client.receive(absent, 2)); terminal(client, id, C::SdoOutcome::SERVER_ABORT);
        CHECK(client.result(id)->abortCode == 0x06020000u && client.result(id)->effectUncertain);
        CHECK(!client.unresolved(0));
        CHECK(client.release(id));
        C::SdoRequestId next; CHECK(client.admit(0, work(), 2, next));
    }
    {   // The frame is still live in transport: the same bytes quarantine, and a late report
        // retires the frame without rewriting that.
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work(2, true));
        C::SdoTxId tx; take(client, 0, 0, &tx);
        CHECK(client.receive(absent, 1)); terminal(client, id, C::SdoOutcome::SERVER_ABORT);
        CHECK(client.result(id)->abortCode == 0x06020000u && client.result(id)->effectUncertain);
        CHECK(client.unresolved(0));
        CHECK(!client.confirmTx(tx, 2) && client.unresolved(0));
        CHECK(client.release(id));
        C::SdoRequestId next; CHECK(!client.admit(0, work(), 2, next));
    }
    {   // A frame naming another object on a live transfer is retained and does not end it.
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        const C::SdoRequestId id = admit(client, work(2, true));
        C::SdoTxId tx; take(client, 0, 0, &tx);
        CHECK(client.confirmTx(tx, 1));
        M::Frame other = absent; other.data[1] = 0x42;
        CHECK(!client.receive(other, 2)); CHECK(!client.result(id) && !client.unresolved(0));
        CHECK(client.receive(reply(0x60), 3)); terminal(client, id, C::SdoOutcome::SUCCESS);
        CHECK(!client.unresolved(0));
    }
}
// Whatever follows a marker's success withdraws it, so reopenAfterDrain cannot run on a route that
// has since seen contrary evidence. orderedServer here is a fake premise: this proves logic only.
void settledMarkerCannotOutliveContraryEvidence() {
    for (unsigned event = 0; event < 3; ++event) {
        C::SdoClient client; CHECK(client.configure(0, route(), true, true));
        C::SdoTransfer lost = work(2, true); lost.responseTimeoutUs = 5;
        const C::SdoRequestId id = admit(client, lost); take(client, 0);
        CHECK(client.service(5)); terminal(client, id, C::SdoOutcome::TIMEOUT);
        CHECK(client.release(id));
        // Prompt 55: the timeout's cleanup abort must leave and retire before any marker.
        C::SdoTxId abortTx;
        CHECK(take(client, 5, 0, &abortTx).data[0] == 0x80 && client.noteTxRetired(abortTx));
        C::SdoTransfer marker = work(); marker.index = 0x2000;
        marker.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
        marker.allowSegmentedUpload = false;
        C::SdoDrainPremises premises; premises.soleClient = premises.orderedServer = true;
        C::SdoRequestId pending;
        CHECK(client.admitDrain(0, marker, premises, 5, pending, 1000));
        take(client, 5);
        CHECK(client.receive(reply(0x4b, 1, 0x2000), 6));
        CHECK(client.drainSettled(0));
        if (event == 0) CHECK(!client.receive(reply(0x4b, 1, 0x3000), 7)); // Unrecorded stray.
        else if (event == 1) CHECK(client.reportController(C::ControllerState::RECOVERING, 7));
        else CHECK(client.reboot(1, 7));
        CHECK(!client.drainSettled(0) && !client.reopenAfterDrain(0) && client.unresolved(0));
        CHECK(client.requalifications(0) == 0);
    }
}
} // namespace

int main() {
    boundedRawUploads();
    admissionAndRoutes(); expeditedTransfers(); segmentedUploads(); segmentedDownloads();
    if (PAIRED_CHANNELS) abortWhileStaged();
    confirmationAfterReply(); malformedAndAbort();
    deadlinesAndCancellation();
    unsupportedAndEffects();
    acceptedUploads();
    if (PAIRED_CHANNELS) channelsAndFailure();
    outerQueueDeadline();
    matchedAbortNeedsACleanChannel();
    settledMarkerCannotOutliveContraryEvidence();
    std::printf("SDO transfer vectors passed: %u checks\n", checks);
    return 0;
}

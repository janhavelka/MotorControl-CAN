// SPDX-License-Identifier: MIT
// The S2 bench heap plan (examples/s2_bench/BenchHeap.h): largest-first reservation over a
// first-fit multi-region allocator, and the shared record arena's occupancy rules. The region
// model uses the S2 numbers measured with the pinned compiler and the image's map; it is a model of
// first-fit placement, not the SDK's TLSF allocator, so the bench's HEAP line remains the proof.
#include "BenchHeap.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace E = MotorControlCANExample;
namespace {
unsigned checks = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x);                           \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
// First-fit across regions in order, each a bump allocator with a per-block header: what matters
// here is only whether a block finds a region with room left.
struct Regions {
    enum { HEADER = 8, CAPACITY = 4 };
    size_t free[CAPACITY] = {};
    unsigned count = 0, calls = 0;
    size_t order[16] = {};
    alignas(16) static unsigned char pool[8];
    static void* allocate(void* context, size_t, size_t size) {
        Regions& r = *static_cast<Regions*>(context);
        r.order[r.calls++] = size;
        for (unsigned i = 0; i < r.count; ++i)
            if (r.free[i] >= size + HEADER) {
                r.free[i] -= size + HEADER;
                return pool; // Only the outcome is modeled; nothing is stored in these blocks.
            }
        return nullptr;
    }
};
alignas(16) unsigned char Regions::pool[8];
// S2, pinned compiler: BenchRoute 42624, AxisSession 35592, RouteWork 7904; the record arena is the
// largest of RawEvidence 22560, PdoExperiment 23688 and the D, K and H records (at most 10168).
enum : size_t { ROUTE = 42624, SESSION = 35592, WORK = 7904, ARENA = 23688, RAW = 22560, PDO = 23688 };
// The S2 image's map: the heap region after .bss is 0x3FFFC000 - 0x3FFDDC20 = 123872 bytes, the
// startup-stack block 0x3FFFC000..0x3FFFFA10 is 14864; about 10 KB of the first goes to the SDK's own
// allocations before the bench's first request (2026-11-09: 59360 free after route and one session).
enum : size_t { FIRST = 123872, STACK_BLOCK = 14864, EARLY = 10356 };

void largestFirstOrderAndRefusals() {
    E::BenchBlock blocks[5];
    const size_t sizes[5] = {ROUTE, SESSION, SESSION, ARENA, WORK};
    // Caller order differs from size order: the allocator must still see the largest first.
    const unsigned caller[5] = {4, 3, 1, 0, 2};
    for (unsigned i = 0; i < 5; ++i) {
        blocks[i].size = sizes[caller[i]];
        blocks[i].alignment = 8;
    }
    Regions r;
    r.count = 1;
    r.free[0] = 1000000;
    E::BenchAllocator a;
    a.context = &r;
    a.allocate = Regions::allocate;
    CHECK(E::reserveLargestFirst(a, blocks, 5) == 0x1f);
    CHECK(r.calls == 5 && r.order[0] == ROUTE && r.order[1] == SESSION && r.order[2] == SESSION &&
          r.order[3] == ARENA && r.order[4] == WORK);
    for (unsigned i = 0; i < 5; ++i)
        CHECK(blocks[i].memory != nullptr);
    // A refused block stays null and the smaller ones are still tried.
    Regions small;
    small.count = 2;
    small.free[0] = 40000; // Too small for the route; holds a session.
    small.free[1] = 24000; // Holds the arena.
    a.context = &small;
    E::BenchBlock two[3];
    two[0].size = ROUTE;
    two[1].size = SESSION;
    two[2].size = ARENA;
    CHECK(E::reserveLargestFirst(a, two, 3) == 0x6);
    CHECK(!two[0].memory && two[1].memory && two[2].memory && small.calls == 3);
    // No allocator, too many blocks or a zero size grant nothing and call nothing.
    E::BenchAllocator none;
    CHECK(E::reserveLargestFirst(none, blocks, 5) == 0);
    E::BenchBlock zero[1];
    small.calls = 0;
    CHECK(E::reserveLargestFirst(a, zero, 1) == 0 && small.calls == 0);
}

// The 2026-11-09 failure, modeled: with RawEvidence and PdoExperiment in .bss, the first region
// holds the route and one session but not the second, in any order; with them moved into the arena,
// the whole reservation fits and leaves room for the lazy soak, watch and capture.
void s2RegionModel() {
    E::BenchAllocator a;
    a.allocate = Regions::allocate;
    {
        Regions head;
        head.count = 2;
        head.free[0] = FIRST - EARLY;
        head.free[1] = STACK_BLOCK;
        a.context = &head;
        E::BenchBlock blocks[3];
        blocks[0].size = ROUTE;
        blocks[1].size = blocks[2].size = SESSION;
        CHECK(E::reserveLargestFirst(a, blocks, 3) == 0x3); // The second session is refused.
    }
    {
        Regions plan;
        plan.count = 2;
        plan.free[0] = FIRST + RAW + PDO - EARLY;
        plan.free[1] = STACK_BLOCK;
        a.context = &plan;
        E::BenchBlock blocks[5];
        const size_t sizes[5] = {ROUTE, SESSION, SESSION, ARENA, WORK};
        for (unsigned i = 0; i < 5; ++i)
            blocks[i].size = sizes[i];
        CHECK(E::reserveLargestFirst(a, blocks, 5) == 0x1f);
        // What the lazy soak (11008), capture (7608) and watch (5152) then find.
        CHECK(plan.free[0] + plan.free[1] >= 11008 + 7608 + 5152 + 3 * Regions::HEADER);
    }
}

// The 2026-11-15 console refusal: the 6664-byte device consumed the only extent
// large enough for the new 9824-byte console. Observed region maxima are arranged
// in a first-fit order reproducing the refusal; this model proves no SDK priority.
void s2ConsoleRegionModel() {
    const size_t sizes[3] = {6664, 9824, 2552}; // Device, console, wrapper: S2 ELF sizes.
    E::BenchAllocator allocator;
    allocator.allocate = Regions::allocate;
    Regions original;
    original.count = 3;
    original.free[0] = 12864;
    original.free[1] = 7780;
    original.free[2] = 3276;
    Regions descending = original;
    CHECK(Regions::allocate(&original, 8, sizes[0]));
    CHECK(!Regions::allocate(&original, 8, sizes[1]));
    CHECK(Regions::allocate(&original, 8, sizes[2]));
    allocator.context = &descending;
    E::BenchBlock blocks[3];
    for (unsigned i = 0; i < 3; ++i) {
        blocks[i].size = sizes[i];
        blocks[i].alignment = 8;
    }
    CHECK(E::reserveLargestFirst(allocator, blocks, 3) == 0x7);
    CHECK(descending.calls == 3 && descending.order[0] == sizes[1] &&
          descending.order[1] == sizes[0] && descending.order[2] == sizes[2]);
    // A genuinely insufficient heap still refuses the console, and preserves
    // each smaller grant for the caller's unchanged all-or-none cleanup.
    Regions small;
    small.count = 2;
    small.free[0] = 7000;
    small.free[1] = 2700;
    allocator.context = &small;
    CHECK(E::reserveLargestFirst(allocator, blocks, 3) == 0x5);
    CHECK(blocks[0].memory && !blocks[1].memory && blocks[2].memory && small.calls == 3);
}

// Preserve the 128-record failure above. The 80-record console saves 1152 bytes;
// if that saving extends the constrained post-console extent, both 3856-byte
// axes fit. The SDK's actual placement still requires the bench HEAP check.
void s2TwoAxisConsoleModel() {
    const size_t console80 = 8672, device = 6664, wrapper = 2552, axis = 3856;
    Regions before;
    before.count = 3;
    before.free[0] = 12864;
    before.free[1] = 7780;
    before.free[2] = 3276;
    E::BenchAllocator allocator;
    allocator.context = &before;
    allocator.allocate = Regions::allocate;
    E::BenchBlock blocks[3];
    const size_t sizes[3] = {device, console80, wrapper};
    for (unsigned i = 0; i < 3; ++i) {
        blocks[i].size = sizes[i];
        blocks[i].alignment = 8;
    }
    CHECK(E::reserveLargestFirst(allocator, blocks, 3) == 0x7);
    CHECK(before.order[0] == console80 && before.order[1] == device && before.order[2] == wrapper);
    Regions oldConsole;
    oldConsole.count = 4;
    oldConsole.free[0] = 4436;
    oldConsole.free[1] = 3016;
    oldConsole.free[2] = 1112;
    oldConsole.free[3] = 720;
    Regions smallerConsole = oldConsole;
    smallerConsole.free[1] += (128 - 80) * 24;
    CHECK(Regions::allocate(&oldConsole, 8, axis));
    CHECK(!Regions::allocate(&oldConsole, 8, axis));
    CHECK(Regions::allocate(&smallerConsole, 8, axis));
    CHECK(Regions::allocate(&smallerConsole, 8, axis));
}

// 2026-12-05, HM5: two console velocity armings (TB1, TB2) after `o`, each placing ProbeMotion (7,448 bytes),
// BenchAxis (3,104) and AxisRecords (1,408). HEAP lines on that image with no route run before `o`: 27,312 bytes
// free with a largest block of 13,824 after `o`, 15,340 and 7,680 after TB1, 3,368 and 1,280 after TB2. These
// are measurements; the checks below are arithmetic on them, not a model of TLSF placement.
void s2RouteWorkArmingModel() {
    enum : size_t { HEADER = 4, MOTION = 7448, AXIS = 3104, RECORDS = 1408, WORK = 9408, MOTION_CLASS = 7680 };
    const size_t freeAfterOpen = 27312, freeAfterFirst = 15340, freeAfterSecond = 3368;
    const size_t largestAfterOpen = 13824, largestAfterFirst = 7680, largestAfterSecond = 1280;
    // Each measured step is exactly one arming: its three blocks, each with TLSF's 4-byte block header.
    const size_t arming = MOTION + AXIS + RECORDS + 3 * HEADER;
    CHECK(arming == 11972 && freeAfterOpen - freeAfterFirst == arming && freeAfterFirst - freeAfterSecond == arming);
    // The motion object, an arming's largest block, needs a free block of TLSF class 7,680 or above (main.cpp's
    // static_assert): there was one before each arming, and none is left after both.
    CHECK(MOTION + 24 <= MOTION_CLASS && largestAfterOpen >= MOTION_CLASS && largestAfterFirst >= MOTION_CLASS &&
          largestAfterSecond < MOTION_CLASS);
    // RouteWork held from a limits snapshot before `o`, as until 2026-12-05: whatever the layout, at most this much
    // is free after `o`, and after the first arming less is left in total than the second needs.
    const size_t heldAfterOpen = freeAfterOpen - (WORK + HEADER);
    CHECK(heldAfterOpen >= arming && heldAfterOpen - arming < arming);
    // Given back once the snapshot's record is released (BenchRoute::detachWork), with nothing else allocated after
    // it: the freed block merges with its free neighbours, as TLSF does on free, and `o` meets the heap a fresh boot
    // gives it, so the measured sequence above applies. Only the HEAP lines after `o`, TB1 and TB2 confirm the merge.
    CHECK(freeAfterOpen >= 2 * arming && heldAfterOpen < 2 * arming);
}

struct Counted {
    static unsigned built, destroyed;
    unsigned value;
    explicit Counted(unsigned v) : value(v) { ++built; }
    ~Counted() { ++destroyed; }
};
unsigned Counted::built = 0, Counted::destroyed = 0;
struct Other {
    static unsigned destroyed;
    char bytes[24] = {};
    ~Other() { ++destroyed; }
};
unsigned Other::destroyed = 0;
struct Large {
    char bytes[128];
};

void arenaOccupancy() {
    alignas(16) static unsigned char memory[64];
    E::BenchArena empty;
    CHECK(!empty.acquire<Counted>(1, true, 5u) && empty.kind() == 0 && empty.capacity() == 0);
    E::BenchArena misaligned;
    misaligned.adopt(memory + 1, sizeof memory - 1);
    CHECK(!misaligned.acquire<Counted>(1, true, 5u) && misaligned.kind() == 0);
    E::BenchArena arena;
    arena.adopt(memory, sizeof memory);
    arena.adopt(nullptr, 0); // Adopted once: a later call changes nothing.
    CHECK(arena.capacity() == sizeof memory);
    CHECK(!arena.acquire<Counted>(0, true, 1u)); // Kind zero means none.
    CHECK(!arena.acquire<Large>(3, true));       // Larger than the block.
    Counted* first = arena.acquire<Counted>(1, true, 7u);
    CHECK(first && first->value == 7 && Counted::built == 1 && arena.kind() == 1);
    // The same kind returns the same occupant without constructing it again.
    CHECK(arena.acquire<Counted>(1, false, 9u) == first && first->value == 7 && Counted::built == 1);
    CHECK(arena.get<Counted>(1) == first && !arena.get<Other>(2) && !arena.get<Counted>(0));
    // An occupant that holds a record is never replaced.
    CHECK(!arena.acquire<Other>(2, false) && arena.kind() == 1 && Counted::destroyed == 0);
    // An idle one is destroyed first, then the new kind takes the block.
    Other* second = arena.acquire<Other>(2, true);
    CHECK(second && arena.kind() == 2 && Counted::destroyed == 1 && !arena.get<Counted>(1));
    CHECK(static_cast<void*>(second) == static_cast<void*>(memory));
    Counted* third = arena.acquire<Counted>(1, true, 3u);
    CHECK(third && third->value == 3 && Other::destroyed == 1 && Counted::built == 2);
    // clear refuses a held occupant, destroys an idle one once, and lets the same kind be rebuilt.
    CHECK(!arena.clear(false) && arena.kind() == 1 && Counted::destroyed == 1);
    CHECK(arena.clear(true) && arena.kind() == 0 && Counted::destroyed == 2 && !arena.get<Counted>(1));
    CHECK(arena.clear(false) && Counted::destroyed == 2); // Empty: nothing held, nothing destroyed.
    Counted* rebuilt = arena.acquire<Counted>(1, false, 8u);
    CHECK(rebuilt && rebuilt->value == 8 && Counted::built == 3 && arena.kind() == 1);
}
} // namespace
// The bench places an experiment plan in the arena's tail (spare) for the duration of one admission
// call, past the record that copies it.
void arenaSpare() {
    alignas(16) static unsigned char memory[64];
    E::BenchArena none;
    CHECK(!none.spare(1, 1));
    E::BenchArena arena;
    arena.adopt(memory, sizeof memory);
    // Without an occupant the whole block is spare, and the result ends at the block's end.
    CHECK(arena.spare(64, 1) == memory && arena.spare(16, 16) == memory + 48);
    CHECK(!arena.spare(65, 1) && !arena.spare(8, 0) && !arena.spare(8, 3)); // Too large, no or a bad alignment.
    // With a 24-byte occupant, 40 bytes remain; an alignment that would reach back into it is refused.
    Other* held = arena.acquire<Other>(2, true);
    CHECK(held && arena.kind() == 2);
    CHECK(arena.spare(40, 1) == memory + 24 && !arena.spare(41, 1));
    CHECK(!arena.spare(40, 16) && arena.spare(32, 16) == memory + 32);
    // Writing the whole spare leaves the occupant's bytes unchanged.
    std::memset(held->bytes, 0x5a, sizeof held->bytes);
    std::memset(arena.spare(40, 1), 0xa5, 40);
    bool intact = true;
    for (char byte : held->bytes)
        intact = intact && byte == 0x5a;
    CHECK(intact && arena.kind() == 2);
    // A smaller occupant leaves more; spare never changes the occupant or its kind.
    Counted* small = arena.acquire<Counted>(1, true, 4u);
    CHECK(small && arena.spare(64 - sizeof(Counted), 1) == memory + sizeof(Counted));
    CHECK(!arena.spare(64 - sizeof(Counted) + 1, 1) && arena.get<Counted>(1) == small && small->value == 4);
}
int main() {
    largestFirstOrderAndRefusals();
    s2RegionModel();
    s2ConsoleRegionModel();
    s2TwoAxisConsoleModel();
    s2RouteWorkArmingModel();
    arenaOccupancy();
    arenaSpare();
    std::printf("bench heap: %u checks passed\n", checks);
}

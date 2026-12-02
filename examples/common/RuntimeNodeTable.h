/** @file RuntimeNodeTable.h
 * @brief Fixed application inventory for one CANopen interface.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "ProbeApp.h"
#include <MotorControlCAN/Discovery.h>

namespace MotorControlCANExample {
struct AxisSettingsTable;
/** Only controlled entries may originate device-changing work. */
enum class NodeRole : uint8_t {
    CONTROLLED, ///< Eligible for separately authorized device changes.
    MONITOR_ONLY ///< Passive observation and explicitly requested qualified reads.
};
/** Host declaration. A zero node ID denotes an empty slot. All times are milliseconds. */
struct RuntimeNodeEntry {
    uint8_t nodeId = 0; ///< CANopen wire address, 1..127 when occupied.
    MotorControlCAN::DriveProfile profile = MotorControlCAN::DriveProfile::LICHUAN_C; ///< Compiled family.
    NodeRole role = NodeRole::CONTROLLED; ///< Application control policy.
    bool enabled = true; ///< An occupied disabled entry reserves its address without a service route.
    MotorControlCAN::LICHUAN_C::IdentityValues expectedIdentity; ///< Expected, unmeasured product identity.
    uint32_t periodMs = 5000; ///< Passive observation cadence in milliseconds.
    uint32_t staleMs = 15000; ///< Maximum age for freshness in milliseconds.
    uint32_t generation = 0; ///< Assigned by the table. Independent of CANopen boot-up.
};
/** Latest passive evaluation. Each signal retains its own ingress time and freshness. */
struct NodeMonitor {
    bool sampled = false; ///< Owner evaluated this entry.
    bool heartbeatSeen = false; ///< Current generation has a heartbeat.
    bool heartbeatFresh = false; ///< Heartbeat meets the age limit.
    bool tpdoSeen = false; ///< A qualified mapped TPDO was observed.
    bool tpdoFresh = false; ///< TPDO still has its original map, qualification and acceptable age.
    bool emcySeen = false; ///< An emergency was observed in this generation.
    uint64_t sampledUs = 0; ///< Owner observation time.
    uint64_t heartbeatUs = 0; ///< Earliest heartbeat ingress when seen.
    uint64_t tpdoUs = 0; ///< Earliest ingress of latest qualifying TPDO.
    uint64_t emcyUs = 0; ///< Earliest ingress of latest emergency.
    uint16_t emcyCode = 0; ///< Last observed emergency error code.
    uint32_t emcyCount = 0; ///< Observed emergency count.
    uint32_t nodeGeneration = 0; ///< CANopen node observation generation.
    uint8_t tpdoSlot = 0; ///< Slot holding the observed TPDO mapping.
    uint32_t mapGeneration = 0; ///< Mapping generation at observation.
    uint32_t qualification = 0; ///< Qualification evidence ID at observation.
};
/** Serialized by the physical CAN owner. Stores declarations and sampled diagnostics in place.
 * Edits never transmit. Successful removal, disable and rebind retire only the affected slot.
 * Refusals leave its route, selection, evidence and declarations intact. */
class RuntimeNodeTable {
  public:
    static constexpr unsigned CAPACITY = MotorControlCAN::CANOPEN::SdoClient::CHANNELS; ///< Allocated inventory slots.
    /** @param owner Sole interface owner. @param services Its CANopen adapter.
     * @param app Stationary application. All three borrowed objects must outlive the table. */
    RuntimeNodeTable(CanBusOwner& owner, MotorControlCAN::CANOPEN::SdoClient& services, ProbeApp& app) noexcept;
    ~RuntimeNodeTable(); ///< Detach from the application without wire traffic.
    RuntimeNodeTable(const RuntimeNodeTable&) = delete; ///< Stationary owner attachment.
    RuntimeNodeTable& operator=(const RuntimeNodeTable&) = delete; ///< One table per owner.
    /** @param slot Zero-based slot. @return Borrowed declaration until edit, or null if empty or invalid. */
    const RuntimeNodeEntry* entry(unsigned slot) const noexcept;
    /** @param nodeId Wire ID. @return Zero-based slot or -1 if absent. */
    int slotFor(unsigned nodeId) const noexcept;
    /** @return Number of occupied slots, including disabled ones. */
    unsigned size() const noexcept;
    /** @param slot Zero-based slot. @return True for an enabled controlled declaration. */
    bool controlled(unsigned slot) const noexcept;
    /** @param slot Occupied enabled slot. @param nowUs Owner time. @return True when its local routes match the declaration. Sends nothing. */
    bool ensure(unsigned slot, uint64_t nowUs) noexcept;
    /** Read a validated prompt-70 table on a pristine interface. Establishes local routes
     * without transmitting. @param table Valid stored declarations. @param nowUs Owner time. @return False without replacing live evidence. */
    bool loadStartup(const AxisSettingsTable& table, uint64_t nowUs) noexcept;
    /** @param table Candidate recipe. @return True when its declarations and expected products match the live slots. */
    bool matchesSettings(const AxisSettingsTable& table) const noexcept;
    /** @return True after the first successful user edit. */
    bool edited() const noexcept { return edited_; }
    /** @param context Borrowed observer. @param changed Optional callback receiving slot and whether the edit invalidated a binding. */
    void setChangeObserver(void* context, void (*changed)(void*, unsigned, bool)) noexcept {
        observer_ = context; changed_ = changed;
    }
    /** @param row New declaration. @param nowUs Owner time. @return Admission status, including requested count on capacity refusal. */
    MotorControlCAN::Status add(const RuntimeNodeEntry& row, uint64_t nowUs) noexcept;
    /** @param slot Occupied slot. @param nowUs Owner time. @return Success after its routes and evidence retire. */
    MotorControlCAN::Status remove(unsigned slot, uint64_t nowUs) noexcept;
    /** @param slot Occupied slot. @param row Replacement declaration. @param nowUs Owner time. @return Success after atomic replacement. */
    MotorControlCAN::Status rebind(unsigned slot, const RuntimeNodeEntry& row, uint64_t nowUs) noexcept;
    /** @param slot Occupied slot. @param role New control policy. @param nowUs Owner time. @return Replacement status. */
    MotorControlCAN::Status setRole(unsigned slot, NodeRole role, uint64_t nowUs) noexcept;
    /** @param slot Occupied slot. @param enabled Desired state. @param nowUs Owner time. @return Replacement status. */
    MotorControlCAN::Status setEnabled(unsigned slot, bool enabled, uint64_t nowUs) noexcept;
    /** @param slot Occupied slot. @param periodMs Positive observation cadence. @param staleMs Positive freshness bound. @return True after applying both intervals. */
    bool setObservation(unsigned slot, uint32_t periodMs, uint32_t staleMs) noexcept;
    /** @param nowUs Monotonic owner time. Samples due slots without transmitting. */
    void observe(uint64_t nowUs) noexcept;
    /** @param slot Occupied enabled slot. @param nowUs Owner time. @param output Snapshot, unchanged on refusal. @return True for a valid observation query. */
    bool monitor(unsigned slot, uint64_t nowUs, NodeMonitor& output) const noexcept;
    /** Predicate called on the serialized owner before replacing an idle slot. */
    using EditGuard = bool (*)(void*, unsigned);
    /** @param context Borrowed board state. @param check Optional board arming/retained-record guard. */
    void setEditGuard(void* context, EditGuard check) noexcept { board_ = context; boardIdle_ = check; }
    /** @param context Borrowed application state. @param check Optional admission guard taking the edit lease. @param finish Releases the lease after publication or refusal. */
    void setApplicationGuard(void* context, EditGuard check, void (*finish)(void*, unsigned)) noexcept { application_ = context; applicationIdle_ = check; finishEdit_ = finish; }
  private:
    CanBusOwner& owner_;
    MotorControlCAN::CANOPEN::SdoClient& services_;
    ProbeApp& app_;
    RuntimeNodeEntry rows_[CAPACITY];
    NodeMonitor observations_[CAPACITY];
    void* board_ = nullptr;
    void* application_ = nullptr;
    bool edited_ = false;
    void* observer_ = nullptr;
    void (*changed_)(void*, unsigned, bool) = nullptr;
    void (*finishEdit_)(void*, unsigned) = nullptr;
    EditGuard boardIdle_ = nullptr, applicationIdle_ = nullptr;
    MotorControlCAN::Status replace(unsigned, const RuntimeNodeEntry&, uint64_t) noexcept;
    void sample(unsigned, uint64_t, NodeMonitor&) const noexcept;
};
} // namespace MotorControlCANExample

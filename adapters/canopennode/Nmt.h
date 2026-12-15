/** @file Nmt.h
 * @brief Owned explicit manager requests; NMT has no remote acknowledgement.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "Capacity.h"
#include "NetworkState.h"
#include <MotorControlCAN/ActionOperation.h>

namespace MotorControlCAN {
namespace CANOPEN {
class SdoClient;
/** Copied explicit NMT intent; default target and budgets are invalid. */
struct NmtTransfer {
    NmtCommand command = NmtCommand::START; ///< Reviewed network command, never a drive stop/enable.
    bool broadcast = false; ///< True targets the entire selected physical CANopen domain.
    uint32_t bus = 0; ///< Explicit physical interface; zero is permitted.
    NetworkRoute target; ///< Exact current addressed route; ignored for broadcast, never a node-zero axis.
    uint32_t request = 0; ///< Nonzero application identity, not transmitted.
    uint64_t deadlineUs = 0; ///< Immutable exclusive overall microsecond cutoff.
    uint32_t queueTimeoutUs = 0; ///< Nonzero staging interval, clamped to deadlineUs.
    /** Retry class of every NMT command: M, never replayed, because an unconfirmed command
     * may already have acted (prompt 55). admitNmt refuses any other value, and the copy in
     * NmtCompletion::transfer carries it to the result. */
    RetryClass retryClass = RetryClass::MOTION_LIKE;
};
/** Nonwrapping handle for the owner's single retained manager request. */
struct NmtRequestId {
    const SdoClient* owner = nullptr; ///< Stationary originating owner; borrowed for its lifetime.
    uint32_t generation = 0; ///< Nonzero admission generation; exhaustion rejects new work.
};
/** Local terminal cause, independent of remote observed state. */
enum class NmtOutcome : uint8_t {
    TRANSMITTED, ///< Controller reports actual TX; no remote confirmation exists.
    QUEUE_REJECTED, ///< Selected producer could not stage bytes; proven unsent here.
    TIMEOUT, ///< Queue or overall cutoff reached, never requested-state promotion.
    CANCELLED, ///< Local withdrawal, not a network or physical motor stop.
    BUS_OFF, ///< Controller unavailable; possible earlier TX remains possible.
    INVALIDATED, ///< Target/controller lifecycle changed before local completion.
    TRANSPORT_ERROR ///< Enqueue/final TX failed; earlier transmission may remain possible.
};
/** One affected local binding, including shared-node SDO channels. */
struct NmtAffected {
    Binding binding; ///< Frozen local identity, never a node-zero binding.
    Generation previousGeneration = 0; ///< Passive epoch before handoff.
    Generation generation = 0; ///< Epoch after handoff; nonreset commands preserve it.
};
/** Immutable first local terminal until releaseNmt; no synthetic remote success. */
struct NmtCompletion {
    NmtTransfer transfer; ///< Admission copy, independent of caller mutations.
    NmtOutcome outcome = NmtOutcome::INVALIDATED; ///< Local cause only.
    uint64_t completedUs = 0; ///< Supplied processing microseconds at publication.
    bool queued = false; ///< Native producer accepted retirable staging only.
    bool transmissionPossible = false; ///< Bytes crossed the application handoff boundary.
    bool transmissionConfirmed = false; ///< Actual controller TX report, never exact remote state.
    uint8_t affectedCount = 0; ///< Number of meaningful affected entries, at most two.
    NmtAffected affected[AdapterCapacity::SDO_CHANNELS]; ///< Copied local bindings/epochs; broadcast may also affect unbound remote nodes.
};
/** Separate decisions for ordinary service and first possible passive PDO evidence. */
struct ServiceEligibility {
    bool exactNmtKnown = false; ///< Qualified current heartbeat state report, never inferred from SDO/TX. A boot-up is not one: it ends Initializing without naming the next state.
    NmtState state = NmtState::INITIALIZING; ///< Meaningful only when exactNmtKnown.
    bool ordinarySdo = false; ///< Still requires reviewed object/drive prerequisites and a usable SDO channel.
    bool probeUpload = false; ///< Explicit bounded reviewed upload may establish serviceability.
    bool pdoTransmit = false; ///< Requires current Operational plus separately qualified map/configuration.
    bool tpdoReceive = false; ///< May enter configured-map validation even with unknown exact NMT, but not after a current boot-up alone; not itself qualification.
};
/** Evaluate current node evidence without mutation, I/O or state promotion.
 * @param[in] node Call-only stable node snapshot; age policy is stored with it.
 * @param[in] nowUs Supplied monotonic microseconds, not before retained observations.
 * @param[out] output Published atomically; may not overlap node.
 * @return False for future time/invalid age policy/overlap; output unchanged.
 * Known-current Stopped blocks ordinary services and probes. Unknown exact state permits a
 * probe upload (reviewed or owner-accepted). No TPDO inference is made. A current boot-up
 * (raw NodeSnapshot::nmt INITIALIZING) counts as unknown exact state: CiA 301 sends it as the
 * last act of initialization, before the node enters Pre-operational, or Operational when it
 * starts itself. It permits probes, drain markers and the best-effort stop; ordinary SDO still
 * needs current service evidence, and Pre-operational or Operational work a later state report.
 * TPDO receive waits for a later state report or NMT intent, as before.
 */
bool serviceEligibility(const NodeSnapshot& node, uint64_t nowUs, ServiceEligibility& output);
} // namespace CANOPEN
} // namespace MotorControlCAN

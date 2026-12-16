/** @file SdoTransfer.h
 * @brief Owned CANopen service intent and retained evidence, independent of a stack or controller.
 * No declaration opens a device, reads time, retries, allocates or establishes motion completion.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <MotorControlCAN/Timing.h>
#include <MotorControlCAN/canopen/Sdo.h>

namespace MotorControlCAN {
namespace CANOPEN {

/** Explicit upload effect policy; an EDS upload/access flag is insufficient evidence. */
enum class SdoReadEffect : uint8_t {
    UNQUALIFIED, ///< Upload may change/consume device state; preserve possible effects.
    REVIEWED_NON_CHANGING, ///< Applicable source review establishes no drive-changing effect.
    ACCEPTED_UNQUALIFIED ///< Owner accepted the risk (DEC-1). Effects stay unknown and possible.
};
/** Whether an upload with this effect policy may belong to a RetryClass::REPEATABLE_READ operation:
 * REVIEWED_NON_CHANGING, or ACCEPTED_UNQUALIFIED under DEC-1. Pure; the effect itself is unchanged,
 * and an accepted effect stays unknown and possible.
 * @param[in] effect Upload policy; a value outside the enumeration is not repeatable.
 * @return True for those two values only.
 */
constexpr bool repeatableReadEffect(SdoReadEffect effect) noexcept {
    return effect == SdoReadEffect::REVIEWED_NON_CHANGING ||
           effect == SdoReadEffect::ACCEPTED_UNQUALIFIED;
}
/** Upload representation policy; no policy establishes an object's native type. */
enum class SdoUploadSize : uint8_t {
    EXACT, ///< size is the exact expected count, including reviewed unsized scalar prefixes.
    SERVER_INDICATED ///< Experimental raw upload: size is capacity, successful count is retained.
};
/** Native service terminal cause, separate from local admission rejection and drive state. */
enum class SdoOutcome : uint8_t {
    SUCCESS, ///< Matching SDO completed; a download acknowledgement is not motion completion.
    SERVER_ABORT, ///< Matching unsigned server abort; earlier workflow writes are not undone.
    CLIENT_ABORT, ///< Malformed/size/toggle response rejected locally.
    TIMEOUT, ///< Immutable overall, queue or response cutoff reached; completion time tells which.
    CANCELLED, ///< Local cancellation; never a motor stop.
    BUS_OFF, ///< Application reports loss of the physical interface.
    REBOOT, ///< Application reports server reboot and invalidates its channels.
    BINDING_INVALIDATED, ///< Application withdraws this route/binding; earlier effects remain possible.
    CORRELATION_LOST, ///< Observed unsolicited/stale response contradicts the qualified session premise.
    TRANSPORT_ERROR, ///< Application/controller or selected-stack boundary failure.
    UNSUPPORTED, ///< Valid discovered transfer form exceeds admitted capability.
    UNCONFIRMED_SENT ///< Best-effort stop: controller reported TX. No reply can qualify it, and execution stays unknown.
};
/** Complete copied service intent. This is not an object-access permission. */
struct SdoTransfer {
    SdoChannel channel; ///< Explicit source-backed route and copied binding/epochs.
    uint32_t operation = 0; ///< Nonzero application operation identity; absent from the wire.
    uint32_t request = 0; ///< Nonzero application request identity; absent from the wire.
    uint32_t step = 0; ///< Nonzero workflow step identity; absent from the wire.
    uint16_t index = 0; ///< Explicit reviewed object index.
    uint8_t subindex = 0; ///< Explicit object subindex.
    SdoDirection direction = SdoDirection::UPLOAD; ///< Selected CANopen service direction.
    uint8_t size = 0; ///< Exact size or SERVER_INDICATED upload capacity, 1..32 bytes.
    SdoUploadSize uploadSize = SdoUploadSize::EXACT; ///< Raw capacity mode needs an exact experiment grant.
    uint8_t data[32] = {}; ///< Owned download bytes [0,size); ignored for an upload.
    SdoReadEffect readEffect = SdoReadEffect::UNQUALIFIED; ///< Independent reviewed upload policy.
    bool allowSegmentedUpload = true; ///< False requires explicit unsupported settlement if discovered.
    bool requirePreOperational = false; ///< True requires current qualified Pre-operational evidence
    ///< at admission and every transport handoff, including delayed controller submission.
    ///< False uses ordinary service eligibility; this flag never requests an NMT transition.
    bool requireUploadReview = false; ///< Upload only: require an exact one-use reviewed acquisition
    ///< grant at admission even on a confirmed channel. This does not qualify read effects.
    bool noDeadline = false; ///< Explicitly omit the operation deadline. Each frame stays time-bounded.
    uint64_t deadlineUs = 0; ///< Exclusive operation cutoff in caller microseconds; zero for noDeadline.
    uint32_t responseTimeoutUs = DEFAULT_RESPONSE_TIMEOUT_US; ///< 1..UINT32_MAX us for staging and again for the reply.
};
/** Check the immutable cutoff at processing time, inclusive of equality.
 * @param[in] work Copied service intent.
 * @param[in] nowUs Owner processing time.
 * @return True when a finite deadline has been reached. */
inline bool serviceDeadlineExpired(const SdoTransfer& work, uint64_t nowUs) noexcept {
    return !work.noDeadline && nowUs >= work.deadlineUs;
}
/** Compute a frame's finite queue or reply cutoff from the phase start, clamped to the
 * operation deadline when present. The last representable clock tick expires all work.
 * @param[in] work Service with a validated nonzero timeout.
 * @param[in] nowUs Queue admission, segment staging or actual handoff time.
 * @return Exclusive absolute cutoff in microseconds, without unsigned rollover. */
inline uint64_t serviceCutoff(const SdoTransfer& work, uint64_t nowUs) noexcept {
    const uint64_t phaseEnd = UINT64_MAX - nowUs < work.responseTimeoutUs
        ? UINT64_MAX : nowUs + work.responseTimeoutUs;
    return !work.noDeadline && work.deadlineUs < phaseEnd ? work.deadlineUs : phaseEnd;
}
/** Immutable first terminal, retained until explicit release by its stationary adapter owner. */
struct SdoCompletion {
    SdoTransfer transfer; ///< Complete admission copy, including payload, target and local identities.
    uint64_t completedUs = 0; ///< Supplied processing time at terminal publication; zero is valid.
    uint64_t admittedUs = 0; ///< Supplied admission processing time; not a wire timestamp.
    uint64_t firstTxReportUs = 0; ///< First accepted positive controller TX report processing time; valid only with transmissionConfirmed.
    Generation nodeGeneration = 0; ///< Passive node lifecycle epoch at admission, zero if no anchor was configured then.
    SdoOutcome outcome = SdoOutcome::TRANSPORT_ERROR; ///< Service cause, never application health.
    bool queued = false; ///< A request frame entered retirable local staging; no TX is implied.
    bool transmissionPossible = false; ///< At least one request frame crossed the application boundary.
    bool transmissionConfirmed = false; ///< Application confirmed a frame TX/ACK; not SDO success.
    bool protocolAcknowledged = false; ///< Matching complete SDO success only.
    bool effectPossible = false; ///< Possible device-changing effect, including a successful unqualified read.
    bool effectUncertain = false; ///< Possible device-changing effect without service success.
    bool abortValid = false; ///< Makes the full unsigned abortCode meaningful, including zero.
    uint32_t abortCode = 0; ///< Full raw server/client abort; never narrowed through Status::detail.
    int32_t stackReturn = 0; ///< Selected engine return, independent of the raw abort.
    uint8_t data[32] = {}; ///< Owned upload bytes [0,size) on success; otherwise no value is published.
    uint8_t size = 0; ///< Actual successful upload count; exact expected size under EXACT, zero on failure.
    Frame reply; ///< Last received matching frame, copied before callback; inspect only if replyValid.
    bool replyValid = false; ///< Raw response envelope exists; not a claim that it was well formed.
    bool clientAbortQueued = false; ///< Cleanup was staged at publication; never claims it was sent.
    /** The route had been reopened, after an unclear end, on stated rather than established
     * premises (sole client, server answering in order) in the server session current at
     * admission. Any reply's correlation therefore rests on that accepted risk: a delayed reply
     * naming the same object as this request could have completed it. Set by the service
     * adapter; no detection is claimed either way, and false claims no established ordering.
     * A reopening that rests only on an observed boot-up, with nothing of the route left to
     * answer from the old server session, is not on accepted premises and sets none. */
    bool acceptedCorrelation = false;
};

/** How a route observation was handled; never establishes a wire request identity. */
enum class SdoRxDisposition : uint8_t {
    PROCESSED, ///< Live expected response entered validation/engine, including a malformed-reply failure.
    REJECTED, ///< Wrong object or unsupported frame shape; no protocol evidence was accepted.
    UNRESOLVED ///< Already quarantined or unexpected/stale traffic invalidated this route.
};
/** Latest copied response-ID observation, independent of the immutable terminal.
 * It identifies the configured route, not the request that produced the frame.
 * Application-supplied capture time can exclude stale evidence but cannot prove
 * freshness of an identical ordinary SDO reply. No wall clock is acquired. */
struct SdoRxObservation {
    SdoChannel channel; ///< Copied configured route; never attributes an old frame to a new host token.
    Frame frame; ///< Owned raw frame; disposition determines whether it entered the protocol engine.
    bool receivedTimeKnown = false; ///< True only for a supplied, qualified capture timestamp.
    uint64_t receivedUs = 0; ///< Capture time in the processing clock domain; zero valid when known.
    uint64_t processedUs = 0; ///< Supplied nondecreasing dispatch time; cutoffs are evaluated here.
    SdoRxDisposition disposition = SdoRxDisposition::REJECTED; ///< No confirmation implied by default.
};

} // namespace CANOPEN
} // namespace MotorControlCAN

/** @file IdentifierPlan.h
 * @brief Bounded Classical CAN identifier plans for application protocol routing.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

namespace MotorControlCANOwner {

/** One inclusive interval of identifiers in a single wire format. */
struct IdentifierRange {
    uint32_t first = 0; ///< Lowest identifier in the interval.
    uint32_t last = 0; ///< Highest identifier in the interval.
    bool extended = false; ///< True for 29-bit wire format, false for 11-bit.
    bool broadcast = false; ///< The application declares that these identifiers address multiple devices.
};

/** Owned configuration for one application protocol domain on one interface. */
struct IdentifierPlan {
    enum {
        RANGES = 8 ///< Maximum intervals across both wire formats.
    };
    IdentifierRange ranges[RANGES]; ///< First count entries are used.
    uint8_t count = 0; ///< Number of declared intervals. Zero means no configured plan.
    bool formatBlind = false; ///< A device may interpret an identifier without considering its wire format.
    bool exclusive = false; ///< Claim the entire standard identifier space on a foreign-only interface.
};

/** Check a claimed identifier interval against a plan in its own wire format.
 * @param[in] plan Borrowed for this call. Inactive or out-of-capacity plans match nothing.
 * @param[in] claimed Inclusive, ordered interval to check.
 * @return True if any declared interval shares an identifier with the claim.
 */
inline bool overlapsIdentifierPlan(const IdentifierPlan& plan, const IdentifierRange& claimed) noexcept {
    if (plan.count > IdentifierPlan::RANGES || claimed.first > claimed.last)
        return false;
    for (unsigned i = 0; i < plan.count; ++i) {
        const auto& range = plan.ranges[i];
        if (range.extended == claimed.extended && range.first <= claimed.last && range.last >= claimed.first)
            return true;
    }
    return false;
}

/** Check the identifier and format of an already validated Classical CAN frame.
 * @param[in] plan Borrowed for this call.
 * @param[in] id Identifier in its original format.
 * @param[in] extended True for 29-bit wire format, false for 11-bit.
 * @return True when the plan covers the wire identifier, including a declared broadcast.
 */
inline bool matchesIdentifier(const IdentifierPlan& plan, uint32_t id, bool extended) noexcept {
    IdentifierRange claim;
    claim.first = claim.last = id;
    claim.extended = extended;
    return overlapsIdentifierPlan(plan, claim);
}

/** Check bounds, disjoint intervals and CANopen's fixed or restricted standard IDs.
 * Shared plans require separate checks against actual CANopen configuration and
 * device format handling. An exclusive plan requires a full standard interval
 * and separate owner validation that no CANopen configuration or work occupies
 * the interface. Broadcasts undergo the same collision checks as other ranges.
 * @param[in] plan Borrowed for this call.
 * @return True when the plan meets these static requirements. No I/O or allocation.
 */
inline bool validateIdentifierPlan(const IdentifierPlan& plan) noexcept {
    if (!plan.count || plan.count > IdentifierPlan::RANGES || (plan.formatBlind && !plan.exclusive))
        return false;

    bool fullStandard = false;
    for (unsigned i = 0; i < plan.count; ++i) {
        const auto& range = plan.ranges[i];
        const uint32_t maximum = range.extended ? 0x1fffffff : 0x7ff;
        if (range.first > range.last || range.last > maximum)
            return false;
        for (unsigned j = 0; j < i; ++j) {
            const auto& prior = plan.ranges[j];
            if (prior.extended == range.extended && prior.first <= range.last && prior.last >= range.first)
                return false;
        }
        if (!range.extended && range.first == 0 && range.last == maximum)
            fullStandard = true;
    }
    if (plan.exclusive)
        return fullStandard;

    // Pinned CANopenNode CO_driver.h, CO_IS_RESTRICTED_CAN_ID, plus fixed SYNC and TIME.
    // NMT, GFC and LSS are covered by the restricted intervals below.
    const uint16_t reserved[][2] = {{0x000, 0x080}, {0x100, 0x180}, {0x581, 0x5ff},
                                    {0x601, 0x67f}, {0x6e0, 0x6ff}, {0x701, 0x7ff}};
    for (const auto& bounds : reserved) {
        IdentifierRange claim;
        claim.first = bounds[0];
        claim.last = bounds[1];
        if (overlapsIdentifierPlan(plan, claim))
            return false;
    }
    return true;
}

} // namespace MotorControlCANOwner

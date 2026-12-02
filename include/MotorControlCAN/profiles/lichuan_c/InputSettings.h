/** @file InputSettings.h
 * @brief Captured DI baseline and checked one-field volatile changes for the unattended policy.
 * SPDX-License-Identifier: MIT
 * The application owns the snapshot, actual reservation and terminal. These functions perform no
 * I/O. Only the ordinary driver-settings lifecycle yields an admitted write or readback.
 */
#pragma once
#include <MotorControlCAN/profiles/lichuan_c/Settings.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
/** Which one field of a single terminal to change. */
enum class InputEditKind : uint8_t {
    FUNCTION, ///< 2400:02..08 function word.
    POLARITY  ///< One documented bit in the full 2400:01 word.
};
/** One reviewed DI edit. The default does not name a terminal. */
struct InputEdit {
    uint8_t input = 0xff; ///< DI3..DI6 for this policy.
    InputEditKind kind = InputEditKind::FUNCTION; ///< Selects the meaning of value.
    uint16_t value = UINT16_MAX; ///< Function code 0,1,2,3,7..13 or polarity bit 0/1.
};
/** Original and most recently confirmed configuration under one continuing node and route.
 * Inspect fields without editing them. Preserve the baseline until the restore has been checked.
 */
struct InputSettingsSnapshot {
    ReadTarget capturedTarget; ///< Original complete target, including node and binding epochs.
    ReadTarget currentTarget;  ///< Last confirmed target, advanced by this snapshot's matched edits.
    ReadWindow window;         ///< Acquisition interval of the original configuration read.
    IoSettings original;       ///< Original documented words and bits 0..6 to restore.
    IoSettings confirmed;      ///< Whole image confirmed at currentTarget.
    uint16_t entries = 0;      ///< Original 2400:00 count, compared but never written.
    uint16_t reservedPolarity = 0; ///< Original high 2400:01 bits, preserved.
    IoSettings pending;        ///< Complete requested image while operation is nonzero.
    AxisReservation reservation; ///< Original exclusive reservation of the pending edit.
    uint32_t operation = 0;    ///< Pending operation, zero when there is no prepared edit.
    uint16_t changed = 0;      ///< Native field mask of the pending edit, zero for an exact no-op.
    uint64_t preparedUs = 0;   ///< Preparation time of the pending operation, in supplied us.
    bool uncertain = false;    ///< Refuse further edits after a possible effect without matched readback.
};
/** Capture one fresh complete input configuration before any edit.
 * @param[in] prior Complete IO_INPUT_CONFIGURATION context from the ordinary read lifecycle.
 * @param[in] current Actual current target and node/configuration epochs.
 * @param[in] nowUs Current monotonic microseconds, supplied by the caller.
 * @param[in] maximumAgeUs Nonzero inclusive age cap in microseconds on the oldest field.
 * @param[out] output Owned snapshot. Failure leaves it unchanged. No input overlap. The caller
 * must retain a snapshot for any transaction still awaiting confirmed restoration.
 * @return OK only for a documented, policy-compatible input image. Assignment is not wiring.
 */
Status captureInputSettings(const DriverContext& prior, const ReadTarget& current,
                            uint64_t nowUs, uint64_t maximumAgeUs,
                            InputSettingsSnapshot& output) noexcept;
/** Check the last confirmed image against a fresh full read of the actual target.
 * @param[in] snapshot Captured snapshot under the current node and configuration epoch.
 * @param[in] prior Fresh full IO_INPUT_CONFIGURATION context.
 * @param[in] current Actual current target and node/configuration epochs.
 * @param[in] nowUs Current monotonic microseconds, supplied by the caller.
 * @param[in] maximumAgeUs Nonzero inclusive age cap in microseconds on the oldest field.
 * @return OK for the exact confirmed image. Pending, uncertain or changed targets refuse.
 * No writes, reads, progress or validation of physical wiring is implied by success.
 */
Status checkInputSettings(const InputSettingsSnapshot& snapshot, const DriverContext& prior,
                          const ReadTarget& current, uint64_t nowUs, uint64_t maximumAgeUs) noexcept;
/** Select the next differing field of an explicit restore in terminal order.
 * @param[in] snapshot Captured baseline and confirmed edits. No pending or uncertain work.
 * @param[out] output One edit on success when changed is true; otherwise untouched.
 * @param[out] changed False on successful completion, true when an edit is needed. Both outputs
 * remain unchanged on refusal. Outputs must not overlap any other argument.
 * @return OK only when the snapshot has a policy-compatible path to its original image.
 * Call prepareInputEdit with fresh actual reads before each selected edit. No write is automatic.
 * At most two edits per DI3..DI6 are needed. Clear inversion before assigning a nonzero function,
 * and clear a nonzero function before restoring inversion. Protected terminals are untouched.
 */
Status nextInputRestore(const InputSettingsSnapshot& snapshot, InputEdit& output,
                        bool& changed) noexcept;
/** Prepare one policy-limited edit through prepareIoSettings and record its pending identity.
 * @param[in,out] snapshot Captured configuration under the same current binding and node epoch.
 * @param[out] output Ordinary settings context. Both outputs unchanged on refusal; no overlap.
 * @param[in] live Actual exclusive CL86-C reservation acquired before prerequisite reads.
 * @param[in] current Actual application target, including current generation.
 * @param[in] prior Fresh full input configuration, equal to the last confirmed snapshot image.
 * @param[in] state Fresh stopped STATUS and MONITORS context, as for prepareIoSettings.
 * @param[in] edit One DI3..DI6 field. Codes 4..6 cannot be assigned or displaced under this policy.
 * A changed assignment needs polarity zero and an inactive effective 2101 bit.
 * Polarity edits need function zero, including withdrawal of inversion from an open terminal.
 * @param[in] operation Unique nonzero live operation identity.
 * @param[in] nowUs Supplied nonwrapping time in microseconds.
 * @param[in] deadlineUs Exclusive cutoff in the same time domain.
 * @param[in] options Explicit queue/response budgets for the ordinary settings lifecycle.
 * @param[in] maximumAgeUs Nonzero inclusive age cap in microseconds on prerequisite reads.
 * @return Local preparation status. An exact unchanged edit prepares a no-TX native completion.
 * If application admission can still refuse, prepare with a snapshot copy, then publish the copy
 * after admission. The snapshot itself never admits or services work.
 */
Status prepareInputEdit(InputSettingsSnapshot& snapshot, DriverSettingsContext& output,
                        const AxisReservation& live, const ReadTarget& current,
                        const DriverContext& prior, const ReadContext& state, const InputEdit& edit,
                        uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                        const ReadOptions& options, uint64_t maximumAgeUs) noexcept;
/** Consume a correlated ordinary settings terminal.
 * @param[in,out] snapshot Pending edit and retained baseline. Failure to correlate leaves it unchanged.
 * @param[in] terminal Actual retained settings terminal. The caller keeps its acknowledgements,
 * abort, mismatch or transport evidence. No retry or automatic restore follows a failed write.
 * @param[in] live Actual owner reservation. It must still be current for success. For a failure
 * that retired it, supply the original admitted reservation solely to correlate the failure.
 * @param[in] current Actual target, with only the exact possible-write configuration increment.
 * @param[in] nowUs Supplied monotonic microseconds in the same domain.
 * @param[in] maximumAgeUs Nonzero inclusive age cap on the readback in microseconds.
 * @return OK means the terminal was consumed, including a correlated failure. The confirmed image
 * and epoch advance only on a full matching readback. A failure with possible effects sets
 * uncertain and blocks subsequent edits. Preserve the original baseline for explicit reconciliation.
 */
Status advanceInputSettings(InputSettingsSnapshot& snapshot, const DriverSettingsContext& terminal,
                            const AxisReservation& live, const ReadTarget& current,
                            uint64_t nowUs, uint64_t maximumAgeUs) noexcept;
} // namespace LICHUAN_C
} // namespace MotorControlCAN

// SPDX-License-Identifier: MIT
#include "DriveIo.h"
#include <new>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace L = M::LICHUAN_C;
namespace C = M::CANOPEN;
namespace O = MotorControlCANOwner;
namespace {
constexpr uint64_t CONFIGURATION_AGE_US = 30000000;
constexpr uint64_t STATE_AGE_US = 1000000;
constexpr uint8_t STATE_BLOCKS = uint8_t((1u << unsigned(L::StateBlock::STATUS)) |
                                         (1u << unsigned(L::StateBlock::MONITORS)));
M::Status refused(const char* reason) noexcept {
    return M::Status(M::Err::INVALID_CONFIG, 0, reason);
}
bool sameSequence(O::SequenceId a, O::SequenceId b) noexcept {
    return a.owner == b.owner && a.slot == b.slot && a.generation == b.generation;
}
bool selected(const ProbeApp& app, const L::ReadTarget& target) noexcept {
    const auto* live = app.selected();
    return live && M::sameBinding(live->channel.binding, target.channel.binding) &&
           live->nodeGeneration == target.nodeGeneration &&
           live->channel.clientToServerId == target.channel.clientToServerId &&
           live->channel.serverToClientId == target.channel.serverToClientId;
}
}

struct DriveIo::Workspace {
    Workspace(CanBusOwner& owner, C::SdoClient& services, AxisSession& session, L::ReadTarget& target)
        : settings(owner, services, session, target) {}
    ProbeSettings settings;
    L::DriverContext configuration;
    L::ReadContext state;
    L::ReadOptions options;
    O::SequenceId configurationSequence, stateSequence;
    uint32_t sampleOperation = 0;
};

DriveIo::DriveIo(ProbeApp& app, CanBusOwner& owner, C::SdoClient& services, AxisSession& session,
                 L::ReadTarget& target, M::AxisConfig& axis, M::AxisReference& reference) noexcept
    : app_(app), owner_(owner), services_(services), session_(session), target_(target),
      axis_(axis), reference_(reference) {}
DriveIo::~DriveIo() { delete work_; }
size_t DriveIo::allocatedBytes() const noexcept { return work_ ? sizeof(Workspace) : 0; }
ProbeSettings* DriveIo::settings() noexcept { return work_ ? &work_->settings : nullptr; }

M::Status DriveIo::sample(bool configuration, uint64_t now, uint64_t deadline,
                          const L::ReadOptions& options) noexcept {
    if (!selected(app_, target_) || app_.axis(target_.channel.binding) != &session_ ||
        session_.busy() || (work_ && work_->settings.retained()))
        return refused("idle current selected DI session required");
    if (!work_)
        work_ = new (std::nothrow) Workspace(owner_, services_, session_, target_);
    if (!work_)
        return refused("drive I/O workspace unavailable");
    // Both specimens supplied the complete documented 2400:00..08 read in the reviewed I/O
    // campaign. Use that finite plan on an already usable channel. Never grant a blind upload.
    const M::Status started = configuration
        ? app_.requestInputConfigurationAt(target_, now, deadline, options)
        : app_.requestOrdinaryStateAt(target_, now, deadline, options, STATE_BLOCKS);
    if (started) {
        (configuration ? work_->configuration.read : work_->state).state = M::ReadState::EMPTY;
        (configuration ? work_->configurationSequence : work_->stateSequence) = session_.sequence();
        work_->sampleOperation = app_.readContext().operation;
        work_->options = options;
    }
    return started;
}
bool DriveIo::capture(uint32_t operation) noexcept {
    const auto& read = app_.readContext();
    if (!work_ || !selected(app_, target_) || !selected(app_, read.target) ||
        operation != work_->sampleOperation || read.operation != operation || read.state != M::ReadState::SUCCEEDED)
        return false;
    const bool configuration = read.kind == L::ReadKind::IO_INPUT_CONFIGURATION;
    if ((!configuration && (read.kind != L::ReadKind::STATE || read.blockMask != STATE_BLOCKS)) ||
        !sameSequence(session_.sequence(), configuration ? work_->configurationSequence : work_->stateSequence))
        return false;
    (configuration ? work_->configuration.read : work_->state) = read;
    return true;
}
bool DriveIo::productCurrent(uint64_t now) const noexcept {
    // The original reservation remains on the physical route through every download. The
    // first possible write already advanced target_'s configuration for the later readback.
    return work_ && app_.requireDeclaredProduct(work_->settings.context().reservation.target, now,
                                                CONFIGURATION_AGE_US).isOk();
}
M::Status DriveIo::assign(uint32_t input, uint32_t function, uint32_t inverted,
                          uint64_t now, uint64_t deadline) noexcept {
    if (input >= 7 || inverted > 1 || !(function == 1 || function == 2 || function == 3 || function == 5 || function == 6))
        return M::Status(M::Err::ILLEGAL_VALUE, 0, "DI 0..6, function 1,2,3,5,6 and polarity 0 or 1 required");
    const auto product = app_.requireDeclaredProduct(target_, now, CONFIGURATION_AGE_US);
    if (!product) return product;
    if (!work_ || !selected(app_, target_) || app_.readContext().state != M::ReadState::EMPTY ||
        !session_.isOpen() || !sameSequence(work_->configurationSequence, session_.sequence()) ||
        !sameSequence(work_->stateSequence, session_.sequence()) || work_->state.state != M::ReadState::SUCCEEDED ||
        now < work_->state.startedUs || now - work_->state.startedUs > STATE_AGE_US)
        return refused("sample current DI configuration and stationary state first");
    L::IoObservation fresh;
    M::Status status = L::getIo(work_->configuration, target_, now, CONFIGURATION_AGE_US, fresh);
    if (!status) return status;
    const uint16_t bit = uint16_t(1u << input);
    const uint16_t held = fresh.inputFunctionRaw[input];
    if (held >= 1 && held <= 6 && (held != function || bool(fresh.inputPolarityRaw & bit) != bool(inverted)))
        return refused("assignment would replace or reverse an existing motion input");
    L::IoSettings candidate;
    for (unsigned i = 0; i < 7; ++i) {
        if (fresh.inputFunctionRaw[i] > uint16_t(L::InputFunction::USER6))
            return refused("a terminal holds an undocumented function");
        candidate.functions[i] = static_cast<L::InputFunction>(fresh.inputFunctionRaw[i]);
    }
    candidate.functions[input] = static_cast<L::InputFunction>(function);
    candidate.invertedInputs = uint16_t((fresh.inputPolarityRaw & L::INPUT_POLARITY_BITS & ~bit) |
                                       (inverted ? bit : 0));
    status = work_->settings.setPrerequisites(work_->configuration, work_->state, nullptr,
                                               session_.model(), work_->options, CONFIGURATION_AGE_US);
    if (!status) return status;
    status = work_->settings.requestIo(candidate, now, deadline);
    // No other settings command may borrow these command-specific acquisitions, including on refusal.
    work_->settings.forgetPrerequisites();
    return status;
}
M::Status DriveIo::finish(uint64_t now) noexcept {
    if (!work_ || work_->settings.context().state != L::SettingsState::SUCCEEDED)
        return refused("matching DI readback required");
    const auto& result = work_->settings.context();
    if (!result.effectsPossible) return M::Ok();
    const auto& previous = result.reservation.target;
    M::Status followed = work_->settings.finishBinding(now);
    if (!followed) return followed;
    // Origins/limit guards and prepared commands must not inherit a new input mapping.
    if (M::sameBinding(axis_.binding, previous.channel.binding))
        followed = M::invalidateAxisReference(axis_, reference_, M::ReferenceLoss::COORDINATES);
    if (!followed || !M::sameBinding(axis_.binding, target_.channel.binding))
        return refused("DI stored, axis configuration needs reconciliation");
    if (!selected(app_, target_) && !app_.followSelectionConfiguration(previous, target_))
        return refused("DI stored, current selection needs reconciliation");
    return M::Ok();
}
bool DriveIo::ownsDownload(O::SequenceId sequence, const C::SdoTransfer& transfer) const noexcept {
    return work_ && work_->settings.retained() && work_->settings.context().operation == transfer.operation &&
           session_.ownsDownload(sequence, transfer);
}
} // namespace MotorControlCANExample

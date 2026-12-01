// SPDX-License-Identifier: MIT
/** @file
 * Private owner helpers for saturating diagnostic arithmetic and callback guards.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace MotorControlCANOwner {
namespace detail {
/// Add a diagnostic count, saturating at the largest representable value.
/// @param[in,out] value Accumulated count. @param amount Count to add.
inline void add(uint32_t& value, uint32_t amount = 1) noexcept {
    value = amount > UINT32_MAX - value ? UINT32_MAX : value + amount;
}
/// Increment a bounded event count, preserving saturation.
/// @param[in,out] value Event count to increment.
inline void add(uint8_t& value) noexcept {
    if (value != UINT8_MAX)
        ++value;
}
/// Compare two memory spans without adding their lengths to pointer values.
/// @param a First address. @param an First length in bytes.
/// @param b Second address. @param bn Second length in bytes.
/// @return Whether either starting address lies inside the other span.
inline bool overlap(const void* a, size_t an, const void* b, size_t bn) noexcept {
    const uintptr_t x = reinterpret_cast<uintptr_t>(a), y = reinterpret_cast<uintptr_t>(b);
    return x >= y ? x - y < bn : y - x < an;
}
/** Marks owner entry for one scope, so a callback cannot reenter on any exit path. */
class EnteredScope {
  public:
    /// Mark the caller-owned flag for the duration of this scope.
    /// @param[in,out] flag Owner entry flag, borrowed until scope exit.
    explicit EnteredScope(bool& flag) noexcept : flag_(flag) { flag_ = true; }
    /// Allow owner entry after the callback returns.
    ~EnteredScope() { flag_ = false; }
    /// Each entry guard owns a single scope.
    EnteredScope(const EnteredScope&) = delete;
    /// Assignment cannot transfer a live guard.
    EnteredScope& operator=(const EnteredScope&) = delete;

  private:
    bool& flag_;
};
} // namespace detail
} // namespace MotorControlCANOwner

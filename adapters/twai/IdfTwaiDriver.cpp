// SPDX-License-Identifier: MIT
#include "IdfTwaiDriver.h"
#include "driver/gpio.h"
#include "esp_idf_version.h"
#include "esp_memory_utils.h"
#include "esp_timer.h"
#include "esp_twai_onchip.h"
#include "hal/twai_ll.h"
#include "sdkconfig.h"

#if ESP_IDF_VERSION != ESP_IDF_VERSION_VAL(5, 5, 5)
#error "TWAI adapter requires reviewed ESP-IDF 5.5.5"
#endif
#if !CONFIG_IDF_TARGET_ESP32S3 && !CONFIG_IDF_TARGET_ESP32S2
#error "TWAI node retirement proof covers ESP32-S2 and ESP32-S3 only"
#endif
#if CONFIG_TWAI_ISR_CACHE_SAFE || CONFIG_TWAI_ISR_IN_IRAM || CONFIG_PM_ENABLE || CONFIG_FREERTOS_SMP
#error "TWAI adapter requires cache-safe ISR, PM and FreeRTOS SMP disabled"
#endif

namespace MotorControlCANExample {
namespace {
void increment(uint32_t& value) {
    if (value != UINT32_MAX)
        ++value;
}
} // namespace
bool IdfTwaiDriver::errorCounters(uint32_t& transmit, uint32_t& receive) const noexcept {
    twai_node_status_t status;
    if (!node_ || twai_node_get_info(node_, &status, nullptr) != ESP_OK)
        return false;
    transmit = status.tx_error_count;
    receive = status.rx_error_count;
    return true;
}
bool IdfTwaiDriver::status(TwaiControllerStatus& output) const noexcept {
    twai_node_status_t native = {};
    if (!taskValid() || !node_ || twai_node_get_info(node_, &native, nullptr) != ESP_OK)
        return false;
    output.state = native.state == TWAI_ERROR_ACTIVE    ? TwaiErrorState::ACTIVE
                   : native.state == TWAI_ERROR_WARNING ? TwaiErrorState::WARNING
                   : native.state == TWAI_ERROR_PASSIVE ? TwaiErrorState::PASSIVE
                   : native.state == TWAI_ERROR_BUS_OFF ? TwaiErrorState::BUS_OFF
                                                        : TwaiErrorState::UNKNOWN;
    output.transmitErrors = native.tx_error_count;
    output.receiveErrors = native.rx_error_count;
    return true;
}
TwaiDriver IdfTwaiDriver::driver() noexcept {
    TwaiDriver result;
    result.context = this;
    result.start = [](void* p, const TwaiConfig& config, uint32_t epoch) {
        return static_cast<IdfTwaiDriver*>(p)->start(config, epoch);
    };
    result.stop = [](void* p) { return static_cast<IdfTwaiDriver*>(p)->stop(); };
    result.submit = [](void* p, const MotorControlCAN::Frame& frame, uint32_t serial) {
        return static_cast<IdfTwaiDriver*>(p)->submit(frame, serial);
    };
    result.events = [](void* p) { return static_cast<IdfTwaiDriver*>(p)->events(); };
    result.receive = [](void* p, ReceivedFrame& frame, uint64_t cutoffUs) {
        return static_cast<IdfTwaiDriver*>(p)->receive(frame, cutoffUs);
    };
    result.status = [](void* p, TwaiControllerStatus& output) {
        return static_cast<const IdfTwaiDriver*>(p)->status(output);
    };
    return result;
}
bool IdfTwaiDriver::taskValid() const noexcept {
    return task_ && xTaskGetCurrentTaskHandle() == task_ && xTaskGetCoreID(task_) == core_ &&
           xPortGetCoreID() == core_;
}
bool IdfTwaiDriver::start(const TwaiConfig& config, uint32_t epoch) noexcept {
    // SDK GPIO validity macros shift by the pin; bound it before evaluating them.
    if (node_ || !epoch || !esp_ptr_internal(this) ||
        !esp_ptr_internal(reinterpret_cast<const uint8_t*>(this) + sizeof(*this) - 1) ||
        config.txPin >= GPIO_NUM_MAX || config.rxPin >= GPIO_NUM_MAX ||
        !GPIO_IS_VALID_OUTPUT_GPIO(config.txPin) || !GPIO_IS_VALID_GPIO(config.rxPin) ||
        config.txPin == config.rxPin || !config.bitrate || config.sdkTxQueueDepth != 1 ||
        config.samplePointPermill >= 1000 || !config.rxQueueDepth ||
        config.rxQueueDepth > RX_CAPACITY)
        return false;
    if (!task_) {
        const auto task = xTaskGetCurrentTaskHandle();
        const int core = xTaskGetCoreID(task);
        if (core < 0 || core >= portNUM_PROCESSORS)
            return false;
        task_ = task;
        core_ = core;
    }
    if (!taskValid())
        return false;
    epoch_ = epoch;
    capacity_ = config.rxQueueDepth;
    retiring_ = pending_ = busOff_ = false;
    receiveBoundaryKnown_ = false;
    receiveBoundaryUs_ = 0;
    clockKnown_ = false;
    lastClockUs_ = 0;
    events_ = TwaiEvents();
    head_ = count_ = 0;
    twai_onchip_node_config_t configNative = {};
    configNative.io_cfg.tx = static_cast<gpio_num_t>(config.txPin);
    configNative.io_cfg.rx = static_cast<gpio_num_t>(config.rxPin);
    configNative.io_cfg.quanta_clk_out = static_cast<gpio_num_t>(-1);
    configNative.io_cfg.bus_off_indicator = static_cast<gpio_num_t>(-1);
    configNative.bit_timing.bitrate = config.bitrate;
    configNative.bit_timing.sp_permill = config.samplePointPermill;
    // Hardware retransmits until ACK (DEC-4): link-level, not an application retry, and
    // bounded only by the owner's TX lifetime (guide rule C7). A pending frame is retired
    // only by deleting the node. Single-shot stays a bench option, not this default.
    configNative.fail_retry_cnt = -1;
    configNative.tx_queue_depth = 1;
    // Timestamp disabled: the reviewed S2/S3 HAL has no wire-arrival timestamp.
    lastError_ = twai_new_node_onchip(&configNative, &node_);
    if (lastError_ != ESP_OK)
        return false;
    twai_event_callbacks_t callbacks = {};
    callbacks.on_tx_done = txDone;
    callbacks.on_rx_done = rxDone;
    callbacks.on_state_change = stateChanged;
    callbacks.on_error = error;
    lastError_ = twai_node_register_event_callbacks(node_, &callbacks, this);
    if (lastError_ != ESP_OK)
        return false; // Keep handle for explicit retirement.
    twai_mask_filter_config_t filter = {};
    lastError_ = twai_node_config_mask_filter(node_, 0, &filter);
    if (lastError_ != ESP_OK)
        return false;
    lastError_ = twai_node_enable(node_);
    enabled_ = lastError_ == ESP_OK;
    portENTER_CRITICAL(&mux_);
    refreshReceiveBoundary();
    portEXIT_CRITICAL(&mux_);
    return enabled_;
}
bool IdfTwaiDriver::stop() noexcept {
    if (!task_ && !node_)
        return true;
    if (!taskValid())
        return false;
    portENTER_CRITICAL(&mux_);
    retiring_ = true;
    portEXIT_CRITICAL(&mux_);
    if (node_) {
        // Query real state: BUS_OFF and disabled share an SDK enum. Never recover
        // or re-enable the old node: both can restart its retained transactions.
        twai_node_status_t status = {};
        lastError_ = twai_node_get_info(node_, &status, nullptr);
        if (lastError_ != ESP_OK)
            return false;
        if (status.state != TWAI_ERROR_BUS_OFF) {
            lastError_ = twai_node_disable(node_);
            // Bus-off can arrive after the query, and retransmission makes that a
            // normal path. Deletion accepts this state, so it is not a failed stop.
            if (lastError_ == ESP_ERR_INVALID_STATE) {
                const esp_err_t disabled = lastError_;
                lastError_ = twai_node_get_info(node_, &status, nullptr);
                if (lastError_ != ESP_OK)
                    return false;
                if (status.state != TWAI_ERROR_BUS_OFF) {
                    lastError_ = disabled;
                    return false;
                }
            } else if (lastError_ != ESP_OK) {
                return false;
            }
        }
        enabled_ = false;
        // Exact S2/S3 same-core proof: HAL masks peripheral interrupts before
        // deinit; deletion frees the ISR before buffers. See SDK evidence table.
        lastError_ = twai_node_delete(node_);
        if (lastError_ != ESP_OK)
            return false;
        node_ = nullptr;
    }
    pending_ = busOff_ = false;
    receiveBoundaryKnown_ = false;
    receiveBoundaryUs_ = 0;
    clockKnown_ = false;
    lastClockUs_ = 0;
    events_ = TwaiEvents();
    head_ = count_ = 0;
    return true;
}
TwaiSubmit IdfTwaiDriver::submit(const MotorControlCAN::Frame& frame, uint32_t serial) noexcept {
    if (!taskValid() || !node_ || !enabled_ || !serial || !MotorControlCAN::validateFrame(frame))
        return TwaiSubmit::FAILED_UNSENT;
    portENTER_CRITICAL(&mux_);
    if (retiring_ || pending_ || events_.fault || events_.rxDropped || busOff_) {
        portEXIT_CRITICAL(&mux_);
        return TwaiSubmit::FAILED_UNSENT;
    }
    if (count_) {
        // Captured RX was not routed yet: a reply can settle this request first.
        portEXIT_CRITICAL(&mux_);
        return TwaiSubmit::DEFERRED;
    }
    // Keep the final captured-RX/fault guard and SDK handoff indivisible to this
    // core's ISR. The pinned SDK's single-outstanding path only nests its event
    // lock and starts HAL TX; it does not wait or call callbacks synchronously.
    tx_ = twai_frame_t();
    tx_.header.id = frame.id;
    tx_.header.dlc = frame.dlc;
    tx_.header.ide = frame.extended;
    tx_.header.rtr = frame.rtr;
    tx_.buffer = txBytes_;
    tx_.buffer_len = frame.payloadLength;
    for (unsigned i = 0; i < frame.payloadLength; ++i)
        txBytes_[i] = frame.data[i];
    serial_ = serial;
    pending_ = true;
    submittedUs_ = esp_timer_get_time(); // Diagnostics: submission to TX-done timing.
    lastError_ = twai_node_transmit(node_, &tx_, 0);
    if (lastError_ != ESP_OK) {
        pending_ = false;
    } else {
        // Backlog S69 (2026-12-14): the owner hands work off at its own earlier processing time, and on
        // the S2 console path the last empty check came before that handoff, so a reply's interval
        // reached back to it and never qualified SDO service. A boundary proven here, after the handoff
        // and inside this critical section, starts the reply's interval after it. Same proof as any
        // other check: the software ring is empty (count_ was checked above) and a nonzero hardware
        // count keeps the prior boundary.
        refreshReceiveBoundary();
    }
    portEXIT_CRITICAL(&mux_);
    return lastError_ == ESP_OK ? TwaiSubmit::SENT : TwaiSubmit::FAILED_UNSENT;
}
TwaiEvents IdfTwaiDriver::events() noexcept {
    if (!taskValid()) {
        TwaiEvents failed;
        failed.fault = true;
        return failed;
    }
    portENTER_CRITICAL(&mux_);
    refreshReceiveBoundary();
    TwaiEvents result = events_;
    result.rxPending = count_ != 0;
    events_ = TwaiEvents();
    portEXIT_CRITICAL(&mux_);
    return result;
}
void IdfTwaiDriver::refreshReceiveBoundary() noexcept {
    if (!node_ || !enabled_ || retiring_ || busOff_ || events_.fault || events_.rxDropped || count_)
        return;
    // This pinned private LL read does not drain/clear hardware. Same-core
    // ownership excludes an SDK frame between FIFO pop and its RX callback.
    // Sample BEFORE the empty check: an arrival after the check is then no older
    // than this bound. This bounds frame completion, never its start bit.
    const int64_t sampled = esp_timer_get_time();
    if (sampled < 0 || (clockKnown_ && uint64_t(sampled) < lastClockUs_)) {
        events_.fault = true;
        receiveBoundaryKnown_ = false;
    } else {
        clockKnown_ = true;
        lastClockUs_ = static_cast<uint64_t>(sampled);
        if (twai_ll_get_rx_msg_count(TWAI_LL_GET_HW(0)) == 0) {
            receiveBoundaryUs_ = lastClockUs_;
            receiveBoundaryKnown_ = true;
        }
    }
}
bool IdfTwaiDriver::receive(ReceivedFrame& frame, uint64_t cutoffUs) noexcept {
    if (!taskValid())
        return false;
    portENTER_CRITICAL(&mux_);
    refreshReceiveBoundary();
    const bool available =
        count_ != 0 && !retiring_ && !busOff_ && !events_.fault && !events_.rxDropped &&
        rx_[head_].receivedLatestUs <= cutoffUs;
    if (available) {
        frame = rx_[head_];
        head_ = (head_ + 1) % RX_CAPACITY;
        --count_;
    }
    portEXIT_CRITICAL(&mux_);
    return available;
}
bool IdfTwaiDriver::txDone(twai_node_handle_t, const twai_tx_done_event_data_t* event, void* p) {
    auto& self = *static_cast<IdfTwaiDriver*>(p);
    const int64_t done = esp_timer_get_time();
    portENTER_CRITICAL_ISR(&self.mux_);
    if (!self.pending_ || event->done_tx_frame != &self.tx_ || self.events_.txDone)
        self.events_.fault = true;
    else {
        self.events_.txDone = true;
        self.events_.transmitted = event->is_tx_success;
        self.events_.serial = self.serial_;
        self.pending_ = false;
        if (self.submittedUs_ >= 0 && done >= self.submittedUs_) {
            const uint64_t spent = uint64_t(done - self.submittedUs_);
            const uint32_t us = spent > UINT32_MAX ? UINT32_MAX : uint32_t(spent);
            TwaiTiming& t = self.timing_;
            if (t.txDone != UINT32_MAX)
                ++t.txDone;
            if (t.submitToDoneSumUs <= UINT64_MAX - us)
                t.submitToDoneSumUs += us;
            if (us < t.submitToDoneMinUs)
                t.submitToDoneMinUs = us;
            if (us > t.submitToDoneMaxUs)
                t.submitToDoneMaxUs = us;
        }
        self.submittedUs_ = -1;
        self.awaitingReplyUs_ = event->is_tx_success ? done : -1;
    }
    portEXIT_CRITICAL_ISR(&self.mux_);
    return self.wakeOwner();
}
bool IdfTwaiDriver::rxDone(twai_node_handle_t node, const twai_rx_done_event_data_t*, void* p) {
    auto& self = *static_cast<IdfTwaiDriver*>(p);
    uint8_t bytes[8] = {};
    twai_frame_t native = {};
    native.buffer = bytes;
    native.buffer_len = sizeof(bytes);
    const bool read = twai_node_receive_from_isr(node, &native) == ESP_OK;
    const int64_t observed = esp_timer_get_time();
    ReceivedFrame received;
    received.controllerEpoch = self.epoch_;
    received.frame.id = native.header.id;
    received.frame.extended = native.header.ide;
    received.frame.rtr = native.header.rtr;
    received.frame.fd = native.header.fdf;
    received.frame.brs = native.header.brs;
    received.frame.esi = native.header.esi;
    // Classical DLC 9..15 carries eight bytes and the SDK copies at most eight. Accept it:
    // dropping would latch loss and inhibit. Source conflict: see docs/adapters/twai_sdk.md.
    const bool validDlc = native.header.dlc <= 15;
    if (validDlc) {
        received.frame.dlc = static_cast<uint8_t>(native.header.dlc > 8 ? 8 : native.header.dlc);
        received.frame.payloadLength = received.frame.rtr ? 0 : received.frame.dlc;
        for (unsigned i = 0; i < received.frame.payloadLength; ++i)
            received.frame.data[i] = bytes[i];
    }
    portENTER_CRITICAL_ISR(&self.mux_);
    if (observed < 0 || (self.clockKnown_ && uint64_t(observed) < self.lastClockUs_)) {
        self.events_.fault = true;
        self.receiveBoundaryKnown_ = false;
    } else {
        self.clockKnown_ = true;
        self.lastClockUs_ = static_cast<uint64_t>(observed);
    }
    received.receiveBoundsKnown = self.receiveBoundaryKnown_ && observed >= 0;
    received.receivedEarliestUs = self.receiveBoundaryUs_;
    received.receivedLatestUs = observed < 0 ? 0 : static_cast<uint64_t>(observed);
    if (self.count_ == self.capacity_)
        increment(self.rxFull_);
    if (!read || !validDlc || !MotorControlCAN::validateFrame(received.frame) ||
        self.count_ == self.capacity_ || self.retiring_ || self.events_.fault)
        increment(self.events_.rxDropped);
    else {
        self.rx_[(self.head_ + self.count_) % RX_CAPACITY] = received;
        ++self.count_;
        if (self.count_ > self.rxHighWater_)
            self.rxHighWater_ = self.count_;
        if (self.count_ > self.timing_.rxHighWater)
            self.timing_.rxHighWater = self.count_;
    }
    if (self.awaitingReplyUs_ >= 0 && observed >= self.awaitingReplyUs_) {
        const uint64_t spent = uint64_t(observed - self.awaitingReplyUs_);
        const uint32_t us = spent > UINT32_MAX ? UINT32_MAX : uint32_t(spent);
        TwaiTiming& t = self.timing_;
        if (t.replies != UINT32_MAX)
            ++t.replies;
        if (t.doneToReplySumUs <= UINT64_MAX - us)
            t.doneToReplySumUs += us;
        if (us < t.doneToReplyMinUs)
            t.doneToReplyMinUs = us;
        if (us > t.doneToReplyMaxUs)
            t.doneToReplyMaxUs = us;
    }
    self.awaitingReplyUs_ = -1;
    portEXIT_CRITICAL_ISR(&self.mux_);
    return self.wakeOwner();
}
bool IdfTwaiDriver::wakeOwner() noexcept {
    // The SDK ORs every callback's result into its yield request (esp_twai_onchip.c, 5.5.5).
    if (!wake_ || !task_)
        return false;
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(task_, &woken);
    return woken == pdTRUE;
}
void IdfTwaiDriver::rxQueueHealth(uint8_t& depth, uint8_t& capacity, uint8_t& highWater,
                                  uint32_t& overflow) noexcept {
    portENTER_CRITICAL(&mux_);
    depth = count_;
    capacity = capacity_;
    highWater = rxHighWater_;
    overflow = rxFull_;
    portEXIT_CRITICAL(&mux_);
}
bool IdfTwaiDriver::takeTiming(TwaiTiming& output) noexcept {
    if (!taskValid())
        return false;
    portENTER_CRITICAL(&mux_);
    output = timing_;
    timing_ = TwaiTiming();
    portEXIT_CRITICAL(&mux_);
    return true;
}
bool IdfTwaiDriver::stateChanged(twai_node_handle_t, const twai_state_change_event_data_t* event,
                                 void* p) {
    auto& self = *static_cast<IdfTwaiDriver*>(p);
    portENTER_CRITICAL_ISR(&self.mux_);
    if (event->new_sta == TWAI_ERROR_BUS_OFF) {
        self.busOff_ = true;
        self.events_.busOff = true;
    }
    portEXIT_CRITICAL_ISR(&self.mux_);
    return false;
}
bool IdfTwaiDriver::error(twai_node_handle_t, const twai_error_event_data_t* event, void* p) {
    auto& self = *static_cast<IdfTwaiDriver*>(p);
    portENTER_CRITICAL_ISR(&self.mux_);
    increment(self.events_.busErrors);
    // One SDK callback covers a bus error, an arbitration loss or both (esp_twai_onchip.c).
    if (event->err_flags.arb_lost)
        increment(self.events_.arbitrationLost);
    self.events_.errorFlags |= event->err_flags.val;
    portEXIT_CRITICAL_ISR(&self.mux_);
    return false;
}
} // namespace MotorControlCANExample

# TWAI adapter SDK evidence

The selected interface is the ESP-IDF **v5.5.5 node API** in `esp_twai.h` and
`esp_twai_onchip.h`, reviewed at commit
`b774170ff46c393eeb5e495ea37936038d3f4f4f`. The initial SDK implementation targets
ESP32-S3; [the S2 review](twai_esp32s2.md) now covers that target separately.
The installed portable library has no ESP-IDF, Arduino or board
dependency. See [the adapter guide](../../adapters/twai/README.md) for application
ownership and configuration.

This review establishes SDK behavior from source. Host tests and firmware
compilation are separate checks; neither establishes physical CAN or motor
qualification. No board pins, transceiver, drive, motor, firmware, node or bitrate
has been inferred from the RS bench.

## Version identity

pioarduino platform **55.03.311** selects Arduino **3.3.11**, whose
[dependency template](https://github.com/espressif/arduino-esp32/blob/3.3.11/package/package_esp32_index.template.json)
identifies `esp32-arduino-libs` as `idf-release_v5.5-b774170f-v1`.
The locally inspected `C:/p55s` packages report Arduino 3.3.11 and IDF v5.5.5
`b774170ff46`. SHA-256 hashes of all three installed public node API headers
match the original files at the full SDK commit above.

The default `C:/Users/Honza/.platformio` packages inspected during this audit
contain Arduino 3.2.0 and older IDF libraries. An installed platform manifest
alone does not prove that its requested framework has been resolved. Builds must
inspect the actual selected packages. Native ESP-IDF uses the same v5.5.5 pin.

[twai_sources.json](twai_sources.json) records original source URLs, the exact
commit and SHA-256 hashes. It contains provenance, without copied SDK source.
The [official v5.5.5 guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/peripherals/twai.html)
provides API context; the pinned implementation resolves details below.

## Retransmission consequences (DEC-4)

Bytes leave for as long as a frame is pending. These follow from `fail_retry_cnt=-1`. Packet 11's read-only soak on the S2, two specimens and about 13 minutes with no TPDO load, recorded no TX rejection, controller error or bus-off (`txRej=0`, `twaiErr=0`, `twaiFlags=0`, `busOff=0` in `docs/bench/20261103T0115Z-soak-stop`). So none of the cases below occurred there. Later runs are in the [soak report](../reports/2026-11-03_overnight_soak.md). A no-ACK then occurred naturally on 2026-11-03, measured in the first bullet. No bus-off, late-error or loaded case has been induced or observed.

- A no-ACK frame has no limit, timer or abort in the SDK. It stays ACTIVE, stalls the interface for every axis and raises one interrupt and `on_error` per attempt on the owner's core. Only an application-started owner recovery, which deletes the node, ends it. *Measured on the S2 at 1 Mbit/s, 2026-11-03, after both drives stopped acknowledging* ([unattended report](../reports/2026-11-03_unattended_bench.md#after-the-campaign-new-image-error-history-final-state)):
  - One SDO request retried for 4.9 h, until a reflash, at about 7,250 `on_error` per second, all `ack_err` (`0x10`).
  - TEC rose to 128 (error passive) and stayed there, REC stayed 0, and no bus-off occurred. That fits ISO 11898-1, under which an error-passive transmitter's ACK error does not raise TEC.
  - The largest service gap stayed under 4.7 ms, and the free stack was unchanged.
  - Every request for the other node timed out before transmission, with nothing left unresolved.

  The rate fits one attempt of about 138 bit times. This was one controller, one cable and one firmware; nothing here shows what a drive does with the frame once it answers.
- A frame past its deadline can still be ACKed and take effect arbitrarily late, including on a rebooted drive. Boot-up or rebinding does not stop it.
- **Retired does not mean undelivered.** A frame can complete before `esp_intr_disable`, with its report discarded by `stop()`, or between that call and reset mode, silently. An attempt in its final bit at reset may already have been accepted.
- A late error followed by retransmission can deliver a frame twice, so a duplicate reply could reach a later transaction. CAN general knowledge, no retained source.
- One frame can now reach bus-off alone, under a stuck or miswired bus. Whether its TX-done fires and what `is_tx_success` reads there are not established.
- `busErrors` counts every `on_error`, including arbitration loss. It is a diagnostic, not a fault.
- `LL:277-279` warns a later command can overwrite a latched TX bit. A lost TX command would look like a pending frame, with no TX-done and no error. A real retry loop produces `ack_err`, which separates the two on the bench.
- `twai_node_transmit` returning non-OK proves the frame was neither mounted nor started and gets no callback (`esp_twai.c:137-138`, `onchip:579-606`). The IDF driver therefore never returns `FAILED_UNCERTAIN`; the value exists for adapters without that proof.

## TX lifetime, NO_LISTENER and restart (prompt 55)

The SDK has no TX timeout, so the owner keeps one: `CanBusOwner::setTxLifetime`, default `DEFAULT_TX_LIFETIME_US` = 100 ms, `0` disables it. The default is host policy, not a device fact: the S2 owner consumed each TX report about 3 ms after handoff, service gaps reached 4 to 6 ms, a frame can wait behind the other channels at one submission per pass, and 100 ms equals the bench SDO response timeout. The submit-to-done maximum under PDO load is still unmeasured.

- The lifetime starts when the frame reaches the SDK (`noteSubmitted`), or at the owner handoff when no submission is reported; a held handoff never starts it. A frame with no final report within its lifetime is expired once: counted (`Stats::txExpired`, `OwnerResources::txExpired`) and logged (`TX_EXPIRED`). The frame stays possibly sent and may still leave; a late final report retires it, and nothing is resent. Nothing is counted expired while a recovery is pending.
- The interface enters NO_LISTENER (`CanBusOwner::noListener`, `LISTENER` diagnostics). Ordinary admission returns `BusAdmission::NO_LISTENER` with nothing sent, and ordinary work already queued does not start (it keeps its own queue cutoff); NMT and SYNC admission are unchanged; urgent work, best-effort stops and explicit markers stay admissible, so one ACKed frame can end the state, while the owner's automatic resync steps wait until it ends (on an absent bus an automatic marker would be one more unacknowledged frame). A valid current-epoch receive whose capture is not known to precede the state, or a matching positive TX report, ends it. It survives a recovery and restores no identity, route freshness or motion readiness.
- Nothing restarts by itself. The restart entry point is the existing explicit `recover()`, single-flight and logged. Bus-off, receive overflow and TX expiry are latched in `RecoveryCompletion::causes`; a cause reported during a recovery stays for the next one, a failed recovery hands its causes back, and a `RETIRED` closure clears them and reports each pending SDO handoff to the adapter as locally retired, possibly sent (retired does not mean undelivered, above). The application decides when to call it: explicitly, or through prompt 74's schedule.

The unplug trial in prompt 55's bench list measures expiry, one restart and both nodes resynced on this fixture.

**Controller error counters (communication practice C5).** `TwaiAdapter::readErrorCounters(nowUs, out)` returns the controller state, TEC and REC read through `twai_node_get_info` (`esp_twai.h:108`, `twai_node_status_t`), the count of error callbacks (`busErrors`) and of those carrying `arb_lost` (`arbitrationLost`, `hal/twai_types.h:46`), each with its change since the previous read, the previous state and the read time. They are bus evidence: they locate no node or cable segment, never make a node `OFFLINE` and have no built-in threshold (thresholds are caller settings, to measure). What IDF 5.5.5 does not give: a separate bus-error count (`twai_node_record_t::bus_err_num` counts every error ISR, arbitration loss included, `esp_twai_onchip.c:222-226`), so `busErrors` counts callbacks, and one callback can carry both flags; a hardware RX overrun count (the adapter's `rxDropped` counts software drops only); and a bus-off count (the owner's `busOffEvents` covers it).

Hardware retransmission (DEC-4) is a link mechanism, not an application retry: it has no retry class and is bounded only by the TX lifetime. Single-shot transmission stays an option to evaluate on the bench, not a default.

## Reviewed SDK behavior

All source paths in this table are relative to the pinned ESP-IDF repository.
`onchip` means `components/esp_driver_twai/esp_twai_onchip.c`; `HAL` means
`components/hal/twai_hal_v1.c`; `LL` means
`components/hal/esp32s3/include/hal/twai_ll.h`.

| Evidence | Original source | Adapter contract |
| --- | --- | --- |
| `twai_node_transmit` accepts a frame pointer and can mount it for later transmission. | `onchip:575–631`; `include/esp_twai_types.h`, `twai_frame_t` | SDK acceptance means submission only. The adapter owns immutable frame metadata and bytes until checked completion or successful deletion. |
| TX completion supplies the exact `done_tx_frame` pointer and `is_tx_success`. | `onchip:283–289` | Match the active owned slot and its recorded request/generation. Callback evidence is copied; the borrowed SDK event is never retained. Wire TX success is distinct from endpoint acceptance and motion completion. |
| HAL v1 selects single shot whenever retry count differs from minus one, and clears it for minus one. There is no retry limit: values above zero still mean single shot on S2 and S3. | `HAL:370–378`; `LL:285–299`; `hal/CMakeLists.txt:138–142` compiles v1 for both targets | Configure `fail_retry_cnt=-1` (DEC-4): hardware retransmits after arbitration loss, an error frame or no ACK. That is inferred from `tr` without `at` and general CAN; no SDK test or measurement covers it. No SDK second transaction is submitted while one is active, and no application replay follows errors or recovery. |
| Error callbacks and state callbacks are separate from TX completion. | `onchip:221–255` | Preserve controller errors, bus-off and TX outcomes independently. An error event cannot manufacture an endpoint result. |
| Disable stops the controller but retains `hw_busy`, current frame and queue. Enable can restart the retained current frame. | `onchip:452–510`; `HAL:165–172` | Disable alone is insufficient retirement. Delete the old node before creating a replacement. Never enable an old node to recover owner work. |
| Bus recovery can restart transactions remaining in the old SDK queue. | `onchip:246–253`, `:545–554` | Do not call old-node `twai_node_recover()` for owner recovery. Recovery destroys the old node and creates a fresh one after retirement. |
| Delete permits the SDK bus-off/disabled state, deinitializes hardware, resets/disables clocks and frees interrupt/queue storage. | `onchip:309–356` | Running shutdown requires successful disable then delete. Confirmed bus-off permits direct delete. Successful teardown retires local pending TX; it cannot retract an already transmitted frame or settle its external effect. |
| ESP32-S3 clock-source enable/disable returns `ESP_OK` unconditionally at this pin. | `components/esp_hw_support/port/esp32s3/esp_clk_tree.c:71–75` | The post-HAL clock-source error return in deletion is unreachable for this selected target. Other targets need a fresh lifecycle review. |
| RX parsing is permitted only during `on_rx_done`. Data copy is capped by the supplied buffer length and eight-byte hardware limit; original DLC is retained. | `components/esp_driver_twai/esp_twai.c:151–157`; `onchip:651–663`; `LL:724–770` | Receive into an owned eight-byte buffer, then validate DLC and flags before publishing. Normalize a Classical DLC of 9..15 to eight bytes; the SDK copies at most eight. Sources conflict on such frames: `twai_types_deprecated.h:40,138` calls DLC above eight noncompliant, no ISO copy is retained and S2/S3 FIFO behavior on them is unmeasured. RTR preserves the normalized requested length (9..15 becomes 8) and publishes no payload bytes. |
| S3 HAL has no hardware timestamp. With a configured timebase, the receive parser falls back to `esp_timer_get_time()`. | `HAL:382–389`; `onchip:440–449`, `:651–663` | Keep exact physical arrival time unknown. The pinned read-only FIFO-count probe and ISR observation now supply separate [conservative receive bounds](twai_receive_time.md); no ISR latency is assumed. The application supplies explicit monotonic owner time; 64-bit ESP timer access requires no adapter wrap extension. |
| Full-open filter `id=0, mask=0` disables the HAL software distinction between standard and extended IDs. | `HAL:111–123`, `:443–449` | Accept both formats and route in the cooperative owner. Required heartbeat, PDO and EMCY traffic must remain visible. |
| SDK TX queue depth must be at least one; storage holds frame pointers. | `onchip:679`, `:698`, `:597–606` | Configure depth one and keep it unused by submitting one active SDK frame at a time. The adapter's bounded software FIFO is separate. |
| Hardware FIFO overrun can discard RX frames without a public overflow callback or counter. | `onchip:258–278`; `HAL:426–439` | Adapter ring overflow is observable; hardware RX completeness is not promised. A larger application ring cannot prove that hardware lost no frames. |
| SDK ISR drains hardware RX while the FIFO is nonempty. | `onchip:258–278` | Adapter callbacks copy bounded data and sample the ESP timer. The underlying SDK loop has no fixed per-interrupt frame budget; service latency needs physical measurement. |
| Node object is allocated from internal RAM. Queue/event storage capabilities depend on cache-safe configuration. | `onchip:684–700`; `components/esp_driver_twai/twai_private.h:50–60` | Keep the callback context and adapter ISR storage in internal RAM. Initial support requires cache-safe ISR execution and power management disabled. |
| Cache-safe registration checks callback placement; reachable code and data must also be available while cache is disabled. | `onchip:362–370`; `components/esp_driver_twai/Kconfig`, `linker.lf` | Do not enable cache-safe execution merely by decorating an entry point. That configuration needs a separate complete call/data placement review. |
| S3 has one Classical CAN controller and one mask filter. | `components/soc/esp32s3/include/soc/soc_caps.h:412–418`; `LL` | Preserve 11/29-bit IDs and data/RTR. Reject FD, BRS and unsupported metadata before submission. An external CAN transceiver is required. |

Direct deletion after confirmed bus-off is a source-backed exception for this
pin and target: `_node_delete` accepts the SDK bus-off value; HAL deinitialization
masks peripheral interrupts; S3 clock teardown resets the controller before
freeing the interrupt and queue. The same-core owner prevents a concurrently
executing ISR during this task sequence. Power management and cache-safe
execution remain disabled. This does not establish a generic cross-target API
promise for deleting any live controller.

Interrupt creation and deletion must run on the same pinned owner task/core.
Espressif's [interrupt allocation requirements](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/system/intr_alloc.html)
require freeing external interrupts on their allocation core. This is especially
relevant because `_node_destroy` ignores the return value of `esp_intr_free`.
Do not treat a cross-core teardown attempt as evidence of retirement.

### Final handoff and GPIO validation

The final copied-RX/fault check and `twai_node_transmit(..., 0)` share one driver
critical section. This prevents a captured boot-up callback from entering between
the guard and SDK admission. Physical arrivals while interrupts are masked are
still unobserved; this lock provides no new remote freshness guarantee.

This relies on the reviewed single-outstanding-frame, same-pinned-core contract.
`onchip:283-301` calls TX completion before clearing `hw_busy`, but the owner task
cannot resume until that ISR finishes. The next submission therefore takes the
idle direct path at `onchip:591-595`. Its `xEventGroupClearBits` only nests a
critical section (`components/freertos/FreeRTOS-Kernel/event_groups.c:488-513`),
then the SDK mounts the frame and calls HAL without a queue wait or synchronous
callback. Xtensa `portable/xtensa/port.c` restores interrupts only at the outermost
critical exit. A different SDK, scheduler or submission policy needs a fresh review.

`components/esp_driver_gpio/include/driver/gpio.h:25-29` shifts `1ULL` by the pin
after checking only the lower bound. The driver checks `< GPIO_NUM_MAX` before
using those macros. The pinned S3 mask excludes GPIO22-25 and permits GPIO46;
board/transceiver suitability remains an independent application requirement.
The manifest now includes the GPIO and FreeRTOS sources supporting these facts.

## Selected bounds and failure behavior

The adapter reserves `CHANNELS + 2` software TX slots for CANopen and four
separate slots for raw work. Queued work, the single SDK-active frame and unread
reports occupy those slots. Raw work cannot fill the CANopen pool. When raw
work is queued, an eligible stop ranks ahead of raw, which ranks ahead of
ordinary SDO. An SDK-active frame can keep transmitting until the controller
reports or proves retirement. The driver has a sixteen-entry RX ring, one TX
completion mailbox and sticky fault/state/counter evidence. These are configured
bounds. Throughput and service gaps depend on the fixture and workload.

RX and TX callbacks copy bounded values into application-owned internal RAM;
state/error callbacks retain sticky bounded evidence.
They do not route protocol traffic, print, sleep or call the owner recursively.

**Event wake (prompt 56).** With `IdfTwaiDriver::setOwnerWake(true)`, which both ESP-IDF mains set,
the TX-done and RX callbacks also give the task that started the driver one task notification
(`vTaskNotifyGiveFromISR`, index 0), after their critical section, and return the SDK's yield request;
the pinned SDK ORs the callbacks' results into its `portYIELD_FROM_ISR` (`esp_twai_onchip.c`). The
error and state callbacks never notify: a no-ACK storm raises thousands of error callbacks per second.
`EspProbePlatform::idle` waits with `ulTaskNotifyTake(pdTRUE, 1)`, so a pass starts on the next event
or tick. An event given during the pass is taken at once and the next pass starts without blocking, but
after `UNBLOCKED_PASSES` (4) such passes in a row it sleeps to the next tick, so the idle task (and the
task watchdog's idle check) and lower-priority work keep running under any traffic. The bound counts
passes, not ticks: measured passes are often longer than a tick. The wake changes only when the owner runs.
The proof premises above are unchanged: one SDK frame in flight, callbacks that copy bounded values and
never call the owner, TX reports consumed by the owner before the next submission, and the RX-first
submission guard. Nothing else on the owner task may take notifications while the wake is on.
Ring or mailbox overflow faults the adapter and prevents silent success. Pending
work remains unavailable for fresh execution until explicit retirement succeeds.
Raw diagnostic tracing must not consume frames from normal dispatch.

Shutdown and recovery preserve the owned SDK frame and context when teardown
fails. The callback context remains alive for the entire node lifetime, including
after a TX callback. New work remains blocked. A successful delete retires local pending work;
a new node starts with new ownership evidence. No recovery step sends NMT,
enables a drive, clears a drive fault or replays a previous motor write.

## Rejected interface and remaining limits

The legacy `driver/twai.h` receive wrapper is not selected. At this pin,
`components/driver/twai/twai.c:819` zero-fills using eight minus the returned DLC,
while HAL/LL preserve the original four-bit DLC. A received DLC above eight can
therefore reach an invalid `memset` length before an adapter can reject it. The
node API performs the bounded copy directly and permits validation afterward.
This is a source finding; no malformed live traffic was generated.

Original ESP32 errata handling can retransmit a saved frame after a peripheral
reset, including an explicitly documented duplicate-send possibility in
`HAL:344–352`. Initial S3 support does not establish support for that target or
for another SDK release. Firmware compilation, electrical behavior, bus-off
reproduction, sustained load, memory use and maximum service gaps remain separate
verification and qualification evidence.

## Listen-only mode, the silent transceiver input and the bench capture

Reviewed 2026-11-06 for [bench continuation packet 4](../reports/bench_closure_18_33/packet_4.md),
against the same pinned SDK. These are source facts and the reasons for the bench capture's design.
Nothing here is a physical measurement.

| Evidence | Original source | Consequence |
| --- | --- | --- |
| The node API offers a hardware listen-only mode, "will not influence the bus (No transmissions or acknowledgments)". It is a creation flag only. | `include/esp_twai_onchip.h:36` (`flags.enable_listen_only`); `onchip:676`, `:768-771` copy it into the HAL configuration; `esp_twai.h:24-149` has no call that changes the mode of an existing node | Entering listen-only means deleting the running node and creating another, which is the owner's recovery path: every reservation and node's freshness is invalidated and a new epoch begins, and the exit needs a second recreation. |
| The HAL writes the mode only in reset mode, when a node is enabled. | `HAL:142-163` (`twai_hal_start`, mode set at `:144`); S2 `LL:251-264` ("Must be called in reset mode"); called from `onchip:463` | A running node cannot be switched, by the SDK or by the adapter. |
| In listen-only mode `twai_node_transmit` returns `ESP_ERR_NOT_SUPPORTED`. | `esp_twai.h:121`; `onchip:587` | A software check before the queue, the same kind of guarantee as the bench's own gate. |
| A listen-only node may be created with no TX pin. | `onchip:129`, `:142` | Not usable here: the old node's deletion leaves the TX signal routed to GPIO17 ([S2 review](twai_esp32s2.md)), and the level after clock gating is unmeasured. |
| The ESP32-S2 controller in listen-only mode "will still transmit dominant bits when it detects an error (i.e., as part of an active error frame)". The SDK's workaround sets REC to 128 before leaving reset, so the controller stays error passive. | `components/driver/twai/Kconfig.twai:52-61` (`CONFIG_TWAI_ERRATA_FIX_LISTEN_ONLY_DOM`, default y for S2); applied only under `#ifdef` at `HAL:147-157` | The option lives in the legacy `driver` component's menu (`Kconfig.twai:1-2`, sourced from `components/driver/Kconfig:3`). The S2 bench builds with `set(COMPONENTS main)` (`examples/s2_bench/CMakeLists.txt:2`) and does not require `driver`, so its resolved `sdkconfig` has no such option (checked in the packet 7 and packet 4 `s2` gate outputs). In this build, listen-only alone would not keep the controller from driving error flags. |
| Normal mode acknowledges every correctly received frame and sends error flags; single-shot (retry count 0) only stops retransmission of a frame of its own. | ISO 11898-1 general CAN behavior; `HAL:370-378` | No SDK mode of a running normal node suppresses acknowledgements. |

NXP's TJA1051 product data sheet, Rev. 9 of 28 November 2017, §7.1.2 and Table 4 (page 5):
"A HIGH level on pin S selects Silent mode. In Silent mode the transmitter is disabled, releasing
the bus pins to recessive state. All other IC functions, including the receiver, continue to operate
as in Normal mode." §7.2.2 (page 6): pin S has an internal pull-down, so a floating S selects
Normal mode. Table 7 gives the S input HIGH threshold as 0.7·VIO. The document was fetched from
`https://www.nxp.com/docs/en/data-sheet/TJA1051.pdf` on 2026-11-06 (SHA-256
`6637cd500dda3c1c951ce29bed7fe909f11f9a3bef64b096dbb486827add9f11`). It is not retained in this
repository, and the TJA1051TK/3 on the board is a user report.

**Selected design.** The bench capture ([`SilentCapture`](../../examples/s2_bench/SilentCapture.h))
keeps the running node in normal mode. It closes a software transmit gate at the last point before
the SDK (`SoakTwaiTap`'s submit, the only caller of `IdfTwaiDriver::submit`, the only caller of
`twai_node_transmit` at `IdfTwaiDriver.cpp:195`). Only then does it request the TJA1051 silent
level on GPIO18. Entry requires established local retirement, so no frame of ours is in the SDK or
the controller for hardware retransmission to repeat. This application calls neither
`twai_node_recover` nor any other SDK transmit path.

**What stays open.** With the controller in normal mode it still drives its acknowledgement and
error-flag bits onto TXD. Only the transceiver's Silent mode keeps them off the bus, and only if
GPIO18 really reaches pin S at a valid level. A successful `gpio_set_level` requests a level and
measures nothing. Neither the request nor a capture that received frames proves that the S2 sent
no ACK or error flag. Physical no-ACK and no-TX need an independent observer on the bus. A
connected but unintegrated PCAN-USB does not count.

When both drives are powered, each acknowledges the other's frames, so a silent S2 changes
nothing they can see. A frame that only the S2 would acknowledge, such as one from the only
powered drive, then loses its ACK. That drive retransmits, and its error counter rises. The S2's
controller, still in normal mode, would read its own dominant ACK back as recessive. That is a bit
error under the CAN 2.0B rule, which exempts only a recessive bit sent in the arbitration field or
the ACK slot. The S2 would drop each attempt and raise its own error counters. This is general CAN
knowledge, unmeasured on this board, and an open or miswired TX path would look the same.

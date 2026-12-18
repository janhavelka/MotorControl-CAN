# Version 2 fixture checklist

Historical record through 17 December 2026. Use the [current driver scope](../../driver/README.md) to select tests. Hardware listed here also covers optional application and board tests.


The owner returned on 2026-12-05. The [absence rules](../../COMMON.md#owner-absence-20-november-to-about-4-december-2026)
and [prompt 66 report](../../../reports/prompt_66.md) describe the earlier campaign.

### Deferred to owner return

These steps need a person, a particular fixture or further review. Some belong
to an archived software prompt. See [completed bench checks](README.md#completed-bench-checks)
for the observations already recorded.

| From | What to do at the bench | What it helps verify |
| --- | --- | --- |
| all | Power-cycle both drives and read back their identity, input/output settings (`2400`), pulses per turn (`2201`), loop mode (`2500`), heartbeat interval (`1017`) and first broadcast feedback message (TPDO1). Both drives later retained `1017=1000` across a cold restart. Use a fresh baseline for the switch fixture. | Clears temporary settings and retained fault or halt states (S20/S21) and gives a fresh baseline (77 O1). |
| 19, 29 | Watch the drive's fault LED just before, during and after one read of its fault history (`1003`). | Whether that read affects the fault indication (H03/DEC-1, Q20). Camera 2026-12-09 (runs 012, 013): both LEDs stayed on through the reads; the mono camera saturates, so a colour change is not visible and the row stays open. |
| Prompt 21 | Measure DO0 through DO2 against their common terminal (DOCOM) during the reviewed `2400:0E=4` write. | Which physical output changes (P4, Q06). |
| Prompt 22 | Provide the motor's rated current and a probe that can measure the current in a motor phase. | Tuning checks against the real current and motor rating (T1/T2). |
| 27, 47, 51, 54 | Connect a PCAN-USB adapter in listen-only mode to record bus traffic independently of the controller. | Which messages reach the wire, how busy it is, and how much message timing varies (TWAI Q1/Q4, Q18, Q27, HM8). |
| 27, 78 | Use the PCAN-USB to send full-bus test traffic, including frames with unusual values in their length field (DLC 9-15). Prompt 78's levers wait for backlog S33. | ESP32 CAN-controller receive behavior, including rates above about 2,500 messages per second (TWAI Q6). |
| 28, 48 | Attach a logic analyzer to board pins GPIO17, GPIO18 and GPIO43 and the transceiver's S pin. | Whether the board starts in the expected quiet state, and whether missing console bytes were present on the wire. |
| 30, 31, 35, 57 | Observe the shaft directly during the release and stop checks. Check holding torque, actual standstill and distance traveled before stopping. | The real effects of releasing or stopping the drive (Q11, Q12). Camera 2026-12-09 ([campaign](../../../bench/20261209-attended/README.md)): no shaft motion at any release; quick stops from 30 to 60 rpm took under about 100 ms. Holding torque is not visible to a camera, so the row stays open. |
| Prompt 32 | Count LED flashes during a naturally occurring alarm. For the position-clear test (`2302`), mark the shaft and have the cutoff available. | Which alarm the LED indicates and whether clearing the reported position affects the physical reference (Q14). |
| 36, 58, 77 | Run the trial that simulates switch changes (77 O2), then wire the home switch and the two travel-limit switches to digital inputs DI0 through DI2 (77 O3). | Home direction and reference, travel-limit reactions and drive-side position limits (`2202`, Q05, 77 O4). See Q04, Q11, Q14 and Q21 for homing. |
| 39, 57, 61 | With someone present, take a full backup, run the settings save (`2300=2`), then power-cycle and check torque. | Which settings survive the restart and what the drive does when it comes back (Q15, 57 save proof, 61 S1-S4). **Partly done 2026-12-10/11** ([campaign](../../../bench/20261210-attended/README.md), runs 095 to 116, 214 to 247, 294 to 307, 517 to 530): on node 1, saves (`2300`=2) kept the released mode 1, `2201`, the ramps and `1017` 1000 across power cycles; an unsaved RPDO4 map was lost. Torque after the restart was not measured. [Node 2 retained 1017 at 1000 ms](../../../bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector) after one save. Actual position reset to zero while the target stayed at 1000. |
| 51, 54, 61 | Node 1 exposed the RPDO2 target before SYNC. Check trigger behavior and withdrawal before attempting coordinated starts. | Whether the drives start together, by how much their starts differ, and how a stored start can be cleared (M09/Q28, a2/c, M16, R1). Prompt 61 R2: an RPDO `000B` to a released and to an enabled stationary drive, then the RPDO event-timer watch. |
| Prompt 48 | Supply OL86-C, CL57-C and OL57-C drives on appropriate test fixtures. | Baseline behavior for each related model. |
| 62, 69, 71 | Wire the separate stop line with its optocoupler and watchdog chip, plus switches, relay, brake and LEDs. Then run the planned disconnect, controller power-off and CAN-unplug trials. | What the drive and physical outputs do when the controller, power or bus connection is lost (62 item 5, 69 item 6, 71 item 3, 54 DI5/6). |
| 67, 71, 76 | Supply the ESP32-S3 and other planned boards with their exact hardware and memory configurations. | Board-specific checks, including external RAM (PSRAM) and repeating the fixtures on S3 (67 items 1-5, 76, 71). |
| Prompt 70 | Partly done 2026-12-05 (prompt 66): startup with powered drives, save/load across an MCU reset and the software reset reason on image `736ce271`, and CANopen Reset Node of node 2 (run 299). Remaining: the task-watchdog reset reason (the image lacks the panic, backlog S32), the already-powered startup with node 1's power-on `1017=0` (stalled on image `76fa63b3`, S31), and a natural drive power cycle with the reboot recheck. 2026-12-11 ([campaign](../../../bench/20261210-attended/README.md), B15, runs 401 to 414): checked startup with powered drives finished; node 2 at heartbeat 0 answered, so S31 did not reproduce; a drive power cycle (PC8) ran the reboot recheck and `startup ack`. The task-watchdog reset reason remains. | Startup reports, flash guard and persistence, MCU reset classification, drive reboot recheck and acknowledgment without re-enable. |
| Prompt 72 | For the attended check of the S21 persistent enable fault, reproduce the condition and power-cycle the drive. | The guard against the condition that makes later enable requests fail (72 step 2). |
| Prompt 59 | Attend the test above 3,000 rpm and the position probe. The limit at `2201=25600` was narrowed unattended on 2026-12-05 (node 1: 4250 rpm clean, 4375 rpm FF05, cleared without a power cycle; [prompt 66 report](../../../reports/prompt_66.md)). | The remaining speed and pulse-rate boundaries for this drive (59). |

#### Choices for the attended switch fixture

- **Choose what happens if a switch wire breaks.** For example, with the
  positive-limit wire unplugged, the drive should report the behavior chosen
  for the fixture. A normally open switch (contacts apart at rest) uses the
  default input setting and leaves a broken wire looking inactive. A normally
  closed switch (contacts joined at rest) makes a broken wire look like an
  active limit after the drive's input setting is reversed. That setting must
  be reapplied after power-up or saved in a separately approved and verified
  step.
- **Choose how to operate the switches during testing.** A person can press a
  pushbutton to check, for example, that the home input changes. A pushbutton
  is simple and gives variable timing. A controller-driven relay or
  optocoupler (an electrically isolated switch) gives repeatable pulses and
  needs extra wiring and an output check. [Prompt 77](77_switch_ready_homing_limits.md)
- **Choose the instrument by what needs to be seen.** If the question is
  whether the controller sent a CAN message, use a second, listen-only CAN
  adapter. If the question is how long a pin stayed high, use a logic
  analyzer. Each can be set up separately for the matching checklist rows.

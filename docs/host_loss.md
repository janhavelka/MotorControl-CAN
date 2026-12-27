# When the host MCU fails

This guide covers what happens to the drives when the MCU that runs this library crashes, hangs, resets, loses power
or loses its CAN connection, and how such systems are usually protected. Most of the protection is board hardware and
application firmware, not library code; the library's part is listed in [What the library does](#what-the-library-does).
Nothing here is safety-rated. A certified emergency stop removes motor power by machine design.

Evidence labels: **documented** (vendor page or EDS), **measured** (bench report), **inferred** (reasoning, not a
drive fact), **practice** (general engineering practice, not Lichuan evidence).

## Short answer

- Nothing documented makes a Lichuan CL86-C stop when its host goes silent. A move or a velocity run that was
  started is expected to carry on (inferred; not measured).
- The standard CANopen tool for this, a drive-side heartbeat consumer with a reaction, does not exist in this drive's
  object dictionary (documented, EDS).
- The usual protection is a wired stop line that is energized to run, gated by a hardware watchdog, into each drive's
  stop input (practice). The [drive input API and `StopLine` example](reports/prompt_62.md)
  and the [watchdog and I/O examples](reports/prompt_69.md) have host tests.
  The wired trials remain open.
- The ESP32's own watchdogs reset the MCU, but a reset alone does not stop a drive.

## What the Lichuan drive offers

| Mechanism | Status for CL86-C | Source |
| --- | --- | --- |
| Heartbeat consumer `1016` (drive watches the host's heartbeat) | Absent | EDS `LC_StepDriverCAN_V1.1.eds` object list (documented) |
| Error behavior `1029` (NMT reaction to a communication error) | Absent | EDS (documented) |
| Abort connection option `6007` (motor reaction to a lost host) | Absent | EDS (documented) |
| Quick-stop, shutdown, disable and fault reaction options `605A`, `605B`, `605C`, `605E` | Absent; only the halt option `605D` exists | EDS (documented) |
| Producer heartbeat `1017` (the drive sends its own heartbeat) | Present, default 0 (off) | EDS (documented); [backlog D10](backlog.md) |
| RPDO event timer `1400:05` | Present and set to 1000 on the bench drives. CiA 301 lets a receiver use it as a deadline for incoming RPDOs; whether the Lichuan reacts to a missing RPDO is unknown | [Prompt 51](reports/prompt_51.md) trial a2 (open) |
| NMT Stop sent by another node | Not a motor stop. A released node changed neither state nor position; a node running at 6 or 30 rpm in velocity mode kept its speed through NMT Stopped and Pre-operational until an SDO quick stop (4 of 4) | Measured 2026-11-06 ([backlog D15](backlog.md)) and 2026-11-16 ([M14](reports/2026-11-16_hil_campaign.md#m14-nmt-stop-during-a-slow-velocity-run-route-velocity-nmt)) |
| DI stop (function 5) and emergency stop (function 6) | Documented input functions; the reaction (ramp, final state, alarm, what re-enabling needs) is not documented | EN86/ZH86 p8 (documented); [I/O guide](io_settings.md); [backlog M15](backlog.md) |
| Safe torque off (STO) input | None documented | Manuals and product page (documented by absence) |

Design contrast only: Nanotec N5 and maxon EPOS4 have `1016` and `6007` and configurable stop reactions
([drive contrasts](reference/drive_contrasts.md)). That is why "the drive stops when the host goes silent" is common
on other CANopen drives and must not be assumed here.

## What happens in each failure

| Failure | CAN bus | Drives (Lichuan) |
| --- | --- | --- |
| Firmware hang (task stuck, loop blocked) | Host frames stop; the TWAI controller may keep retrying one frame | Last command continues (inferred) |
| Crash with reset (panic, internal watchdog) | Silent for the boot time, then the firmware starts again | Last command continues; after boot the library knows nothing about the drives and never re-enables or replays (library rule) |
| MCU power lost | Host node gone; the other drives still ACK each other's frames | Last command continues (inferred) |
| CAN cable unplugged at the MCU | MCU sees no ACK; drives see no host frames | Last command continues (inferred) |
| Drive power lost and back | Drive sends a boot-up frame | Drive is released; the library invalidates its evidence and never re-enables it on its own (implemented) |

## Usual practice

These are common industrial patterns (practice), listed simplest first.

1. **Energized-to-run stop line.** An MCU output lights the LED of an optocoupler whose output feeds each drive's DI
   stop input. Light means run; no light means stop. A broken wire, a lost supply, an MCU in reset (its pins float)
   or an unpowered board all mean stop. A pull-down on the LED driver's input keeps the LED off while the MCU's pins
   float.
2. **A changing signal, not a level.** A frozen MCU can hold its pin at the run level, so a plain pull-up or a static
   output is not enough. The run permit must need a signal that keeps changing: an external watchdog IC (the
   firmware toggles its WDI pin; its WDO output drops the line when the toggling stops), a charge pump fed by a PWM
   pin, or a retriggerable monostable.
3. **Toggle from health, not from a timer.** The firmware toggles the watchdog only when its health checks pass: the
   CAN task ran recently, the owner was serviced, no axis is in an unrecoverable state. A hardware timer or ISR that
   toggles on its own can keep running while the application is hung, which defeats the watchdog.
4. **MCU watchdogs as a second layer.** ESP-IDF's task watchdog and interrupt watchdog reset a hung chip. They help
   the firmware recover, but the stop line has to be what stops the motors, because a reset leaves the drives running.
5. **Start in STOP after every boot.** The line is STOP until the application has checked the drives and the operator
   or the application releases it explicitly. Releasing it never enables a drive, clears a fault or restarts motion.
   Every trip the circuit or the application can see (a watchdog timeout, an MCU reset, and a supply dip where RESET
   drives EN or the low WDO level is actually sampled) ends in this state: a watchdog output that returns to the run
   level, or toggling that resumes, never releases the line by itself.
6. **Certified safety where people are at risk.** An emergency-stop button with a safety relay or contactor removes
   motor power. The DI stop line and every CAN command are functional stops, not safety functions.
7. **Brakes for gravity loads.** A drive without power holds nothing. A vertical axis needs a power-off brake.

### Wiring sketch (practice)

```text
 opto LED supply --[R]--> opto LED(s) --+
                                        |
                                    drain Q1 (N-MOSFET)   gate <-- GPIO RUN       , 100 k pull-down to GND
                                     source |
                                    drain Q2 (N-MOSFET)   gate <-- nWDO (706-type), 100 k pull-down to GND
                                     source |
                                           GND

 GPIO WDI --> watchdog WDI (toggled only by plain GPIO writes from the CAN task)
 opto output(s) --> DIx (function 5 or 6) on node 1, node 2, ...
```

The two transistors are in series, so the LED is lit only while the MCU drives RUN high **and** the watchdog has not
tripped. Each gate has a pull-down, so an MCU in reset, an unpowered or tripped watchdog, or an open trace means STOP,
and a frozen MCU that holds RUN high cannot override a tripped watchdog. The drive's DI polarity is configured so that
an unlit opto (open input) means stop. Use a RUN pin that is not a strapping pin and do not latch it with `gpio_hold`.

Q2 is not a latch. A 706-type nWDO returns high on its own after an MCU reset (WDI floats, which disables the
watchdog), after any RESET assertion and as soon as the supply recovers from a dip (datasheet facts under Watchdog
chips below). Q1 holds STOP in those cases: RUN floats to its pull-down while the MCU is in reset and the firmware
keeps it low after boot. The firmware also drops RUN and latches STOP whenever it stops toggling or sees a trip: a gap
since its last toggle that reached the chip's minimum timeout, a readback of nWDO on an MCU input, or the reset
reason. It raises RUN only on an explicit release while WDI is driven and toggling. A supply dip that the MCU survives
returns nWDO high without a WDI edge. Without RESET to EN or a WDO readback, the MCU has no evidence of that dip.
A polled WDO input can also miss a low pulse entirely between samples. If the machine must retain every such trip,
route RESET to EN with a RUN pin that really loses drive, or use a physical latch with explicit reset. Check both the
pin and the effective drive input on the finished board. A WDO readback taken upstream of the optocoupler cannot
detect an open drive-side wire. Reclosing that wire needs its own latched trip or downstream return if the line must
stay at STOP through reconnection.

The [attended trial record](hardware_bench.md#application-io-and-external-watchdog-trials) covers each failure path,
including unplugging the line, MCU reset, stopped toggling, a frozen pin and power returning after a loss.

### Watchdog chips

Sourcing check on 2026-11-13 (stock and prices from the LCSC and JLCPCB product pages that day; behavior from the
manufacturers' datasheets; the SP706 and SGM706B watchdog clearing and WDO rows rechecked against the datasheets cited
below on 2026-11-17). Stock and prices change; recheck at design time. All are JLCPCB extended parts.

Key difference: most standalone watchdog ICs (STWD100, MAX6369..MAX6374, TPS3430/TPS3431, TPS3851) only **pulse**
their output low for about 100 to 280 ms and then release it and start timing again. If the MCU froze with RUN high,
the line would return to RUN between pulses unless that output also resets the MCU or feeds a latch. The 706-type
supervisors hold their WDO output low after a timeout only until the watchdog timer is cleared, and three things clear
it: a WDI edge, an asserted RESET (supply below the threshold, MR, or WDO tied to MR) and a high-impedance WDI, which
also disables the watchdog. WDO is also low while the supply is below the reset threshold and goes high with no delay
once it recovers ([MaxLinear SP706R/S/T, SP708S/T datasheet Rev 3.0.2](https://www.maxlinear.com/ds/sp706r_sp706s_sp706t_sp708s_sp708t.pdf),
PDF page 10, WDI and WDO pin descriptions; PDF page 14, "Watchdog Timer" and Figure 18; PDF page 15, Figure 19 and
"Manual Reset"). So WDO is not a latch: it holds STOP against a frozen MCU that still drives WDI at a fixed level, and
the RUN gate and the firmware rule in the wiring section hold it through a reset, a disabled watchdog or a brownout.

| Rank | Part (maker) | Timeout | Watchdog output | Boot behavior | Package | LCSC |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | SP706REN-L/TR (MaxLinear) | 1.00 s minimum, 1.60 s typical, 2.25 s maximum | Separate nWDO, push-pull, low after a timeout until the timer clears (WDI edge, RESET asserted or WDI high-impedance); also low below 2.63 V (typical) and high again with no delay when VCC recovers. Separate RESET 140-280 ms | WDI left high-impedance keeps the watchdog disabled and nWDO high until the firmware drives it | SOIC-8 | C21535 |
| 2 | SGM706B-SXS8G/TR (SG Micro), pin-compatible second source | 1.1 s minimum (1.6 s typical) | Same as SP706, including the timer clearing on RESET or a three-stated WDI and nWDO going high when VCC recovers (SGM706B datasheet Rev B.1, PDF pages 5 and 10, checked online as extracted text on 2026-11-17 and not retained here); low below 2.93 V | Same; open-WDI disable needs under 10 uA leakage and 200 pF | SOIC-8 | C699570 |
| 3 | STWD100NYWY3F (ST) | 1.6 s typical, fixed by order code | Open drain, **pulses** 140-280 ms | Starts timing at power-up; EN high disables it and releases the output to the RUN level | SOT-23-5 | C46043 |
| 4 | MAX6369KA+T (ADI/Maxim) | Pin-selected 1 ms to 60 s, changeable at run time | Open drain, **pulses** 100-300 ms | Startup delay equals the timeout; MAX6373 adds a first-edge start | SOT-23-8 | C128613 |
| 5 | TPS3813K33DBVR (TI) | Window watchdog, 0.2-0.3 s or 2-3 s upper limit | RESET only, open drain, 25 ms | WDI must never float | SOT-23-6 | C93238 |

Recommendation (practice, not yet built or tested here): SP706REN-L/TR with SGM706B as the second source, wired as in
the sketch. Toggle WDI only with plain GPIO writes from the CAN task, never with LEDC, RMT or a timer interrupt, which
keep toggling while the tasks are frozen; leave WDI high-impedance until the firmware is ready. A high-impedance WDI
disables the watchdog, so RUN stays low until WDI is driven, and WDI never returns to an input while RUN is high. A
reset of the MCU is optional: the usual 706 hookup ties WDO to MR and takes RESET to the ESP32's EN through a Schottky
diode (cathode at RESET); leave MR open if a trip should only stop the drives. Tie WDO to MR only together with RESET
to EN: the RESET that MR starts clears the timer, so WDO returns high at once (inferred from the clearing rule;
datasheet Figure 18 shows WDO going high as RESET asserts) and the stop then rests on the MCU reset letting RUN fall.
If a pulsing open-drain part is used instead, take its pull-up from the RUN GPIO (a wired AND), never from 3.3 V, and
also route its output to EN so the MCU reset holds STOP after the pulse.

Simplest discrete alternative: a retriggerable one-shot such as 74LVC1G123 (Nexperia 74LVC1G123DC, LCSC C77273), whose
output stays high only while edges keep arriving within its R-C time. Its timing tolerance is wider and it has no
supply monitoring. A diode charge pump also ignores a stuck level but needs a fast continuous toggle, which in practice
means a hardware PWM that keeps running when the CPU freezes, so it is not recommended here.

Not verified: ESP32-S2/S3 boot time and each pin's reset-default pull; the SP706's limits for disabling by an open WDI
(the SGM706B states them).

## What the library does

- The installed core drives no pins, owns no timers and runs no background task. It never enables, replays motion or
  clears a fault after a boot-up, a reset or a recovery, and it keeps an unconfirmed command uncertain.
- Library API ([prompt 62](reports/prompt_62.md), host-tested): `LICHUAN_C::prepareStopInput` builds the complete
  DI candidate that puts function 5 or 6 and its polarity bit on one terminal and keeps the other six, for the
  ordinary volatile `prepareIoSettings` write and readback; `getStopInputs` decodes which terminals hold a stop
  function; `getStopInputLevels` joins that with a state read's `2101` on the same node epoch. The application sets
  `Capabilities::stopInput` from that readback (`Capability::STOP_INPUT`). The [I/O guide](io_settings.md#stop-input-prompt-62)
  has the details and the polarity evidence. None of it says what the drive does when the input is effective.
- Example `StopLine` ([StopLine.h](../examples/common/StopLine.h), prompt 62, host-tested): the firmware side of the
  sketch above. STOP at construction and after `begin`; `service(now, healthy)` toggles WDI only when the application
  reports healthy, the level is known and the half period is due, and latches STOP when the last edge is at least
  the trip gap old (the trip gap no longer than the chip's minimum timeout), on an unhealthy report, an nWDO readback
  at stop or a failed read, a failed pulse write or time earlier than any previous call; only an explicit `release`
  raises RUN, and only with a healthy current service, two pulse edges after a baseline write and the readback at
  run. A failed attempt to raise RUN immediately attempts STOP. If that
  write fails, the line stays UNKNOWN, withholds WDI and retries STOP on
  service until a write succeeds. Releasing never touches a drive. The
  [shared firmware](firmware_examples.md#wired-stop-line-prompt-62)
  uses board settings. `GroupStop` drops the line before its per-axis stops.
  Console: `stopline status|stop|release` and `io stop-input DI 5|6 0|1` ([CLI contract](cli_contract.md)).

### External SP706 on the CAN owner

The board selects `WatchdogChip::SP706REN_L_TR` in its `MOTORCONTROLCAN_APPLICATION_IO_HEADER`. Supply the RUN and
WDI pins, the optional WDO readback pin and level, the pulse interval, the trip gap, the chip's minimum timeout,
and the three wiring facts `resetToEn`, `wdoToMr` and `wdoReadback`. GPIO assignments and the healthy service
interval come from this board. Table 3 gives the SP706R watchdog timeout as 1.00 s minimum, 1.60 s typical and
2.25 s maximum for VCC below 3.6 V under its stated operating conditions. Choose a trip gap at or below the
guaranteed minimum, with margin over the WDI edge interval plus the longest healthy owner turn. With a fixed-level
WDI the actual silicon may take up to its specified maximum to pull WDO low. [MaxLinear datasheet, PDF pp. 7, 10,
14–15](https://www.maxlinear.com/ds/sp706r_sp706s_sp706t_sp708s_sp708t.pdf)

`HardwareWatchdog` feeds the existing `StopLine` from completed CAN service with no stuck channel or unrecoverable
axis. A repeated service timestamp cannot manufacture another edge. The first good turn after a timeout writes STOP
before restarting WDI. Reboot, WDO returning high, recovery of the supply, and `watchdog resume` all leave RUN low.
An intervening STOP attempt or trip also supersedes a queued release.
A failed pass or an attended trial cannot turn an old service timestamp
into a new edge. After health loss the firmware requires a later completed pass,
then two edges after the new baseline, permit where fitted and a new release.

The owner checks controller, channel and axis health for a fitted line
even without a named supervisor chip. It checks time before sampling
board inputs. On a latched clock failure it withholds WDI and attempts
STOP using the last known line time. A failed output remains UNKNOWN.
The owner cannot dispatch a new console or group request with that time.
Check each drive independently. Even a successful local write gives no
drive outcome. The [wired stop review](reports/residual_software_audit.md#wired-stop)
separates software checks from outstanding electrical tests.

Use `watchdog status` for chip, wiring and trial state. A WDO-to-MR connection without RESET-to-EN can only pulse
the stop line while the MCU is frozen. The example reports this and refuses `stopline release`.

An attended firmware build with `MOTORCONTROLCAN_WATCHDOG_TRIALS=1` accepts `watchdog test` (drop RUN and hold
WDI at its driven level), `watchdog high-z` (confirm RUN dropped before floating WDI), and `watchdog freeze`
(spin on the CAN task with an already released RUN and the last WDI level held). The freeze tests the independent
hardware gate. Observe WDO separately in the hold test since software also drops RUN. After resuming or rebooting,
read the pin status and drive first. `stopline release` requires a fresh healthy owner pass and qualified WDI edges.
No release command in this module enables a drive or clears a fault. See the [firmware configuration](firmware_examples.md)
and [application I/O commands](cli_contract.md).

## Open measurements

- What each drive does on DI function 5 and on function 6: ramp, final state, alarm, what is needed to run again
  (prompt 62 trials, wiring by the user).
- Whether the RPDO event timer `1400:05` stops or faults a drive when RPDOs stop arriving (prompt 51 trial a2).
- What a running drive does when the host disappears: unplug the MCU's CAN connector during a slow velocity run and
  read the drive afterwards (prompt 69 trial, attended).
- The built watchdog circuit with WDI high-impedance, an MCU reset, power returning after a loss and, if fitted, WDO
  tied to MR: the line must stay at STOP until an explicit release (prompt 69 trials; the chip behavior above is
  documented, not measured).

## MCU and drive restart observations

The checked application prints and retains `esp_reset_reason()` at boot (power-on,
brownout, panic, task/interrupt watchdog, software or other SDK category). `log show`
includes the original SDK reason, and the bounded event ring records subsequent bus and
application observations. Neither a reset reason nor a stop event proves physical
standstill. A drive boot-up or presence loss/return invalidates that lane's readiness;
readback and explicit acknowledgement precede a new enable request. No previous motion
command is replayed. See [checked startup](firmware_examples.md#checked-startup-application-settings-and-reset-history).

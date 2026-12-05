# 09b — Cyclic synchronous position, velocity and torque

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 05, 06, 08a and 09, and prompt [51](../51_sync_producer.md)'s SYNC producer. Owns
EP-D15, EP-D16 and EP-D28. EP-G06 gates qualification. The [multi-drive decision](../../multidrive_decision.md)
makes cyclic and effort control an extension scope: deliver typed native EPOS4 APIs named after the manual's
modes; add no common streaming or effort API unless a main-sequence prompt decides one.

## Work

1. Mode objects. CSP (`6060` = 8): `607A`, `60B0` position offset, `60B2` torque offset (EPFW pp37-40). CSV (9):
   `60FF`, `60B1` velocity offset, `60B2` torque offset from firmware 0x0180 (pp41-43). CST (10): `6071` INTEGER16
   target torque and `60B2`, both in per mille of `6076` (pp44-46, 224). No mode-specific controlword bits exist
   (pp39, 42, 45); halt is reserved. Statusword bit 12 is "drive follows command value", bit 13 following error
   in CSP (p216). `6084`/`6085` are used for stopping only (p39); `60C5` is ignored in cyclic modes (p241).
   EPAN p144 says the CSP axis moves "to an absolute or relative position", but EPFW defines no relative input:
   treat the CSP target as absolute and keep the wording as an open point.
2. Interpolation time `60C2:01` (U8, 0..100) with `60C2:02` fixed at -3 (ms), default 0, Backup YES (pp240-241).
   Values above 0 interpolate linearly between set values and "must be configured to correspond with the master's
   synchronized PDO command cycle" (p240); 0 applies each set value within the next 0.4 ms cycle and holds it.
   EP-D28: EPAN pp144-145 print "[1 ms]" as its default; read the value, never assume it. A host SYNC period that
   is not a whole number of milliseconds in 1..100 permits only `60C2` = 0, by explicit caller policy.
3. Transport. Set values travel in a synchronous RxPDO (type 1, applied after the next SYNC; EPAN p69) mapped in
   Pre-operational through stage 09, with the host SYNC from prompt 51 at a period equal to `60C2`. Interpolation
   and the `6080`/`3003:03` speed limitation are "active for PDO communication only" (pp37, 39, 42; EP-D15): an SDO
   write of `607A`, `60FF` or `6071` in modes 8-10 refuses before TX. The drive cannot learn the SYNC period
   otherwise (no `1006`, stage 09). The CODESYS example's 4 ms SYNC and 1.2 ms window (EPAN pp80, 84) are
   application choices; no minimum period, jitter tolerance or latency is documented, and EPFC p8's 1 ms concerns
   EtherCAT.
4. Watchdog. 0x8250 "RPDO timeout": interpolation aborted because no PDO arrived within the interpolation time,
   also on master timing violations of synchronous PDOs; Abort connection reaction (p279). EP-D16: whether it acts
   with `60C2` = 0, in CST or with asynchronous RxPDOs is not stated. Never rely on it as the stop on host loss.
5. Lease. A cyclic context holds a bounded lease of current intent. Each refresh revalidates binding,
   configuration, mode and intent generations against one immutable deadline and sends the current set value.
   Because the CSP target is treated as absolute (item 1) and CSV and CST take set values, not increments, a
   refresh restarts no trajectory; record that reasoning with its pages and revisit it if item 1's open point
   resolves otherwise. Reboot, boot-up, an uncertain write, a SYNC gap the caller declares fatal or a
   generation change revokes the lease. At lease end the host sends a stop: CSV target velocity 0 or quick stop,
   CST target torque 0 or quick stop, CSP quick stop (EPAN pp144-146). No set value is replayed after uncertainty.
6. Entry into a cyclic mode: Operation enabled in another mode, a mode select through stage 04 confirmed by
   `6061`, and a first set value derived from fresh feedback (CSP from `6064` within the following error window)
   as a host policy, not a documented device rule. Mode admission also checks the sensor configuration: some
   configurations support CST only (pp137, 140), and without a main sensor position and velocity read 0 (EP-D27).
7. Torque. `6076` is nominal current x torque constant in uNm and is 0 until `3001:05` is set (pp148, 224). CST,
   `60B2` and torque observations stay refused while the read `6076` is 0. One native unit is `6076`/1000 uNm,
   an INTEGER16 per mille; there is no common torque unit in the core, so torque intent stays native with an
   explicit quantization record. `Capabilities.torque` is true only for an admitted CST configuration. Torque
   means current x torque constant (EPAN p146), not measured shaft torque; the output current limit `3001:02`
   is a limit, not a torque mode (MULTIDRIVE prompt 22 row).
8. Velocity and position units follow stage 05 (main-sensor increments, the decided rpm scale); CSV and CSP
   targets use the same checked conversions and I32 widths as PPM and PVM.
9. Measurements are host facts: SYNC jitter, PDO latency and service gaps come from the owner's measured
   statistics (prompts 51, 56, 78), never from documents.

## Deliver

`Cyclic.h/.cpp` with a caller-owned context for each mode or one context with an explicit mode field, using the
manual's mode names and the `prepare...`/`next...`/`advance...` phases; `test/maxon_epos4_cyclic_test.cpp`;
owner-backed console routes under `epos4` with parity tests; coverage rows for CSP, CSV, CST and torque
observations; `docs/sync.md` EPOS4 notes; report `maxon_epos4_09b.md`.

## Acceptance

Tests cover `60C2` versus SYNC period mismatch, a non-integer millisecond period, SDO cyclic targets refused, CST
refused while `6076` reads 0, torque offset gated before 0x0180 in CSV, lease refresh carrying the same absolute
intent, lease revocation on boot-up and on an uncertain write, the stop sent at lease end, a lost RPDO staying
`UNKNOWN` without replay, mode entry refused without fresh feedback, and that no common effort API appears.
Run focused tests, quick verification, the firmware builds and exact-commit CI. Hardware NOT RUN; EP-G06 stays
open, including SYNC DLC acceptance, 0x8250 behavior and interpolation quality.

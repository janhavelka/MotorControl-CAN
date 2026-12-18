# 09b — Cyclic synchronous position, velocity and torque

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 05, 06, 08a and 09, prompt [51](../../archive/v2/51_sync_producer.md)'s SYNC producer, and seams
S13 (EPOS4 SYNC effects, stage 09 item 7) and S14 (host RPDO data). Claim either seam under the
[canopen_shared README](../canopen_shared/README.md) claim protocol if no family has claimed or landed it, as
stage 09 states. Until S14 lands, CSP, CSV and CST stay `UNSUPPORTED` with that reason. Prompt
[61](../../archive/v2/61_drive_configuration.md)'s one-shot `CanBusOwner::admitRpdo` is not S14; S14 extends it, and no
family-local transmitter substitutes. Owns EP-D15, EP-D16 and EP-D28. EP-G06 gates qualification. The
[multi-drive decision](../../../multidrive_decision.md) makes cyclic and effort control an extension scope: deliver
typed native EPOS4 APIs named after the manual's modes; add no common streaming or effort API unless a
main-sequence prompt decides one.

## Work

1. Mode objects. CSP (`6060` = 8, firmware 0x0130 and later, EPRN p8): `607A`, `60B0` position offset, `60B2`
   torque offset (EPFW pp37-40). CSV (9, firmware 0x0140 and later, EPRN p7): `60FF`, `60B1` velocity offset,
   `60B2` torque offset from firmware 0x0180 (pp41-43). CST (10): `6071` INTEGER16 target torque and `60B2`, both
   in per mille of `6076` (pp44-46, 224). Each firmware gate refuses only its own mode or object (03 item 3). No
   mode-specific controlword bits exist (pp39, 42, 45); bit 8 has no listed function (blank cells in Table 6-147, p215; EP-D30), and stop words still
   follow stage 04's source-state and intent table (0x010B while halt is set or unknown). Statusword bit 12 is
   "drive follows command value", bit 13 following error in CSP (p216). `6084`/`6085` are used for stopping only
   (p39); `60C5` is ignored in cyclic modes (p241). EPAN p144 says the CSP axis moves "to an absolute or relative
   position", but EPFW defines no relative input: treat the CSP target as absolute and keep the wording as an
   open point.
2. Interpolation time `60C2:01` (U8, 0..100) with `60C2:02` fixed at -3 (ms), default 0, Backup YES (pp240-241).
   Values above 0 interpolate linearly between set values and "must be configured to correspond with the master's
   synchronized PDO command cycle" (p240); 0 applies each set value within the next 0.4 ms cycle and holds it.
   EP-D28: EPAN pp144-145 print "[1 ms]" as its default; read the value, never assume it. A host SYNC period that
   is not a whole number of milliseconds in 1..100 permits only `60C2` = 0, by explicit caller policy.
3. Transport. Set values travel through S14 in a synchronous RxPDO (type 1, applied after the next SYNC; EPAN
   p69) mapped in Pre-operational through stage 09. SYNC comes from prompt 51's producer only under a current S13
   approval covering every declared node, at a period equal to `60C2`. Interpolation and the speed limitation
   (`6080`/`3003:03`) are "active for PDO communication only" in CSP and CSV (pp37, 39, 42; EP-D15); the CST pages
   (pp44-46) carry no such statement. An SDO write of `607A` or `60FF` in modes 8-9 refuses before TX on that
   evidence, and an SDO write of `6071` in mode 10 refuses before TX as a host policy. The drive cannot learn the
   SYNC period otherwise (no `1006`, stage 09). The CODESYS example's 4 ms SYNC and 1.2 ms window (EPAN pp80, 84)
   are application choices; no minimum period, jitter tolerance or latency is documented, and EPFC p8's 1 ms
   concerns EtherCAT.
4. Watchdog. 0x8250 "RPDO timeout": interpolation aborted because no PDO arrived within the interpolation time,
   also on master timing violations of synchronous PDOs; Abort connection reaction (p279). EP-D16: whether it acts
   with `60C2` = 0, in CST or with asynchronous RxPDOs is not stated. Never rely on it as the stop on host loss.
5. Lease. A cyclic context holds a bounded lease of current intent. The lease is a timed run under canopen_shared
   02 "Timed runs": duration from successful preparation, the caller's stop budget, transfer deadlines at most the
   stop due time, a stop path for an unresolved route and a stale report, and `needsStop` that survives cancel,
   failure, recovery and a lost start reply. Each refresh revalidates binding, configuration, mode and intent
   generations against one immutable deadline and sends the current set value. Because the CSP target is treated
   as absolute (item 1) and CSV and CST take set values, not increments, a refresh restarts no trajectory; record
   that reasoning with its pages and revisit it if item 1's open point resolves otherwise. Reboot, boot-up, an
   uncertain write, a SYNC gap the caller declares fatal or a generation change revokes the lease. At lease end
   the owner retires queued setpoints, so no late set value is sent, and the application composes the urgent SDO
   stop from stage 04's source-state and intent table, ahead of queued set values. A zero set value is not a stop;
   EPAN pp144-146's target-0 examples are set values. No set value is replayed after uncertainty.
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
   statistics (prompts 51 and 56; prompt 78 is Pending: a planned measurement, not an existing statistic), never
   from documents.

## Deliver

`Cyclic.h/.cpp` with a caller-owned context for each mode or one context with an explicit mode field, using the
manual's mode names and the `prepare...`/`next...`/`advance...` phases; `test/maxon_epos4_cyclic_test.cpp`;
owner-backed console routes under `epos4` with parity tests once stage 11 item 1 unblocks the `epos4` console;
coverage rows for CSP, CSV, CST and torque observations; `docs/sync.md` EPOS4 notes; report
`maxon_epos4_canopen_09b.md`.

## Acceptance

Tests cover CSP, CSV and CST `UNSUPPORTED` until S14 lands, SYNC refused with zero TX without a current S13
approval, `60C2` versus SYNC period mismatch, a non-integer millisecond period, SDO `607A`/`60FF` in modes 8-9 and
SDO `6071` in mode 10 refused before TX, CSP gated before 0x0130 and CSV before 0x0140, CST refused while `6076`
reads 0, torque offset gated before 0x0180 in CSV, stop words in modes 8-10 per stage 04's table, lease refresh
carrying the same absolute intent, a lease whose duration no longer fits the stop budget refused at preparation,
lease revocation on boot-up and on an uncertain write, no set value after lease end and the urgent SDO stop
composed, a lost start reply keeping `needsStop`, a lost RPDO staying `UNKNOWN` without replay, mode entry refused
without fresh feedback, each withheld write giving zero changing TX, a cumulative delay giving no trigger TX, and
that no common effort API appears. Run focused tests, quick verification, the firmware builds and exact-commit CI.
Hardware NOT RUN; EP-G06 stays open, including SYNC DLC acceptance, 0x8250 behavior and interpolation quality.

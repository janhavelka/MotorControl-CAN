# 08 — Motor and sensor, I/O and brake, protection and controller settings

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03-04. Four implementation blocks, each delivered, tested and committed on its own
through one shared settings context. Owns EP-D07, EP-D11, EP-D14, EP-D19, EP-D29, EP-D34
and the settings side of EP-D27.

## Work

### Shared settings context (the first block delivers it)

1. One `SettingsContext` (`prepareDriverRead`, `prepareDriverSettings`, `nextDriver`, `advanceDriver`,
   `getDriver`, `getIo` where the reviewed groups fit; native group names otherwise): prior read, whole-candidate
   validation against the matched hardware row's ranges, ordered writes, readback, partial-effect evidence and
   `UNKNOWN` after an unconfirmed write. No automatic save (stage 10), no default written, no incidental change.
   The contract's write preflight and one operation deadline cover every candidate.
2. State admission per object from the ledger. Many objects are writable only in the Power Disable group (Not
   ready to switch on, Switch on disabled, Ready to switch on; EPFW p14 figure; pp72, 134, 147, 150, 152-156,
   164-166, 234-236, 256). Check the state in the same evidence set; a write aborted for device state (CiA
   0x08000022) is `PROTOCOL_REJECTED`. The context never disables the drive to make a write possible.
3. Configuration quiescence is the contract's settable guard, on by default and set per binding. It covers the
   08a, 08c and 08d writes and 08b's function, polarity, standstill and brake writes, including objects the drive
   accepts while enabled (for example the `30A1:03-05` gains: RW, RXPDO, no Power Disable note; EPFW p169). It
   admits a write only with a fresh `6041` in Switch on disabled or Ready to switch on and no motion, homing or
   cyclic operation of this library admitted, in flight or unresolved on the binding. With the guard off the
   result names it. `60FE` output writes are exempt. The guard also covers 07's homing settings and `607D` and
   09 item 9's settings; the move-setup writes of 05, 06 and 07 inside an admitted motion operation are exempt.
4. Invalidation: changing sensor configuration, control structure, commutation sensors or `3000:04` clears `6064`,
   `60E4` and the referenced bit (pp134-144). A `6402` write counts as a sensor-configuration write: motor type 1
   sets the Hall field of `3000:01` to none (p134), and `3000:03` values depend on the motor type (p143). After
   such a write read back `6402` and `3000:01`-`3000:04`. Within one candidate write `6402`, then `3000:01`, then
   `3000:02` and `3000:03` (pp135, 143). These writes advance the configuration epoch before TX and invalidate the
   axis reference, unit-scale evidence, capabilities and the release-reaction evidence of stage 04. A `60A9`
   write likewise advances the epoch and invalidates every cached velocity-unit value (pp17, 235); whether the
   drive rescales stored values is undocumented, so re-read them.
5. Firmware gates follow 03 item 3 (no firmware lock): each gate refuses only its own operation before TX and
   names the gate. In this stage: gear `3003` from 0x0140 (EPRN p7); dual-loop `30AE` from 0x0150 (EPRN p6); from
   0x0170 `6067`/`6068` in PPM/HMM, `30A1:09` and `30A2:05` (EPRN p4) and, inferred from the EPRN p4 wording,
   `2201`, `3201:04` and encoder index type 3 in `3010:02`/`3020:02`; `605D` from 0x0180 (EPRN p3; EPFW p288).

### 08a motor and sensor

- Objects: `6402` motor type (1, 10, 11; p256); `3001` motor data (nominal current, output current limit, pole
  pairs, thermal time constant, torque constant; pp146-148); `3000` axis configuration (sensors, control
  structure, commutation sensors, polarity and supervision `3000:04`, main sensor resolution `3000:05` and max
  system speed `3000:06`, both RO, Backup NO; pp134-145); `3002` (p149); sensors `3010`, `3011`, `3012`, `301A`,
  `3020` (pp152-166); `3003` gear (pp150-151); units `60A8`-`60AA` (pp234-236); `6076` (RW in EPFW; no setter,
  EP-D07).
- Explicit commissioning intent; Power Disable only. The default axis (EC sinusoidal, encoder 1 plus Hall, control
  structure 0x00010111, commutation 0x31; pp134-143, 256) fits one maxon EC setup; never write it as a default.
- `6076` is nominal current x torque constant and stays 0 until `3001:05` is set (pp148, 224); confirm it by read
  after a motor-data change. EP-D07: RW access, but the text forbids writing it.
- `3000:04` is a bit field (p144): bit 0 axis polarity, bit 8 main and bit 9 commutation sensor supervision
  disabled, other bits reserved 0. A polarity change is read-modify-write and preserves bits 8 and 9. Setting
  bit 8 or 9, or encoder index type 3 (3-channel without index supervision) in `3010:02`/`3020:02` (pp153, 166),
  lowers a protection and needs its own explicit request.
- EP-D29: `3012` declares highest subindex 13 while 0x01-0x03 and 0x05-0x0E are described (pp156-163), and the
  `3012:03` default 0x001 conflicts with the Table 6-121 defaults of 0 (p158). Record the declared highest
  subindex and the described subindices separately; generate no undescribed subindex and assume no `3012:03`
  default.
- EP-D19: `3003:03` says it is writable in Power Enabled while `3003` is Power Disable only (pp150-151); keep
  `3003:03` Power Disable until an EDS or measurement shows otherwise.
- A configured sensor 2 disables high-speed inputs 1-4 (pp189, 192): invalidate the 08b facts. Some sensor
  configurations support CST only (pp137, 140): feed 09b's mode admission. Without a main sensor, refuse
  position, velocity and brake claims (EP-D27).
- Tests: `test/maxon_epos4_motor_settings_test.cpp`.

### 08b I/O, brake and standstill

- Objects: inputs `3141`, `3142`, `60FD` (functions, polarity, raw state; pp187-190, 254); outputs `3150`,
  `3151`, `60FE` (pp191-192, 255); brake `3158` (pp193-197); standstill `30E0` (pp185-187); analog `3160`-`3163`
  and `3180`-`3182` (pp198-208). Touch probe (`60B8`-`60BB`, `60D0`, `60D5`, `60D6`, input function 26; p190) is
  `excluded`.
- Never reassign a limit, home, quick-stop (28) or drive-enable (27) input function implicitly. `3142` and
  `3161` hold one function per input and each function on one input only (pp189, 199). Validate the resulting
  assignment across all subindices against the prior read. Moving a function first writes the old input to 255
  as part of the same explicit request, then reads back every subindex.
- Standstill `30E0`: `:01` window in velocity units, default 30, where 4,294,967,295 disables standstill
  detection and standstill "is deemed to be reached at the end of the trajectory" (p185); `:02` time in ms,
  default 2; `:03` timeout in ms, default 1000, where 65,535 disables the timeout (p187). Both sentinels are
  named values that need an explicit request.
- Output functions: 255 none, 25 ready/fault, 24 holding brake, 16-18 general purpose A-C, 0 set brake (GPIO);
  defaults DigOut1 16, DigOut2 17, HsDigOut1 255, so no brake output is configured by default (p192). The
  drive-controlled brake (24) needs a main sensor and standstill configuration and is not designed to brake loads
  (p193). Its evidence reports `30E0:01-03` with `3158`: a finite timeout or a 0xFFFFFFFF window means the brake
  may close before measured standstill (pp185-187, 193). The profile derives no minimum timeout; sizing it is
  the caller's commissioning (EP-G07).
- The GPIO brake (0) through `60FE` bit 0 is host-driven; no document states that it is synchronized with state
  transitions (pp192, 255). The physical meaning of bit 0 = 1 (brake engaged per the CiA 402 name, or pin high
  per p255 with the `3150` polarity) is unresolved, so a bit-0 setter stays gated on EP-G07.
- `3158:01/02` 0..5000 ms, default 10; `3158:04/05` exist only on Disk and 60/20 rows. `60FE` bits 24-31 are
  read-only drive functions. Output loads (open drain, 500 mA sink, EPHW pp64-65) need a declared external load.
- EP-D11: EPAN p70 maps `3182:01` as 16 bit, while EPFW p208 defines INTEGER32 mV; use EPFW and keep the example
  as a conflict.
- The analog set value stays excluded: `3170`, `3171` and the `3161` values 8 (set value current) and 9 (set
  value velocity). The `3161` setter accepts only 0, 1 and 255 per input; a read of 8 or 9 stays raw and is
  reported as a configured set-value input. Value 9 sets `60B1` to 0 in CSV and value 8 sets `60B2` to 0 in CST
  (EPFW p199); the profile never writes 8 or 9.
- Tests: `test/maxon_epos4_io_test.cpp`.

### 08c protection and option codes

- Objects: `605A`-`605E` (pp217-219; `6007` is set in 09 item 9, p213); following error `6065`,
  `6066` (RW in EPFW, range 0-0, Backup
  NO; no setter, EP-D09), position window `6067`/`6068` (pp221-223); speed and acceleration limits `607F`,
  `6080`, `60C5` (pp228-229, 241) and read-only `3000:06` max system speed (RO, Backup NO, p145); supply limits
  `2201` (pp132-133); temperature limit `3201:04` (p210); power limitation `3200` read (pp208-209). Software
  limits `607D` belong to 07.
- `2201` is validated as one pair per hardware row: `2201:02` must be at least `2201:01` plus the undervoltage
  and overvoltage hysteresis (Tables 6-99 to 6-101). Writing `2201:01` above `2201:02` makes the drive raise
  `2201:02` itself (p132). Order the writes so that never happens, read back both subindices after any `2201`
  write, and report an unrequested `2201:02` change as a partial effect.
- Closed value sets from 02, with the firmware gates of item 5. Each option-code change invalidates stage 04's
  cached stop and release reaction. `6080` is rpm, not velocity units, with maxima per motor type and pole pairs
  (p229).
- EP-D14: `2201` and `3201:04` are RW with Backup NO although EPRN p4 presents them as configurable limits; a
  setter writes RAM, states that a save does not cover the value per its Backup flag, and keeps persistence
  unresolved. Never lower a protection to make a test pass.
- Tests: `test/maxon_epos4_protection_test.cpp`.

### 08d controller parameters

- Objects: `30A0` current, `30A1` position, `30A2` velocity, `30A3` velocity observer and `30AE` dual-loop
  position control parameter sets (pp167-181).
- Native values and units exactly as the tables give them; no defaults and no derived gains. Auto-tuning runs
  only in EPOS Studio (errors 0xFF11-0xFF24, p267) and is outside the profile.
- `30A1:02` takes its unit from `30A1:09` (default 0xFA040300, described as uA/(rad s); 0xFD040300 mA/(rad s);
  pp168, 170). EP-D34: the description, the printed symbol and the decoded unit code disagree, so the setter
  reports the raw code and never converts until the EDS or a vendor statement resolves it.
  Read both in one evidence set. A `30A1:09` write is its own explicit request and invalidates any cached
  `30A1:02`. Before firmware 0x0170 `30A1:09` is absent and `30A1:02` is in uA/(rad s) (p168).
- `30AE:40` bit 0 forces a filter-coefficient update (p181): an explicit action, never a side effect of a read
  or a gain write. Any gain change requires explicit commissioning intent and invalidates motion qualification.
- Tests: `test/maxon_epos4_tuning_test.cpp`.

Each block delivers owner-backed read, update and readback, partial-failure handling, API and tests under the
`epos4` family (console parity once stage 11 item 1 unblocks the `epos4` console), then the contract's CI. Every
ledger row of the block keeps its disposition (implemented, gated with its EP identifier, excluded or
unsupported with a reason); prior read support is not setter coverage.

## Deliver

`Settings.h/.cpp` with `SettingsContext`; `MotorSettings`, `IoSettings`, `Protection` and `Tuning` headers and
sources as the blocks land; `test/maxon_epos4_settings_test.cpp`, `test/maxon_epos4_motor_settings_test.cpp`,
`test/maxon_epos4_io_test.cpp`, `test/maxon_epos4_protection_test.cpp`, `test/maxon_epos4_tuning_test.cpp`;
coverage, CLI map, Doxygen; reports `maxon_epos4_canopen_08a.md` to `maxon_epos4_canopen_08d.md`.

## Acceptance

Tests are driven from the ledger so no documented group disappears: accepted and rejected enumerations and ranges
per hardware row, writes refused outside Power Disable, the quiescence guard on (refusal) and off (named in the
result) with `60FE` exempt, full-candidate validation before the first write, each withheld write giving zero
changing TX, a cumulative delay giving no trigger TX, readback, partial and unconfirmed writes, epoch advance
before a `6402`, sensor or `60A9` write, invalidation of reference and capabilities, `3000:04` read-modify-write
that preserves bits 8 and 9, `2201` pair validation with an unrequested `2201:02` change reported, `3142`/`3161`
duplicate functions refused, `3161` values 8 and 9 refused while a read of them stays raw, `30E0` sentinels only on
explicit request, `30A1:09` invalidating `30A1:02`, each firmware gate refusing only its own operation, no setter
for `3000:05`, `3000:06`, `6066` or `6076`, no automatic save, `6076` confirmed by read only, brake configuration
refused without a main sensor, and raw unknown values that stay inspectable without becoming setters. Physical
I/O, brake, current and tuning validation needs fixtures (EP-G04, EP-G07) and stays NOT RUN.

# 08 — Motor and sensor, I/O and brake, protection and controller settings

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03-04. Four implementation blocks, each delivered, tested and committed on its own
through one shared settings context. Owns EP-D07, EP-D11, EP-D14, EP-D19 and the settings side of EP-D27.

## Work

### Shared settings context (the first block delivers it)

1. One `SettingsContext` (`prepareDriverRead`, `prepareDriverSettings`, `nextDriver`, `advanceDriver`,
   `getDriver`, `getIo` where the reviewed groups fit; native group names otherwise): prior read, whole-candidate
   validation against the matched hardware row's ranges, ordered writes, readback, partial-effect evidence and
   `UNKNOWN` after an unconfirmed write. No automatic save (stage 10), no default written, no incidental change.
2. State admission per object from the ledger. Many objects are writable only in the Power Disable group (Not
   ready to switch on, Switch on disabled, Ready to switch on; EPFW p14 figure; pp72, 134, 147, 150, 153,
   234-236, 256). Check the state in the same evidence set; a write aborted for device state (CiA 0x08000022) is
   `PROTOCOL_REJECTED`. The context never disables the drive to make a write possible.
3. Invalidation: changing sensor configuration, control structure, commutation sensors or `3000:04` clears `6064`,
   `60E4` and the referenced bit (pp134-144). Such writes advance the configuration epoch before TX and invalidate
   the axis reference, unit-scale evidence, capabilities and the release-reaction evidence of stage 04.


### 08a motor and sensor

- Objects: `6402` motor type (1, 10, 11; p256); `3001` motor data (nominal current, output current limit, pole
  pairs, thermal time constant, torque constant; pp146-148); `3000` axis configuration (sensors, control
  structure, commutation sensors, polarity, resolution read only, max system speed; pp134-145); `3002` (p149);
  sensors `3010`, `3011`, `3012`, `301A`, `3020` (pp152-165); `3003` gear (pp150-151); units `60A8`-`60AA`
  (pp234-236); `6076` read only.
- Explicit commissioning intent; Power Disable only. The default axis (EC sinusoidal, encoder 1 plus Hall, control
  structure 0x00010111, commutation 0x31; pp134-143, 256) fits one maxon EC setup; never write it as a default.
- `6076` is nominal current x torque constant and stays 0 until `3001:05` is set (pp148, 224); confirm it by read
  after a motor-data change. It has no setter (EP-D07: RW access, but the text forbids writing it).
- EP-D19: `3003:03` says it is writable in Power Enabled while `3003` is Power Disable only (pp150-151); keep
  `3003:03` Power Disable until an EDS or measurement shows otherwise.
- A configured sensor 2 disables high-speed inputs 1-4 (p192): invalidate the 08b facts. Some sensor
  configurations support CST only (pp137, 140): feed 09b's mode admission. Without a main sensor, refuse
  position, velocity and brake claims (EP-D27).
- Tests: `test/maxon_epos4_motor_settings_test.cpp`.

### 08b I/O, brake and standstill

- Objects: inputs `3141`, `3142`, `60FD` (functions, polarity, raw state; pp187-190, 254); outputs `3150`,
  `3151`, `60FE` (pp191-192, 255); brake `3158` (pp193-197); standstill `30E0` (pp185-187); analog `3160`-`3163`
  and `3180`-`3182` (pp198-208); touch probe `60B8`-`60BB` and `60D0`-`60D6` documented-only.
- Never reassign a limit, home, quick-stop (28) or drive-enable (27) input function implicitly.
- Output functions: 255 none, 25 ready/fault, 24 holding brake, 16-18 general purpose A-C, 0 set brake (GPIO);
  defaults DigOut1 16, DigOut2 17, HsDigOut1 255, so no brake output is configured by default (p192). The
  drive-controlled brake (24) needs a main sensor and standstill configuration and is not designed to brake loads
  (p193). The GPIO brake (0) through `60FE` bit 0 is host-driven and not synchronized with state transitions.
- `3158:01/02` 0..5000 ms, default 10; `3158:04/05` exist only on Disk and 60/20 rows. `60FE` bits 24-31 are
  read-only drive functions. Output loads (open drain, 500 mA sink, EPHW pp64-65) need a declared external load.
- EP-D11: EPAN p70 maps `3182:01` as 16 bit, while EPFW p208 defines INTEGER32 mV; use EPFW and keep the example
  as a conflict. The analog set value (`3170`, `3171`) stays excluded.
- Tests: `test/maxon_epos4_io_test.cpp`.

### 08c protection and option codes

- Objects: `605A`-`605E`, `6007` (pp213, 217-219); following error `6065`, `6066` read only, position window
  `6067`/`6068` (pp221-222); speed and acceleration limits `607F`, `6080`, `3000:06`, `60C5` (pp145, 228-229,
  241); supply limits `2201` (pp132-133); temperature limit `3201:04` (p210); power limitation `3200` read
  (pp208-209). Software limits `607D` belong to 07.
- Closed value sets from 02; `605D` from firmware 0x0180; `6067`/`6068` in PPM/HMM from 0x0170. Each option-code
  change invalidates stage 04's cached stop and release reaction. `6066` has range 0-0 and no setter (EP-D09).
  `6080` is rpm, not velocity units, with maxima per motor type and pole pairs (p229).
- EP-D14: `2201` and `3201:04` are RW with Backup NO although EPRN p4 presents them as configurable limits; a
  setter writes RAM, states that a save does not cover the value per its Backup flag, and keeps persistence
  unresolved. Never lower a protection to make a test pass.
- Tests: `test/maxon_epos4_protection_test.cpp`.

### 08d controller parameters

- Objects: `30A0` current, `30A1` position, `30A2` velocity, `30A3` velocity observer and `30AE` dual-loop
  position control parameter sets (pp167-181).
- Native values and units exactly as the tables give them; no defaults and no derived gains. Auto-tuning runs
  only in EPOS Studio (errors 0xFF11-0xFF24, p267) and is outside the profile.
- `30AE:40` bit 0 forces a filter-coefficient update (p181): an explicit action, never a side effect of a read
  or a gain write. Any gain change requires explicit commissioning intent and invalidates motion qualification.
- Tests: `test/maxon_epos4_tuning_test.cpp`.

Each block delivers owner-backed read, update and readback, partial-failure handling, API/CLI parity under the
`epos4` family and regression tests, then the contract's CI. Every ledger row of the block keeps its disposition
(implemented, gated with its EP identifier, or unsupported with a reason); prior read support is not setter
coverage.

## Deliver

`Settings.h/.cpp` with `SettingsContext`; `MotorSettings`, `IoSettings`, `Protection` and `Tuning` headers and
sources as the blocks land; `test/maxon_epos4_settings_test.cpp`, `test/maxon_epos4_motor_settings_test.cpp`,
`test/maxon_epos4_io_test.cpp`, `test/maxon_epos4_protection_test.cpp`, `test/maxon_epos4_tuning_test.cpp`;
coverage, CLI map, Doxygen; reports `maxon_epos4_08a.md` to `maxon_epos4_08d.md`.

## Acceptance

Tests are driven from the ledger so no documented group disappears: accepted and rejected enumerations and ranges
per hardware row, writes refused outside Power Disable, full-candidate validation before the first write,
readback, partial and unconfirmed writes, epoch advance before a sensor write, invalidation of reference and
capabilities, no automatic save, `6076` confirmed by read only, brake configuration refused without a main sensor,
and raw unknown values that stay inspectable without becoming setters. Physical I/O, brake, current and tuning
validation needs fixtures (EP-G04, EP-G07) and stays NOT RUN.

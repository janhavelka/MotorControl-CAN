# Prompt 77 — Switch-ready limits and homing

Status is **Partial**. The host implementation does not supply the physical
direction, switch reaction, homing or drive soft-limit domain evidence.

## Installed and application behavior

- `getDriveInputFacts` joins checked native DI assignments and effective
  `2101` with the application's per-axis wiring. Optional `60FD` stays raw.
  Move, velocity and homing preparation require same-epoch, current input and
  drive-limit facts. The input guard defaults on. An explicit opt-out only
  bypasses limit admission and is retained with motion results.
- Connected protective input reports, drive soft-limit bits, early stationary
  reports and host velocity travel-window crossings have separate terminal
  reasons. The ordinary cycle already reads `2101` (zero additional SDO
  exchanges). Stop handling keeps its independent evidence and explicit
  retirement. Controller reports do not establish physical cause.
- Software limits are UNKNOWN, KNOWN_DISABLED or BOUND. Native fakes cover
  the BOUND contract. The shipped profile has no qualifying Q05 domain or
  measured home. Each method requires its own connected, inactive switch.
  Method 29 requires an active-to-inactive observation during homing.
- Typed DI snapshots and edits use the ordinary settings and readback
  boundary. Rule 5 limits each unattended edit to one DI3–DI6 field. The
  original image and any uncertain effect survive a failed attempt.
- The shared console exposes the input facts, wiring, limit policy, local
  home check and snapshot/restore routes with an attached axis/settings
  bridge. It accepts externally acquired checked contexts without changing
  Q20. See the [CLI contract](../cli_contract.md#switch-ready-inputs-and-limits).
  S2 implements `Ti` and `Tj` in the same bounded owner. Protocol 19 adds
  the five B4 cases to the existing move and velocity routes.

## Source review

| Source | Revision and state | Relevant decision |
| --- | --- | --- |
| MotorControl-RS | `8618f493199d96df3729ddbfbad35113fb4c5cfc`; clean ESS seam, separate LC57BK work present | `IoQualificationApp::settingsInputFacts` and `scripts/bench_records.py::restoration_plan` supply the freshness and same-target restoration patterns (7f95e46, 852ea51). `IoStatusRecord::RECORDED_INPUT_MAPPINGS` is ESS-specific (05c02d4). `MotionReadinessApp::stopInputs/limitInputs` preserves explicit stops and conservative admission (b977ea0, 93f8f36). `InputStartApp::armPreflight` supplies the exact-target recheck shape (dd2fb1c, bae5048, 9942181, 54b6b04), with no ESS trigger imported. `SoftLimitApp::softLimitState` and e4d0e3d supply the evidence state and pair validation. `docs/ess_homing.md` supplies the per-method input shape (29ca5bf). The method-18 implementation at 1250448, ESS word layout and measured reactions are excluded. |
| FieldCore-node | `b5ab02a9a0246bd258a9c61031bf96f216e3163e`; clean, unchanged since prompt 62 | `Rs485MotorModule::beginRead` and `contracts/MotorControl.h` keep wiring and limit ownership with the caller. |
| Lichuan EN86/ZH86 and retained EDS | Original PDF pp. 7–8, 13–15 and 17–19 reviewed | The documented DI numbering links `2400` with effective `2101`. The two-byte `607D:00` acquisition is specimen-specific (Q01). `2202` codes 0/1 and the EDS default 10 remain distinct. The `607D` frame and drive response to asserted limit/stop inputs remain unestablished. Positive/negative are native labels until the direction mapping is measured. |

## Bench

The [December 1 preflight](../bench/20261201-p77-fixture/README.md) found the
running S2 image `d89fddd4` (route protocol 16). Both read-only identity requests
returned `IDENTITY refused; no work`. The separate readiness acquisition
completed on both nodes, with explicit release of the first retained record.
Both showed released, zero velocity, DI functions 1/2/3/0/0/0/0, zero polarity,
inactive `2101`, raw `60FD=0` and `2202=0`. These agree with the corresponding
November observations and establish the controller-report preflight only.

| Case | Result |
| --- | --- |
| B1, both nodes | Trials 7701/7702 reached 31 of 38 terminals. Both returned two-byte zero at `6099:00`, causing the U8 client check to abort. The documented markers reopened both routes. With the explicit measured width, [7711](../bench/20261201-p77-fixture/measured-b1-n1/rx.txt) and [7712](../bench/20261201-p77-fixture/measured-b1-n2/rx.txt) completed all 38 uploads. The input configuration matches November 4 and November 9. Both read method 24, offset 0, speed words 120/60, ramp word 100, `2202=0` and `607D:01/:02` at the I32 extremes. The native travel domain remains unresolved. |
| B2, DI3–DI6 edit and restore | [7721](../bench/20261201-p77-fixture/b2-n1-polarity-di3/rx.txt) confirmed edit and restore of node 1 DI3 polarity. The console dump overflowed the diagnostic tail and fenced the original campaign. The read-only [7722](../bench/20261201-p77-fixture/b2-verified-n1/rx.txt) matched all 38 original values. With a 32-frame tail and fresh equal baselines, trials 7741–7746 each captured 107/107 terminals without loss and confirmed their restores. Node 1 DI3–DI6 and node 2 DI3 took function 7 and returned to 0. Both DI3 polarity trials observed `2101` bit 3 effective, with raw `60FD` unchanged. The final snapshots matched all 38 baseline values on both nodes. [Captures and timing](../bench/20261201-p77-fixture/README.md#settled-input-trials). |
| B3, live no-motion checks | Both nodes reported `KNOWN_DISABLED` and accepted the guard check with the declared unconnected inputs inactive. Methods 17, 18, 24 and 29 refused with `HomeError::INPUT`, naming DI2, DI1, DI0 and DI0 respectively. No homing command was sent. |
| B4, limited motion and host travel | NOT RUN. A qualified ACTUAL travel witness and command/feedback relation are still missing. The original protocol 18 campaign lacked a B4 route. The protocol 19 route now runs all five cases through the real owner with a synthetic peer. |

## Verification

The strict native build and focused motion, homing, settings, owner, console,
FieldCore consumer, bench and transcript checks passed. Strict Doxygen 1.13.2
passed. The Xtensa 14.2.0 stack gate passed for S2 and S3 at `-Og` and `-Os`,
with zero violations of the frame and known-chain limits. Indirect calls
and SDK frames remain outside those size estimates. On the final S2 polarity
trial the task reported at least 11,008 bytes of free stack, 67,192 bytes of
minimum free heap and a 5,544 μs maximum service gap.

The [implementation CI run](https://github.com/janhavelka/MotorControl-CAN/actions/runs/46738749149)
passed Windows quick, Linux GCC and Clang full with ASan/UBSan, Arduino 3.3.11
and ESP-IDF 5.5.5 firmware/component builds on `d20d3274`. The [diagnostic fix
CI run](https://github.com/janhavelka/MotorControl-CAN/actions/runs/46741121374)
tracks the software revision actually used for the final bench campaign,
`0a95ed28`.

## December 2 independent audit

The profile tests reproduced a limit becoming effective between velocity admission
and word fifteen, a position report that satisfied arrival at the same time as an
input assertion, and a velocity run crossing the opposite host boundary after
an inward start. The profile now uses the fresh setup samples, preserves qualified
arrival, and asks for the run's own stop at either crossing. The soft-limit
selector's acknowledged readback belongs to its configuration epoch. A start
still requires fresh selector and monitor reads. Homing checks both checked DI
images and names the terminal when their data disagree.

The unattended input trial now checks the terminal's effective level before
changing its function. The firmware retains the review requirement through the
last state acquisition. A changed drive report, same-node EMCY or lost evidence
keeps it in review, including an event during the captured terminal tail.
An explicit stop remains available on either node and a snapshot on the edited
node can still collect evidence. The runner compares the B1 summary against the
raw uploads before admitting an edit. The legacy one-write route requires an
attendant. The bounded edit-and-restore route records all three monitor samples.

Protocol 19 sends the five B4 cases through the existing move and finite
velocity paths. It requires a fixture record matching the binding, generation,
firmware, command scale, measured subdivision, response bounds and coordinate
relation before using fresh position reports as a travel witness. The shipping
fixture has no such record. The two negative cases require refusal at admission.
The native fixture exercises inside and inward moves, an outside target, an
outward velocity start and a crossing with the run's own stop.

MotorControl-RS `97d61147`, clean, retains the same input qualification,
stop and limit admission, restoration and soft-limit seams reviewed above.
`MotionReadinessApp::limitInputs` and `IoQualificationApp::settingsInputFacts`
still distinguish the assigned function, input level and evidence age.
FieldCore-node `b5ab02a9`, clean, is unchanged since prompt 77.
The review reopened both original manuals at pp. 7-8, 13-15 and 17-19.
They establish the assignment and effective-level fields. The physical sign
toward either switch, held-limit behavior and the `607D` frame remain unknown.

On the [December 2 bench](../bench/20261202-prompt-audit/README.md), B1 and
B3 passed on both nodes, and seven B2 trials each retained 107 completed
results with zero capture loss. Both B4 preflights refused before CAN work.
The final snapshots matched all 38 original values per node. The unresolved
physical B4 witness and the O1–O4 trials keep this prompt Partial.

## Deferred to owner return

| Step | Exact owner action | Trials unlocked |
| --- | --- | --- |
| O1 | Power-cycle both drives. Reacquire B1 on both, compare identity, complete DI configuration and current stopped/released evidence before any writes. | Fresh baseline and explicit B1–B3; B4 only after all its own evidence gates. |
| O2 | On one isolated node with a power cycle available, at standstill set and restore open-terminal polarity on DI1, DI2, then DI0. Record `2101`, raw `60FD`, `2100`, `6041`, `603F` and EMCY. Then observe slow starts toward and away from an effective limit and one mid-run assertion. Restore polarity and observe recovery. | Drive reaction, sign-to-limit mapping, held-limit away admission and explicit recovery. |
| O3 | Wire 24 V switches on DI0 origin, DI1 positive, DI2 negative per EN86 p. 7. Record DICOM, actual pins and switch type on each drive. Choose normally open at polarity 0 or normally closed with explicit volatile inversion. | Repeatable connected-switch observations and electrical polarity. A broken-wire response still needs a measured check. |
| O4 | Check each switch polarity. Observe limit stops in both directions for moves and velocity, held-limit away starts, and behavior after release. Run 17/18/24/29 from admitted starts and record direction versus `2200`, completion and `607C` effect. With a qualified home and known domain, test `2202=1` against a `607D` window and restore `2202=0`. | Q04/Q11/Q14/Q21 homing and Q05 drive soft-limit enforcement. The separate prompt 62 stop-line trials can share the fixture. |

No instrument software was installed. The optional offline PCAN and UART
export work remains separate from the delivered switch-preparation path.

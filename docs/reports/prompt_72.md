# Prompt 72 | CL86-C enable-fault guards

**Software complete.** The short regression ran in [prompt 66](prompt_66.md).
That campaign saw a clean released enable in run 400.
[10 December](../bench/20261210-attended/README.md) covered the fault case
on node 2. After FF05 and clear, run 212 read `606C=258` after word 7.
The guard issued `0000`. The release operation succeeded but the enable
remained uncertain. The camera recorded −15.5° of travel. Run 213 later
read `8050/0011` and zero speed. These results establish neither a
general displacement bound nor guaranteed recovery.

The profile now checks the effective velocity or position speed against a fresh, reserved
`2201:00` upload before admitting motion. An explicitly attended finite velocity range probe
can exceed the margin. An associated FF05, or nonzero speed reported after enable word seven,
raises an application advisory. The operator hold is per axis. An acknowledgement sends no
frames and a later observed boot-up clears the hold.

The original enable terminal survives its follow-up. Only an acknowledged seven and a
definitely unsent fifteen allow the session to offer that cycle, missing ERRORS and a fresh
`2500` to the measured release table. A refused release and a release with a lost reply
have independent outcomes. The session gives up on stale or superseded evidence.

## Evidence and sibling audit

| Source | Behavior adopted or rejected |
| --- | --- |
| MotorControl-RS, main `3dfa4c6f`, clean | `src/profiles/ess_rs/Velocity.cpp::prepareVelocity` checks configuration and the finite stop budget at admission. `Position.cpp::prepareMoveAbsolute` validates the requested target before preparation. `Actions.cpp::advanceAction` correlates transport and execution evidence. Adopt those boundaries and keep pulse arithmetic in the Lichuan profile. |
| FieldCore-node, develop `f3db91bf`, clean at final refresh (initially `4e24a855` with local edits; motor module unchanged between the two) | `src/devices/rs485_motor/Rs485MotorModule.cpp::takeMotorResult` delivers the retained result independently from module health. Adopt application ownership of operator disposition. The consumer supplies no Lichuan power-cycle rule. |
| EN86/ZH86 pp11-13, 16-19 and the original LC_StepDriverCAN V1.1 EDS | `2201` is a U16 subdivision. Page 11 gives 0..65535 and p18 gives 400..51200. The profile uses the shared supported range. The EDS declares `6040` U16, `606C` I32, `2500` U16, `6081` U32 and `60FF` I32. The mode table on p13 instead labels the velocity target unsigned. Word fifteen in mode 3 can start the motor. No manual establishes the ceiling, the fault-state signature, a 100 ms recovery window or a release from an unmeasured row. |
| [November 13 bench report](2026-11-13_enable_fault_state.md) and [source audit](2026-11-13_enable_pull_sources.md) | Two CL86-C specimens, fingerprint `00040192/000C/0020`. At subdivision 51200 node 2 reported 2976 rpm at a 3000 rpm request (2.56 MHz nominal, trial 5877, stop uncertain) and FF05 at a 3200 rpm request (2.73 MHz, trial 5881). The nominal command rate is inferred from rpm and subdivision. The 2.5 MHz margin is project policy. Trial 5991 supplies the switched-on release row. A position-counter step at seven supplies no fault signature. |

## Review and verification

Three GPT-6 workers covered pulse admission and its native fixtures, application admission
and console tests, and independent review of the word-seven guard. The precise worker variants
and reasoning settings were unavailable at handoff. The reviewer challenged the ordering of
FF05 and boot-up when both arrive between application polls, stop selection after an unsent
fifteen, and uncertainty after a lost release reply. The lead integrated the changes and
checked the combined suite. All five capacity configurations acquired each axis's own `2201`.
The transcript fixture signed its simulated host commands with the bench CRC encoder.
The operation-ledger mutation suite took 141 seconds locally and exceeded CTest's 90-second
limit. Caching the call graph by exact source contents brought all 47 cases down to 24 seconds.

Host regressions cover pulse limits, evidence age and invalidation, motion changes, a queued
fifteen withdrawn before handoff, controller handoff, confirmed transmission and reply loss.
The application and bench fixtures check that no release, enable or clear is inferred from a
power-cycle advisory. The strict verifier runs host, package, firmware, stack and documentation
gates on each pushed revision. The integrated focus run passed the native motion, ownership,
console, bench route and installed-consumer scenarios. The S2 capture verifier passed 159 tests,
including a lost release reply and a forged guard suffix. The operation map reconciled 246 public
overloads. Doxygen 1.13.2 passed with warnings treated as errors. The Arduino compile/link gate
passed, and the strict Xtensa stack check found zero breaches for ESP32-S2 and ESP32-S3 at
`-Os` and `-Og`. The pinned ESP-IDF 5.5.5 builds run in the firmware CI job.

| Physical acceptance item | Disposition |
| --- | --- |
| Unsaved subdivision and loop selector | Previously measured volatile on the named specimens. [November 16 campaign](2026-11-16_hil_campaign.md) |
| Fault-state mode 1 enable and experimental release within 100 ms of seven | Deferred at the original review. On 10 December run 212 issued `0000` 65.7 ms after word 7. The release succeeded and the enable remained uncertain. Protocol 17 exposes both experiment options and retains the individual transfer timestamps. No new release row is qualified. |
| 3000 rpm, 500 ms ramp, subdivision 51200 | Node 1 previously completed cleanly. On 10 December node 2 reported 2976 rpm in run 200. This is one observation at those settings. [November 16 campaign](2026-11-16_hil_campaign.md) |
| Short two-node regression | On December 2 the recorded ESP-Prog2 was available. The actions and tuning readiness acquisitions passed on both released nodes at `83d90d2c`. The later attended case is summarized above. [Raw records](../bench/20261202-prompt-audit/README.md) |

## Independent audit, 2 December 2026

The owner fixture reproduced a cancelled word fifteen followed by experimental `0006` on
the measured open-loop switched-on row. The follow-up now asks the ordinary release table
first and uses the experiment only on a refused report. The fixture confirms exactly one
`0000` release. The offline S2 verifier also allowed the bench's experimental zero to
replace a measured word. A synthetic capture now checks that it accepts the measured
`0080` on its row and rejects a substituted zero. The measured rows and their firmware
scope are unchanged. Trial 5991's fresh `8033/0001` predecessor and `8050/0011` release
were rechecked against the [original bench log](../bench/20261113-ladder/night.log).

MotorControl-RS `97d61147`, clean, retains operation-local route, step and TX evidence
in `src/profiles/ess_rs/Actions.cpp::advanceAction`. Its `Velocity.cpp::prepareVelocity`
and `Position.cpp::prepareMoveAbsolute` validate the requested command before admission.
FieldCore-node `b5ab02a9`, clean, retains the separate application result through
`src/devices/rs485_motor/Rs485MotorModule.cpp::takeMotorResult`. These boundaries apply
to the CAN release and advisory. The pulse margin and release words remain CL86-C policy
and specimen evidence. The review reopened EN86/ZH86 pp11–13 and 16–19 and the original EDS.

The native enable, release, velocity, velocity owner, probe motion actions, bench console
and bench route tests passed. The S2 evidence suite passed 160 tests and the runner
passed 76. The power-cycle experiment was deferred at this review. See the 10 December result above.

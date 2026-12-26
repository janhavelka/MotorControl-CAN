# P7 review of drive actions, motion, commissioning and faults

The [allocation](../prompts/driver/P7_coverage.md#inventory-at-30b976e4)
assigns these 31 EDS entries and 25 manual keys to four leads. Bare object
numbers mean subindex 00. Follow the [ledger](../reference/lichuan_objects.json)
for each EDS section and the [operation map](../reference/lichuan_operations.json)
for headers and test registration. Test names below identify assertions
reviewed in `test/<name>_test.cpp`. See the [driver progress](../prompts/driver/PROGRESS.md)
for the remaining qualifications and the [P7 report](P7.md) for verification.

I compared the [English][en] and [Chinese][zh] 86C PDF pages (cover counted)
with the [V1.1 EDS][eds]. The [drive](../audit/2026-12-18_cl86_drive.md)
and [CANopen](../audit/2026-12-18_cl86_canopen.md) audits record the conflicts.
Observations below apply to the free-shaft CL86-C specimens on the OPTAK
ESP32-S2 and TJA1051, nodes 1 and 2 at 1 Mbit/s unless indicated, model
`0400`, firmware `0200`, hardware/software `0C/20` in hex. D18 requires
explicit model binding. The capture keys identify the numbered directory
and its `rx.txt` or `console.jsonl` in [8 December][d8], [9 December][d9],
[10–16 December][d10] or [16 December targets][d16]. Camera results come
from the [9 December][cam] and [later][later] campaign notes.

The [console](../cli_contract.md) uses [ProbeApp][app], [ProbeMotion][motion]
and [ProbeCommissioning][commission]. Ordinary Q20 refusal can coexist with
a checked getter and a reviewed bench upload. No read establishes harmless
polling. For actions, `nextAction/advanceAction` retain the command history,
execution, observations, completion and uncertainty in `ActionContext`.
Acknowledgement alone leaves the effect open.

## P1 · Enable, mode and stops

Manual §§3.1–3.3 and dictionary, pp. 11–13 and 16–18. Use U16 WO
`6040` and U8 WO `6060` per EDS despite RW text. Neither has a read path.

| Key and evidence | Call, consumer and host assertion | Observation and remaining P1 work |
| --- | --- | --- |
| `motion_monitor`, `status_interpretation` · `2100`, `6041`, `6061` | `read state monitors` and `read state status` use `prepareState/getStateBlock`. `reads` checks U16 monitor and status, raw U8 display, complete blocks and stale refusal. `drive_state` checks `getStateInterpretation` with explicit layouts and unknown indications. ProbeMotion selects EN86 for its report. | 9 Dec 036 reads `8437/0001` then `8031/0011` in status/monitor order. Keep bits 2/3/4 of `2100` as running/alarm/released and observe only despite EDS RW. EN86 alarm bit 7 and ZH86 bit 3 conflict. Use fresh paired reports and compare physical state. |
| `mode_selection` | `mode` → `prepareModeSelect`. `mode_select` checks one byte to `6060`, waits for matching `6061` for 1, 3 or 6 and rejects undocumented codes. Already selected needs no write. | 9 Dec 028 and 072 show 0 → 1 and 1 → 3 on node 1. No write to the display despite translated wording. Check released starts individually. Mode 6 alone cannot qualify P6 homing. |
| `enable_transition` and related release | `enable` → `prepareEnable`. `enable_action` checks one `607A` and `60FF` acquisition, then `6040` words 6, 7, 15 and observations, including a lost reply. `motor-release` → `prepareRelease`. `release_action` checks the measured rows, already released without a word and refusal outside the table. | 9 Dec 098 node 2 moved +4.4° at word 7 before a new target. 036/039 show release with 6, but experimental 088 gave `C031/0015` despite zero speed. Keep S57/S58 open. Check the cancelled mode 1 word-7 case and mode 3 idle separately. |
| `normal_stop` | `stop normal` → `prepareStop(HALT)`. `stop_action` checks one `010F` from the eligible predecessor, no enabling preamble, active after ACK, then monitor-based completion. ZH86 p. 12 shows decimal 271. | 9 Dec 086 node 1, mode 3, 30 rpm, 500 ms ramps, observed halt in about 534 ms. Measure remaining travel and torque for the stated start. |
| `emergency_stop` | `stop fast` → `prepareStop(QUICK_STOP)`. `stop_action` checks `000B` and prerequisite refusal. For both words in modes 1 and 3, urgent submission followed by cancellation or timeout retains uncertainty after possible TX. A late reply cannot change the result or trigger a replay. `velocity` separately checks released standstill across two matching position and zero-speed cycles. | 9 Dec 078 had an ACK and two observations but ended uncertain. 079 separately acknowledged standstill. 082 and 084 confirmed in three observations each. Camera timing cannot resolve short stops accurately. Measure torque, distance and retained targets. |
| `0x605D:00` · I04, owner 31 | I16 RW halt option, default 1. [P1](P1.md#admission-and-evidence-limits) added `DriverGroup::HALT_OPTION` and signed `haltOptionRaw` through `getDriver`. The [offline caller](../../examples/driver_settings_preview/main.cpp) and [haltOptionRead](../../test/driver_settings_test.cpp) exercise this path. No qualified option setter or CL86-C option semantics. | 2 Nov [node 1](../bench/20261102-motion-readiness-node1/rx.txt) and [node 2](../bench/20261102-motion-readiness-node2/rx.txt), step 13, returned `4B 5D 60 00 01 00`. Raw 1 proves no stop choice. Ordinary console reads still refuse under Q20. The getter does not select a stop. |

## P2 · Position, velocity and scale

Manual §§3.2–3.3 and dictionary, pp. 11–13 and 16–18. The console
`driver read` groups use `prepareDriverRead/getDriver`. The
[driver_settings](../../test/driver_settings_test.cpp) tests check complete
groups, unqualified raw values and rejection of stale evidence.

| Key and evidence | Call, consumer and host assertion | Observation and remaining P2 work |
| --- | --- | --- |
| `default_direction`, `subdivision_and_position_scale` · `2200/2201` U16 RW | `driver` reads both. [BenchRoute][bench] uses `prepareSubdivisionSettings`. `settings_owner` checks one released `2201` write, both readbacks, unchanged direction and no write outside 400–51200. This is the overlap with p. 11's 0–65535. | Later 097 reads 0/1000, changes to 0/4000. On 9 Dec at `2201=1000`, 032 and 064 each returned +100000 counts. The camera recorded +100.000 and +100.03 turns, counterclockwise from the shaft end, with cruise rates 297.60 and 297.58 rpm at 300 commanded. Run 064 used an earlier estimator with 9° standstill jitter. No typed `2200` setter. Establish CAN effect and viewpoint for both codes before a reversible write test. Verify source and expiry of each scale. |
| `6064/606C` I32 RO | `read state feedback` → `prepareState/getStateBlock(FEEDBACK)`. `reads` checks signed values and incomplete acquisitions. | 9 Dec 032 has moving feedback. Targets 934 reads position zero with target 1000 after restart. Calibrate speed and travel independently. No assumed origin or universal rpm scale. |
| `607A/60FF` I32 RW | Separate `position-target` and `velocity-target` groups. `positionTargetRead` and `velocityTargetRead` check signed four-byte results via `positionTargetRaw` and `velocityTargetRpm`. | Later 530 reads 5000 and 120 as separate operations. Neither proves applied motion. Use p. 11 and EDS for position despite `I3C`. Keep p. 13 U32 velocity versus p. 17 and EDS I32 unresolved for reverse operation. |
| `6081/6083/6084` U32 RW | `motion-parameters` reads rpm and two ms values. `driver set` → `prepareDriverSettings/getDriver`. `settings_write` checks changed subsets, ordered downloads, readback mismatch and partial failure. | 9 Dec 032 reads 60/100/100 then stages 300/500/500 in a move. Later 714/717 acknowledged ramp changes with an unchanged target and `003F`, yet travel fit the old ramp better. Measure active effect separately. |
| `position_parameters`, `position_coordinate_mode` | [angle_preview](../../examples/angle_preview/main.cpp) calls `preparePositionParameters`. [position_parameters](../../test/position_parameters_test.cpp) checks quantization, reference and range. `move` → `prepareMoveAbsolute` or `prepareMoveRelative`. Both [absolute](../../test/move_absolute_test.cpp) and [relative](../../test/move_relative_test.cpp) golden cases assert `607A` then `6081/6083/6084` before the edge. Relative sends 2500 from 1000, observes 3500. | 9 Dec 032 writes +100000 and `005F`. 122 begins with an absolute `001F`. Keep commanded-base evidence synthetic. Compare user units, endpoint and shaft in both directions. |
| `position_trigger`, `position_transition_examples`, `position_update_policy` | `nextMove/advanceMove` use bit 4 rising, bit 6 for relative, bit 5 for immediate. `move_absolute` and `move_relative` check single `001F/005F` edges, fresh acceptance/completion and `000F` rearm. They refuse ordinary immediate requests. `move_replacement` checks experimental `prepareMoveReplacement`, including lost write without replay. | 9 Dec 122 replaced via `003F`, 126 buffered one via `001F`, 130 bare `607A` left the move unchanged. 134 saw no stop on falling bit 4. Queue depth and relative immediate `007F` remain unqualified. Test stale acceptance and interruption during replacement. |
| `velocity_parameters`, `velocity_start_order` | `velocity` → `prepareVelocity/nextVelocity/advanceVelocity`. `velocity_owner::releasedModeChangeAndQualifiedReverse` checks that a separately qualified change from released mode 1 writes `6060=3` once, before the parameters. The [velocity sequence](../velocity.md) requires fresh confirmation at `6061`. `velocity_owner` checks `60FF/6083/6084` before 6, 7, 15 per ZH86, running evidence and one due stop with observed completion. EN86 puts enable first. `velocity_change` checks one changed rate and the original stop, including failure without replay. | [Node 2 trial 917](../bench/20261109T1125Z-r2c-mode3-node2-917/rx.txt) observed the isolated 1 to 3 change while released, without a velocity start. 9 Dec 082/084 changed 30 to 45/60 rpm. 8 Dec 019 and 025 each observed a quick stop, with +7 and −663 counts respectively between position readbacks after words 6 and 7, before word 15. Between them 022 was uncertain and 024 separately acknowledged standstill. [P2](P2.md) checked S22 on the host. The record still requires in-run loop and scale evidence, independent travel and verified stops. |

## P3 · Address, heartbeat and retention

Manual §§2.2.4, 3.5–3.6, pp. 9–10, 15 and 18, plus EDS DeviceInfo.
The [communication bench][comm] calls `prepareCommunicationRead/getCommunication`.
`communication` checks NETWORK and NODE_SETTING widths, raw values, stale
rejection and review grants. `reads` also tests `prepareConfig/getConfig`
for NETWORK. Ordinary `read config` rejects the group under Q20.

| Key and evidence | Call, consumer and host assertion | Observation and remaining P3 work |
| --- | --- | --- |
| `1200:00..02` | NETWORK checks U8 count and U32 request/reply IDs. EDS RW on children conflicts with the default server constraints. No route setter. | Later 228 read 2, `601/581` and 2, `602/582`. Keep fixed pending model-specific change and recovery evidence. P5 owns `1014` and P4 owns `1005`. |
| `1017` U16 RW | `communication heartbeat 1000` → `prepareCommunication`, explicit `prepareCommunicationConfirmation`, `getCommunication`. `heartbeat_communication` checks bytes `E8 03` after a fresh zero, uncertainty until readback, bad candidates and reboot. | Later 244 read 0, wrote 1000 ms, read 1000 and observed `701 7F`. S56 needs verified cessation and restoration for other transitions. No inferred host-loss response. |
| `software_node_setting` · `2203` U16 RW | `node-setting` → `prepareNodeSetting/getNodeSetting`. `node_setting` checks baseline, one download, original-route readback in a new epoch, stored with activation unknown and separate `prepareNodeSettingConfirmation` after loss. | Under DIP 1, later 356 and 478 stored 5 with replies at 1. Run 479 restored 0. With all OFF, 373 timed out uncertain. 381/383 `PDOW_F` saw `705 7F`, 382 refused `useaddr 5` locally. No identified SDO peer at 5. After power cycling, 393 read 0 at 1. S28 needs route retirement, isolated identity and independent confirmation deadlines before cold activation testing. |
| `dip_node_selection`, `dip_bitrate_selection` | Physical switches, no CAN setter. SW1–5 select 1–31 or user setting. SW6/7 select 125, 250, 500 or 1000 kbit/s. `node_setting` checks attested DIP and baseline. `probe_console` checks `checkHostBitrate` and refusal of `bitrate reopen 50000` before any callback or wire work. | Later 443–459 checked 500 and 1000 on both nodes. Verify 125 and 250 with identity and restoration. The extra EDS rate of 50 has no documented switch position. |
| `2300` U16 RW upload | `prepareDriverRead(PERSISTENCE)/getDriver` returns `persistenceRaw` without interpretation. `driver_settings` checks a U16 upload through the owner in `realOwnerGroups` and rejects malformed replies and invalid review in `persistenceRead`. [BenchRoute][bench] uses the typed read around explicit commands. | Later 057 refused ordinary `driver read persistence` under Q20. Targets 848/850 used the separate [S2 commands 5 and 6](../../examples/s2_bench/main/main.cpp) for one raw upload each, returning 2/0 on nodes 1/2. [raw_evidence](../../test/raw_evidence_test.cpp) `persistenceReadOnly` checks the single request, width, abort and timeout. Neither reading establishes busy, rearm or durability. |
| `save_parameters` | `persistence save parameters` → `prepareSave`. `persistence` checks one `2300=2`, ACK with restart unknown, retained uncertainty on loss and separate `verifyPersistence` rejecting reapplication as survival. Verification is a native call outside the console. | Later 115 saved. After boot 214, 217 read `6083=200`. The first cold `2201=4000` evidence is **234**, op 51 before op 53 restored 1000, beyond the 214–229 summary. After save 246, 303–304 read 100/1000 and `1017=1000`. Targets 870/934 show node 2 heartbeat retention. Compare each changed field before reapplication. |
| `restore_factory_parameters` | `persistence restore factory settings` → `prepareFactoryRestore`. `persistence::commandsAndKnowledge` checks a single `2300=1`, independent verification and no saved-field credit for a factory comparison. | Later 489 ACK, `2300` zero before and after, heartbeat ceased. After restart the 20 backup fields matched but 511 showed `1017=0`, mode 0 and `8037/0001`. Recovery 517–530 returned node 1 to 1000 ms, mode 1, `8031/0011`. [P3](../prompts/driver/P3_configuration.md) owns the field comparison. Complete defaults and flash timing remain unknown. |

## P5 · Faults and coordinate changes

Manual §§3.5–3.7, pp. 15–16, 18 and 20. The [incident inventory][fault]
covers series 54–122 only. I counted acknowledged step pairs in the
[packed November ladder][ladder] separately. Of 34 requests, 5203 and
5210 stopped before writing, 21 had both controlword ACKs
and 11 had both vendor ACKs. These are transfer counts.

| Key and evidence | Call, consumer and host assertion | Observation and remaining P5 work |
| --- | --- | --- |
| `error_codes`, `led_alarm_and_reset_class` · `1001`, `603F`, `1003:00..04` | `read state errors` and `history` require reviewed acquisition. `prepareState/getStateBlock` in `reads` checks U8/U16 errors, count 0–4 and that many U32 entries, rejecting forged or incomplete history. EDS RO prevails over manual RW for `603F`. No history clear. LED observation remains external. | 9 Dec 012/013 returned empty histories, providing no child samples. Keep raw FF05, incident and LED independent. FF01 overcurrent and restart-only alarms remain blocked. Correlate a natural fault, LED and raw events. |
| `1014` U32 RW | NETWORK read as above. `communication` checks the ID. No qualified EMCY route setter. `network_events` covers incoming events independently of the read. | Later 228 returned `81/82`. Capture independent bus timing and preserve EMCY even with empty history. A route change needs retirement and recovery evidence. |
| `fault_reset_controlword` | `alarm-clear` → `prepareClearAlarm(CONTROLWORD_BIT7)`. [alarm_clear](../../test/alarm_clear_test.cpp) checks `6040=0080`, ACK before `0000`, observed clear and final ERRORS acquisition. `defaultIsControlword` retains the December `0001` then `8050` readings and zero final errors separately from the FF05 incident. Both methods preserve incident and possible uncleared bit/value on a lost reply. | November 5352 read `2100=0001` then `6041=8050`. Only 5353 showed the released pair `8050/0011`. All eleven in series 54–122 had later clear reports. Separately, [December][d10] runs 171, 181, 189, 288 on node 1 and 204 on node 2 show `81/FF05`, two ACKs, `2100=0001` then `6041=8050`, final `1001/603F=0/0`. These sequential reads cannot establish mechanical release. `release_action` now drops the separate single `0080` release reply and checks uncertainty without replay. |
| `fault_reset_vendor_object` · `2301` | Application or [BenchRoute][bench] selects `prepareClearAlarm(OBJECT_2301)`. No ordinary console selector. `alarm_clear` checks only `2301=1` then 0, the latter by policy. ZH86 p. 18 omits this EN86 and EDS action. | November 5323 acknowledged both writes but ended uncertain under the original rule. 5323 lacked a final ERRORS read. Follow-up 5324 read `603F=0`. The current replay accepts clear without release, then injects `FF05/81` to check raw retention. Eight of nine later follow-ups showed clear without release, one FF05 again. 5696 remained uncertain outside that interval. |
| `clear_current_position` · `2302` | `position-clear` → `prepareSetDevicePosition`. `counter_clear` and `reference_action` check 0 → 1 → 0, coordinate invalidation once at possible transmission of 1, zero feedback and uncertain prefixes. | 9 Dec 067 node 1 changed `6064` from 110000 to zero without visible movement. 070 was a separate enable. `counter_clear` checks reference and limit invalidation separately. Zero establishes no home. |

**I04 host coverage.** [P5](P5.md) added standalone `0x2301:00` and
`0x2302:00` U16 uploads (owner 32). The [example](../../examples/driver_settings_preview/main.cpp)
uses `prepareDriverRead` with `ALARM_RESET` or `POSITION_CLEAR` and checks
`getDriver`. [actionWordReads](../../test/driver_settings_test.cpp) tests each
one-use owner grant, unsigned boundaries and unchanged output on wrong
width, abort or timeout. No qualified device read or Q20 polling permission.

[en]: ../reference/vendor/86C_CANopen_user_manual_en.pdf
[zh]: ../reference/vendor/86C_CANopen_user_manual_zh.pdf
[eds]: ../reference/vendor/LC_StepDriverCAN_V1.1.eds
[d8]: ../bench/20261208-attended/runs.zip
[d9]: ../bench/20261209-attended/runs.zip
[d10]: ../bench/20261210-attended/runs.zip
[d16]: ../bench/20261216-targets/runs.zip
[cam]: ../bench/20261209-attended/README.md
[later]: ../bench/20261210-attended/README.md
[app]: ../../examples/common/ProbeApp.cpp
[motion]: ../../examples/common/ProbeMotion.cpp
[commission]: ../../examples/common/ProbeCommissioning.cpp
[bench]: ../../examples/s2_bench/BenchRoute.cpp
[comm]: ../../examples/s2_bench/CommunicationBench.cpp
[fault]: prompt_50_fault_evidence.json
[ladder]: ../bench/20261113-ladder/packed/MANIFEST.json

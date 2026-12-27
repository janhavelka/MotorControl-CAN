# P7 communication evidence

This is the P4 part of the [inventory](P7.md#inventory-at-30b976e4)
and a separate check of the services shared by several leads. The captures
refer to the two CL86-C specimens on the OPTAK ESP32-S2 and TJA1051 bench
at 1 Mbit/s, model `0400`, firmware `0200`, versions `0C/20` in hex.
Indices and CAN IDs are hex. Timer fields below are raw decimal readings.
Test names refer to [CTest registration](../../test/CMakeLists.txt).
An observed experiment leaves the ledger's qualification flags unchanged.

## Profile reads

I compared the [V1.1 EDS](../reference/vendor/LC_StepDriverCAN_V1.1.eds)
with [EN86](../reference/vendor/86C_CANopen_user_manual_en.pdf) and
[ZH86](../reference/vendor/86C_CANopen_user_manual_zh.pdf), §3.6.1
pp. 15–16 for maps and §3.2 pp. 11–12 for the position trigger.
The manuals give no general remap or SYNC timing procedure.
The [communication review](../audit/2026-12-18_cl86_canopen.md#pdo-and-sync)
distinguishes the protocol's 100 µs inhibit and 1 ms event units from
specimen behavior. None of the following configuration fields is itself
PDO-mappable in the EDS.

| Exact expansion for k = 0, 1, 2, 3 | EDS declaration and checked result |
| --- | --- |
| `1005:00` (1) | U32 RW, `NETWORK` → `network.syncCobId`. Also v2 read 19 via `prepareConfig`, `nextRead`, `advanceRead`, `getConfig` in `reads`. No drive-side SYNC ID setter. |
| `1400+k`, `1800+k`, each `:00..05` (48) | `RPDO_COMMUNICATION` and `TPDO_COMMUNICATION` → `communication`. Highest subindex U8 RO, then RW COB-ID U32, type U8, inhibit U16, compatibility U8 and event U16. Keep :04 observational under Q17. |
| `1600+k`, `1A00+k`, each `:00..04` (40) | `RPDO_MAPPING` and `TPDO_MAPPING` → `mapping.countRaw` U8 RW and all four `words` U32 RW, including inactive slots. Each word encodes index, subindex and bit length. |

[CommunicationReads](../../examples/s2_bench/CommunicationBench.cpp)
(`K<node>`) calls `prepareCommunicationRead`, `nextCommunication`,
`advanceCommunication` and `getCommunication` with PDO number k + 1.
[communication](../../test/communication_test.cpp) `allRowsThroughOwner`
checks the exact 95 upload requests, widths, values, field provenance and
absence of map installation. These include P3's `1017/1200/2203` and P5's
`1014` once per node. The 88 PDO reads require individual review.
`cobIdWordsAlone` also exercises all eight :01 selectors, rejecting missing
or fifth PDOs. Those uploads serve collision checks in
[ProbeCommissioning](../../examples/common/ProbeCommissioning.cpp).

I compared ordered object, subindex, size and data in
[1063](../bench/20261217-clocked/runs.zip),
[1094 and 1107](../bench/20261217-clocked/dispatch-runs.zip) and
[1114](../bench/20261217-clocked/restoration.zip), file `rx.txt` in each
run. All 190 successful uploads in 1114 match 1063 and 1094. Only node 1
`1403:02`, `1603:00/01` changed from 1107, back to 255, 0 and 0 after a
cold restart. Both nodes read `1005=80`, type 255, highest subindex 5,
compatibility 0. Inhibit/event were 0/1000 for every RPDO and 100/0
for every TPDO, versus EDS TPDO 0/100. All inactive words read zero.

| Route | IDs for nodes 1 / 2 | Observed baseline and separate use |
| --- | --- | --- |
| RPDO1 | 201 / 202 | `60400010 60600008 60980008 607A0020`, eight bytes. No controlword-only send on this map. |
| RPDO2 | 301 / 302 | Empty. Node 1 target-only trial below. |
| RPDO3 | 401 / 402 | Empty. No payload effect established. |
| RPDO4 | 501 / 502 | Empty. Node 1 asynchronous stop and type-1 Shutdown trials below. |
| TPDO1 | 181 / 182 | `60410010 60610008 60640020`, seven bytes. No `2100` or `606C` sample. |
| TPDO2, 3, 4 | 281 / 282, 381 / 382, 481 / 482 | Empty. [Node 1 Start](../bench/20261106T1314Z-pdo-node1-stream/rx.txt) produced DLC 0 on all three. No mapped feedback proved. |

## Profile edits and effects

The [configuration implementation](../../src/profiles/lichuan_c/PdoConfiguration.cpp)
uses `nextPdoConfiguration`, `notePdoConfigurationTransmission` and
`advancePdoConfiguration`. The promoted configuration generation alone
cannot establish a sample's meaning. Compare the literal transfers in
[pdo_configuration](../../test/pdo_configuration_test.cpp) with the
[application tests](../../test/probe_commissioning_app_test.cpp).
The console requires an externally armed matching plan for `pdo apply`.
In [PdoExperiment](../../examples/s2_bench/PdoExperiment.cpp), timer `E`
uses the fixture-qualified scope. Map `m` and type `J` require isolated
experiments. That distinction does not promote a ledger row.

| Reviewed path | Host assertion | Physical scope |
| --- | --- | --- |
| `prepareTpdo1Configuration` → `getTpdo1Configuration`, [preview](../../examples/pdo_configuration_preview/main.cpp), `pdo apply map3-to-map2` | Fresh Pre-operational and nine-field baseline. Disable unchanged ID at `1800:01`, zero `1A00:00`, write :01/:02 status and position, set count 2, re-enable. Six acknowledgements still require nine matching reads. Each failure preserves the partial result. | [Node 1](../bench/20261102-nmt-pdo-tpdo1/rx.txt) confirmed all 24 services. [After power cycle](../bench/20261102-nmt-pdo-reboot-node1/rx.txt) map 3 was back. |
| Same calls, `pdo apply timer` and [S2](../../examples/s2_bench/README.md) `E` / `J` | One Pre-operational `1800:05` U16 0 ↔ 100 or `:02` U8 255 ↔ 1 with matching map 3. Nine verification reads. [pdo_experiment](../../test/pdo_experiment_test.cpp) covers unresolved routes, pressure and restoration. | Node 2 [timer 100](../bench/20261106T1614Z-pdo-p7-replay-b/rx.txt) and [back to 0](../bench/20261106T1616Z-pdo-p7-replay-d/rx.txt). Node 1 [type 1](../bench/20261116-p51-type1-setting/rx.txt) and [back to 255](../bench/20261116-p51-restore/rx.txt). Other [raw timer trials](2026-11-06_pdo_stream.md) do not extend the typed range. |
| `prepareRpdoConfiguration` → `getRpdoConfiguration`, `rpdo configure` 1–4 | `rpdoSequenceReadback` exercises `60400010` on each RPDO with types 254 and 255 in synthetic tests. The isolated console experiment selects only 255. Disable, clear count, write :01, set count 1, type and event, enable. Verify communication :01/:02/:05 and map :00/:01. A third-write timeout leaves mask 3 and uncertainty. `prepareRpdoControlword` allows `0006/000B` on a current confirmed map. An invalid word leaves the map and output unchanged. A new node generation after boot prevents reuse. | [10 December](../bench/20261210-attended/runs.zip) 340–342, node 1 RPDO4 at rest. Matched readback, local TX of `000B`, then `6041` from `8437` to `8050`. No moving or shared stop claim. |
| Isolated type 1, event 1000, `rpdo target-map` / `shutdown-map` | `rpdoTargetTrial` and `rpdoShutdownTrial` require separate trial records, exact IDs and full match. `prepareRpdoTargetMarker` encodes −1/0/+1 as I32 pulses for RPDO2. `prepareRpdoShutdownTrial` requires release evidence for RPDO4 `06 00`. `probe_commissioning_app` refuses `rpdo send 4 001F` with unchanged send count. | [16 December](../bench/20261216-targets/runs.zip) 956 sent `301 FFFFFFFF` then `01000000`, read `581 437A600001000000` before 958's SYNC. [Restoration](../bench/20261216-targets/README.md#target-only-result) checked the original maps. In 1074 and 1101 above, ten empty `080` handoffs preceded `501 0600`, then a diagnostic `181` copy and `581 4B41600031800000` without pulse 11. Neither trial sent a rising bit 4. |

[P4](P4.md#identifier-change-and-failure-handling) verified the changed-ID
sequence on a strict host receiver. The native and console paths disable
a valid route with its old ID before changing it. They require a fresh
selected word and preserve uncertainty on partial failure.
No other TPDO setter, arbitrary map,
inhibit, compatibility or SYNC-ID edit is established. Before expanding
that subset, require applicable semantics, a typed request, exact order
and readback tests and a restored isolated trial for the selected route.
Measure inhibition with a faster source and RPDO expiry independently.
P4 still needs physical evidence for type 254 and the other asynchronous routes.

## Shared services

These are separate from EDS workflow claims. The
[console](../../examples/common/ProbeConsole.cpp) and S2 examples share
the application owner. The [service contract](../canopen_services.md)
identifies the selected CANopenNode backend.

| Service and consumer | Behavioral check | Observation and remaining owner |
| --- | --- | --- |
| `discover passive/probe/identity`, [DiscoveryScan](../../examples/common/DiscoveryScan.cpp) `begin` → `result`, `prepareProbe/checkProbe` or `prepareIdentity/getIdentity` | `discovery`, `discovery_scan`, `discovery_bench` check no passive TX, two probes vs 18 identity uploads for two routes, deadline, retained findings and silent selection. | [9 November](../bench/20261109T1119Z-r2-p37_discovery/rx.txt) passive window silent, both probes `00040192`. P3 needs positive addressed identity and old-route retirement after a node change. D18 still requires explicit model binding. |
| SDO, `checkRequest/checkReply`, `SdoClient::admit` → `result`, owner `admit/result` in `K` | `sdo_codec`, `sdo_transfer` check 1–4 byte commands, correlation, segmented data, abort and timeout. TX confirmation alone yields no upload. `sdo_reconciliation` rejects ambiguous late evidence. | 1114 confirms expedited exchanges on `601/581` and `602/582`. No segmented CL86-C need established. P5 tests lost replies through recovery, P3 keeps the default server routes fixed. |
| `nmt`, `makeNmtRequest`, owner `admitNmt/nmtResult` | `nmt_codec` checks `01/02/80/81/82` at 0, 1 and 127. `nmt_owner` and `nmt_services` retain TX separately, reject pre-handoff state and preserve possible SDO effects on Stop. | Node 1 [Pre-operational TX](../bench/20261102-nmt-pdo-preop1/rx.txt) and [later state](../bench/20261102-nmt-pdo-network2/rx.txt). [Node reset](../bench/20261113-ladder/packed/20261113T134006Z-nmt-reset-n1.tar.xz) and [communication reset](../bench/20261113-ladder/packed/20261113T162844Z-nmt-resetcomm-n2.tar.xz) confirm local TX only here. [S0054](../bench/20261116-hil/packed/S0054-n1-nmt30.tar.xz) and [S0055](../bench/20261116-hil/packed/S0055-n2-nmt30.tar.xz) read 30 rpm before and after Stop then Pre-operational. P5 needs fresh post-reboot evidence. No broadcast effect inferred. |
| Heartbeat, boot and EMCY, `checkNetworkEvent`, `takeNetworkObservation`, `network` and `serviceEligibility` | `network_codec`, `network_events`, `network_receive_time` check bytes, age bounds, independent fault data, two active SDO channels and boot invalidation even with full history. | 1101 shows `701 05` and `702 7F`. [Cold restart](../bench/20261217-clocked/README.md#second-restoration) affected node 1 alone. [5198](../bench/20261113-ladder/packed/S0025-n1-L4500.tar.xz) recorded `05ff810000000000`. P3 owns producer changes, P5 the loss response and fault witness. No `1016` or host-loss stop established. |
| PDO, `pdoProfile/pdoTemplate`, `pdoMapFromReadback`, `validatePdoMap`, `decodePdo`, `pdoFreshness`. `pdo SLOT` only inspects flags. | `pdo_codec` checks direction, widths, layout and payload. `pdo_observations` keeps delayed same-ID, same-length bytes unqualified after remap while stable traffic remains valid. | Compare the 1114 map with the diagnostic copies above. The [offline consumer](../../examples/device_evidence/README.md) demonstrates `pdoMapFromReadback → configurePdo → qualifyPdo` across a delayed sample and a synthetic retirement boundary. The S2 diagnostic copy provides no such qualification. |
| SYNC, [ProbeSync](../../examples/common/ProbeSync.cpp), `prepareSync/nextSync/advanceSync`, owner `admitSync/syncResult` | `sync`, `sync_owner`, `probe_sync_console` check fixed slots, cutoff, conflict, disarm and no rearm after recovery. | [8 December run 033](../bench/20261208-attended/runs.zip), [raw stream](../bench/20261208-attended/sync-033.zip), 180,000 local completions at nominal 10 ms and as many TPDO1 copies per node. [P4](P4.md#feedback-start-and-retirement) verifies lost-member suppression through local recovery. Independent timestamps and remote withdrawal remain open. Counts cannot date samples. |
| Paired motion and `GroupStop::request` → `member/result` | `paired_motion` and `group_stop` check refusal, lost reply, retained peer success, ordinary result exhaustion, and no replay or NMT fallback. | [161307](../bench/20261217-pair/runs.zip), `pair/console-events.jsonl`, two OBSERVED stop members after independent moves. [Camera result](../bench/20261217-pair/README.md) concerns starts. [P4](P4.md#stops-and-m16) covers occupied channels and urgent result pressure. Shared quick stop is excluded. Moving stop skew remains open. |

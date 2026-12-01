# Finite bench scenarios

The [prompt48 campaign](reports/prompt_48.md) uses the existing S2 read-only
`Soak` path with finite duration and one trial per admission. Its retained
[plan and commands](bench/20261115-p48/README.md) distinguish CAN read load,
console output, a host consumer pause and explicit read withdrawal. None is a
physical CAN cut, motor stop or persistence test.

The soak replay checker compares supplied `request.json` settings and encoded
request bytes with `SOAK_BEGIN`, including the recorded image revision. A
different duration, cadence or read set is inconsistent evidence even when its
trial number matches. Older captures that omit these optional fields retain
their narrower evidence scope; parser completeness alone never qualifies the
requested workload or physical behavior.
Every periodic/final measurement vector must have its actual firmware shape.
Settled final node/histogram/outcome measurements must also agree; reported
capture loss is failed evidence. Reconnect/keepalive intervals must be finite
and nonnegative, and waiting for a missing port consumes the existing campaign
budget. The selected wall-clock end becomes one monotonic deadline; later clock
corrections do not extend it. Existing finite capture/settlement grace remains.

The Python campaigns orchestrate the ordinary shared console described in the
[CLI contract](cli_contract.md). They use the same `Console` and checked evidence
helpers as [the runner guide](runners.md). Plans, host fake results, live console
observations and physical qualification remain separate. Prompts 47–48 own live
campaign qualification; implementing a plan does not qualify its motor behavior.

`bench_scenarios.py` lists and runs six named scenarios. `bench_motion.py` exposes
the same finite action plans with a read-only `quick` default. `bench_repeat.py`
compares only ordinary position moves with `setup write` and `setup verify`.
There is no arbitrary-command or arbitrary-scenario option on the repeat tool.
`--list` exists only on `bench_scenarios.py`; all three tools accept `--plan-only`.
Imports, help, listing, plans and host tests require no serial package or hardware.

| Scenario | Required explicit campaign inputs | Public commands and expected evidence |
| --- | --- | --- |
| `quick` (default) | None beyond live session identity when executing | One `read identity TIMEOUT_MS` after the session's initial `probe`; checked upload terminal. No motor writes. |
| `position` | `--target`, `--kind relative\|absolute`, `--rpm`, `--ramp-up-ms`, `--ramp-down-ms`, `--setup write\|verify`, `--stop-policy normal\|fast` | Two host ramp intents, one detailed native-coordinate move, one preplanned independent stop. Each native result remains separate. |
| `stop` | `--stop-policy normal\|fast` | One standalone stop. This does not demonstrate stopping a moving motor. |
| `velocity` | `--rpm`, `--duration-ms`, `--stop-policy normal\|fast` | One finite motor-RPM velocity request with its native stop. One separate cleanup stop is preplanned only if the run fails. |
| `homing` | `--method`, `--search-rpm`, `--return-rpm`, `--home-ramp-ms`, `--stop-policy normal\|fast` | One exact method-specific zero-offset home, followed by one preplanned independent stop. No implicit enable or input reassignment. |
| `settings` | `--driver-settings RPM UP_MS DOWN_MS` | One complete `driver set` candidate. Native terminal retains confirmed/changed masks and possible effects. No snapshot upload, restoration, save or durability claim. |

The session's first active upload is `probe`, on the DEC-1 accepted list. Ordinary
configuration, homing-parameter and I/O uploads remain Q20-gated; no campaign uses
them to manufacture missing prerequisites. Settings require an externally prepared
fresh native settings session and handoff guard. Its absence is a refusal with
the gate retained, never a pass. No campaign enables a drive to satisfy admission.

Position targets are exact signed 64-bit decimal integers in **native command
increments**, without a float conversion. Relative moves explicitly use the
actual-position basis. Native preparation checks its representation, documented
profile range, geometry, limits and reference; accepting a host integer does not
promise that it is a legal drive target. Absolute moves require an existing
qualified origin/reference. A relative displacement of zero is rejected as a
motion experiment. The runners do not convert encoder counts to command pulses.

Motion RPM and ramps are positive campaign choices, with RPM at most 3000 and
ramp times at most 2000 milliseconds. The complete settings candidate also
accepts zero where the existing typed CLI accepts it. These ceilings follow the
existing CLI and the retained EN86 manual PDF pages 11 and 13; EDS sections
`6081`, `6083`, `6084`, `6098`, `6099sub1`, `6099sub2`, `609A` were rechecked.
Campaign positivity is host policy, not a new vendor minimum. Velocity is positive
only; conflicting negative `60FF` claims are not resolved by this runner.
Homing methods are exactly 17, 18, 24 and 29; the creep input is RPM despite the
manual's conflicting “creep time” label. Native firmware qualification remains
required. See [motion evidence](audit/LICHUAN_MOTION_FACTS.md).

Velocity duration is explicitly 1–30000 milliseconds, a bounded campaign policy.
Its host `--timeout` must exceed that duration plus the firmware application's
10-second action budget, and may not exceed 60 seconds. Native stop deadlines are
separate supplied policies. Velocity consumes the application's externally
prepared velocity profile: position `accel`/`decel` host intent does not alter it.
The runner therefore rejects position ramp flags on a velocity plan; the supplied
fixture configuration must retain the actual velocity ramps and scale.

Every device campaign requires a supplied fixture record for live execution.
The session validates protocol/profile/model/firmware/dialect and relevant
capabilities and provenance before opening the port. Position, velocity and home
require scale facts; position and home require reference facts. Stop facts name
the exact planned `normal` or `fast` method. Home additionally requires
`io.home_inputs_permit:true` and an integer `io.method` equal to the requested
method. Sections carry their evidence references. The record is caller-supplied
provenance; neither it nor cached console capabilities prove observed firmware
identity or arm native application qualification. A missing or mismatched fact
rejects execution. Plans without a fixture remain explicit unexecuted intent.
The [runner guide](runners.md) specifies the shared fixture and artifact schema.

Examples below print plans only and create no files:

```text
python scripts/bench_scenarios.py --list
python scripts/bench_scenarios.py --plan-only
python scripts/bench_motion.py --plan-only --scenario position --target 100 --kind relative --rpm 60 --ramp-up-ms 100 --ramp-down-ms 200 --setup verify --stop-policy fast
python scripts/bench_motion.py --plan-only --scenario velocity --rpm 60 --duration-ms 1000 --stop-policy fast --timeout 15
python scripts/bench_motion.py --plan-only --scenario homing --method 17 --search-rpm 60 --return-rpm 30 --home-ramp-ms 100 --stop-policy fast
python scripts/bench_scenarios.py --plan-only --scenario settings --driver-settings 60 100 200
python scripts/bench_repeat.py --plan-only --count 3 --target 100 --rpm 60 --ramp-up-ms 100 --ramp-down-ms 200 --stop-policy fast
```

For live execution remove `--plan-only` and supply the explicit shared `--port`,
`--baud`, `--profile`, `--node`, `--can-bitrate`, `--expected-library-version`,
`--out` and, for device campaigns, `--fixture`. No serial port, CAN endpoint,
bitrate, speed, scale or calibration default is guessed. The node range belongs
to this selected CANopen profile; it is not a universal axis identity rule.
Add `--trace-raw` when the scenario needs raw owner CAN diagnostics in its ordinary
session artifact. Its explicit local enable happens before the session's first
probe; disable follows the scenario and its planned cleanup on a usable stream.
Late diagnostics remain in the bounded transcript through the fixed observation
windows before and after disable; completeness needs the trial's TX/RX pair audit. The
[runner guide](runners.md) describes timestamps, overwrite evidence and failure
cleanup; these copies establish neither exact wire timing nor physical observation.

Repeat accepts `--count 1..20` write/verify pairs (default one), at most 40 moves.
Each move uses the same explicit relative displacement and speed. Its plan
reports the exact aggregate requested displacement so the operator can assess
the complete travel before execution. Each terminal is checked/released before
the next move, and the summary retains each policy, target, speed and terminal.
One stop is planned for the entire comparison, including early failure. `verify`
means native `REUSE_STORED`: it can write differences. CAN has no working
stored-only setup policy. The comparison retains console evidence; it makes no
physical latency or unsupported setup-write-count claim.

Cleanup belongs to the selected scenario and occurs on its existing session.
It is a distinct, finite operation, attempted at most once when a motion handoff
is possible and framing/evidence remain usable. A refusal before any handoff
does not trigger a stop. A poisoned/disconnected stream sends no cleanup command,
and its missing stop evidence remains unknown. Successful cleanup cannot rewrite
a failed or uncertain primary command. Failed cleanup also makes an otherwise
successful campaign fail. There is no reconnection, automatic command replay,
implicit fault clearing or automatic profile restoration.

Exit status is 0 for a distinct `planned` result or successful requested console
work, 1 for execution/cleanup/artifact failure, and 2 for invalid input. A plan's
zero exit never means hardware qualification. Exclusive streamed JSONL and bounded
summary artifacts are owned by `bench_session`; their paths, limits and collision
rules are documented in [the runner guide](runners.md). Native status, outcome,
execution, observed completion and uncertainty are retained separately. A stop
terminal does not establish physical standstill, electrical timing or restoration.

If artifact closure fails, invalidating an independently writable report ZIP does
not depend on repairing the failed summary file. The original failure and streamed
evidence remain retained; a storage error never becomes a passing campaign.

## Prompt 62 stop-line trials (deferred)

These trials wait for the owner's optocoupler wiring and the end of the owner absence
(the [deferred table](prompts/README.md#deferred-to-owner-return)); during the absence
`io stop-input` is not sent to a drive. They are console sequences on the ordinary
paths, not a scripted route, and each needs the actual board, line pins, drive, motor,
firmware and wiring recorded first. Per drive and per function 5 and 6:

1. `io read inputs`, then `io stop-input DI 5|6 1` on the wired terminal (volatile; a
   power cycle restores the stored assignment) and `io read inputs` again.
2. `stopline status` until the pulse has run two edges, then `stopline release`;
   `read state` shows whether the input level in `2101` and the drive state changed.
3. A slow `velocity ... configured normal` run, then `stopline stop`. Record the time
   from the line change to standstill from the drive's reports (`monitor`), the final
   CiA402 state, any alarm or EMCY, and what running again needs.
4. The same during a `move relative ...`.
5. Stop the watchdog pulse (the application reports unhealthy or stalls its owner task)
   and observe the drop in `stopline status` (`trips`, `cause`) and in the drive.
6. Disconnect the line while released to prove the fail-safe polarity.

No step clears a fault, enables or restarts motion on release; the operator issues
those explicitly. The [I/O guide](io_settings.md#stop-input-prompt-62) holds the
polarity rule and the [firmware guide](firmware_examples.md#wired-stop-line-prompt-62)
the wiring.

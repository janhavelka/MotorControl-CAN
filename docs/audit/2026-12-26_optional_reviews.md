# Optional profile audit review, 26 December 2026

[Main review and verdicts](2026-12-26_finding_review.md#how-to-read-the-tables) · [Optional work](../prompts/optional/README.md)

These 424 rows check the recorded findings against the plans at [7dd59092](https://github.com/janhavelka/MotorControl-CAN/commit/7dd590923eb4dbcec178229db965bab4fa8fa60c)
and the wording corrections made in this review. A **Fixed** row closes
the instruction issue. Implementation, registration tests and hardware
remain separate. No optional family gains runtime support through this review.

- **Remove** the shared R1-F9 requirement to edit manifest discovery. New packs are discovered by glob.
- **Set aside** Maxon R1-28 and R7-16. The retained labels alone cannot establish the specific complaints.
- **Correct** MKS R2-F6 and Maxon R4-10. The MKS endpoint check depends on attribution. An energized EPOS4 state does not establish what is held after the ramp.
- **Keep open** the shared family-label migration, per-binding stop opt-in, JSONL identity and the wider RPDO transmission contract. Narrowed rows identify additional limits.

| Source | Rows | Confirmed | Open | Narrowed | Fixed | Incorrect | Unsupported | Decision |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Shared contract | 49 | 0 | 4 | 7 | 33 | 1 | 0 | 4 |
| Lichuan C extensions | 51 | 0 | 0 | 3 | 46 | 0 | 0 | 2 |
| Lichuan DS2-C | 46 | 0 | 0 | 5 | 40 | 0 | 0 | 1 |
| Maxon EPOS4 | 108 | 0 | 0 | 10 | 96 | 0 | 2 | 0 |
| MKS SERVO42D and 57D | 68 | 0 | 0 | 5 | 59 | 0 | 0 | 4 |
| MOONS’ CANopen | 49 | 0 | 0 | 9 | 38 | 0 | 0 | 2 |
| Nanotec CANopen | 53 | 0 | 0 | 3 | 50 | 0 | 0 | 0 |

Each section links to its source disposition and the current plan directory.
R denotes the round. F denotes its original finding. In the shared section
later rounds use their original item or theme numbers. The six Maxon
amendment summaries are folded into their respective findings. References
such as 02 or 04 name stages in the linked plan. Named decisions and source
pages stay with their original audit.

## Shared contract

[Source findings](../prompts/optional/canopen_shared/audit_application.md) · [Plan](../prompts/optional/canopen_shared/README.md)

### Shared contract round 1

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R1-F1 | Narrowed | Shared owner implies SDO for all families | 02 lines 210–219 and 360–369 separate native protocols and same-domain CANopen analysis. Sharing a controller requires evidence. |
| R1-F2 | Open | Family labels and endpoint values disagree | 02 lines 38–57 specify migration. `Discovery.h` still has an implicit zero LICHUAN_C. Never cast that directly to a nonzero endpoint label. |
| R1-F3 | Fixed | A profile label alone grants operations | 02 lines 60–81 require consumed evidence, invalidators and wrong-server tests. This is a registration rule. |
| R1-F4 | Narrowed | No route-specific reuse policy | `CanBusOwner::setSdoReuse` already exists. 02 S10 still requires a reviewed default or NONE for each additional family. |
| R1-F5 | Open | Lichuan emergency word on other bindings | 02 S3 specifies opt-in and negative owner tests. The present `validBestEffortStop` shape supports Lichuan only. Recheck before adding a binding. |
| R1-F6 | Fixed | New header precedes operation checker support | 01 S7 assigns disjoint ledger and checker changes with the first header. |
| R1-F7 | Fixed | Shared work lacks a handoff | README lines 23–39 require claim, tested commit and explicit consumption of the artifact. |
| R1-F8 | Open | Fixed JSONL family string | 02 S6 specifies targetless, targeted and retained identities. Implement and migrate consumers before reporting another family. |
| R1-F9 | Incorrect | Every pack needs explicit discovery registration | 01 line 62 and `check_promptset.py::reference_manifests` distinguish glob discovery from individually required packs. |
| R1-F10 | Fixed | One stop word assumed for every mode | 01's Lichuan row and `Actions.h::StopKind` separate mode and predecessor from best effort. |
| R1-F11 | Fixed | Full registration checks required at every step | 02 registration acceptance distinguishes first registration and major changes from routine focused checks. |

### Shared contract round 2

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R2-1 | Fixed | Local SYNC admission ignores peer effects | 02 S13 requires the declared population, live maps and side-effect checks across the interface. |
| R2-2 | Open | RPDO data path lacks lifecycle controls | 02 S14 still needs bound leases, SYNC coordination and stale-target retirement beyond `admitRpdo`. |
| R2-3 | Fixed | New family allowed before its stop review | 02 S3 requires default denial in the same change as S2, including timeout and rebind tests. |
| R2-4 | Fixed | Delayed package registration | 01 S7 and 02 line 220 require installation and header compilation with the first public header. |
| R2-5 | Fixed | Circular first-contact evidence | 02 first-contact questions separate production prerequisites from explicitly isolated experiments. |
| R2-6 | Fixed | No check before preliminary writes | 02 line 112 applies preflight to the first changing step, including partial setup. |
| R2-7 | Fixed | Inner steps extend the operation | 02 line 120 bounds each step by the deadline captured at preparation. |
| R2-8 | Fixed | Manual arrows treated as scripts | 02 line 165 requires source-state and intent before TX, including the already-reached case. |
| R2-9 | Decision | Status of general CANopen references | 02 CANopen rules use the principles pack as secondary evidence. A family still needs its own documentation. |

### Shared contract round 3

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R3-1 | Narrowed | Stop exemption bypasses other checks | Archived 57 line 113 removes only the identity refusal. Route, generation and state requirements stay. |
| R3-2 | Fixed | Ambiguous identity outcome precedence | Archived 57 lines 120–124 distinguish declared-model matches from unmatched or contradicted outcomes. |
| R3-3 | Fixed | Timed run loses its stop at expiry | 02 lines 129–139 reserve stop time and retain a separate urgent operation and outstanding obligation. |
| R3-4 | Fixed | Known frame shape implies known predecessor | 02 S3 requires a review across reachable states before opt-in. The frame proves no state. |
| R3-5 | Fixed | Broadcast NMT escapes admission | 02 S13 covers every node-zero NMT command and blocks unreviewed effects at the owner. |
| R3-6 | Fixed | Registration without identity could expose writes | 02 registration acceptance requires unavailable identity-dependent paths and negative tests until supported. |

### Shared contract round 4

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R4-1 | Fixed | Lost start leaves the stop route unresolved | 02 lines 140–145 require a usable unresolved-route path or a declared independent stop. |
| R4-2 | Fixed | Quick stop could silently clear HALT | 02 state transitions require preserving HALT absent applicable precedence evidence. |
| R4-3 | Decision | Stopped node cannot supply ordinary identity | Archived 57 line 128 scopes the targeted Pre-operational exception by fresh state and identity outcome. |
| R4-4 | Fixed | Heartbeat budget ignores TX queuing | README S11 includes loaded TX delay and a recheck at 1016 handoff. |
| R4-5 | Fixed | Extension model inherits the family stop | 02 lines 296–302 allow an explicit per-binding refusal overriding the profile default before traffic. |
| R4-6 | Decision | Halt bit unknown | 02 lines 172–176 define the default and require an uncertainty record. Any exception needs the family's evidence. |
| R4-7 | Fixed | Homing outside timed interruption rules | 02 line 160 includes homing with a caller-provided latest interruption time. |
| R4-8 | Fixed | Missing field treated as mismatch | Archived 57 lines 95–97 keep an unread, aborted or wrong-width reference undecided. |
| R4-9 | Fixed | Resolved route alone makes stop usable | 02 lines 145–148 also require a path for stale, missing or alarmed state. |
| R4-10 | Fixed | Old controlword proves HALT cleared | 02 lines 178–182 disqualify an older clear after a later possibly sent set word. |
| R4-11 | Fixed | NMT validated only when queued | 02 S13 also checks at handoff after binding, operation or evidence changes. |
| R4-12 | Fixed | Independent stop lacks dispatch deadline | 02 lines 148–152 name the deadline, missed dispatch and unconfirmed effects. ACK alone cannot retire the obligation. |
| R4-13 | Fixed | Removing the override restores the word immediately | 02 lines 300–302 require reconciliation and readback before the new binding's first traffic. |
| R4-14 | Decision | Unstated writer assumptions | 02 lines 103–110 declare ownership and invalidate dependent evidence for exceptions or foreign activity. |
| R4-15 | Narrowed | Only sent history can establish HALT | 02 line 181 also permits documented fresh readback after the last possible write under the ownership premise. |
| R4-16 | Fixed | Premature targeted NMT | 02 lines 320–322 require owner-level denial until the family's NMT stage. |
| R4-17 | Fixed | Ownership exception silently bypasses S13 | 02 lines 323–325 withdraw touched evidence and refuse dependent approvals. |
| R4-18 | Narrowed | Every run needs a declared independent stop | 02 lines 155–159 allow reviewed paths covering both unresolved and resolved routes. |
| R4-19 | Fixed | Expired fallback still permits a start | 02 lines 151–155 refuse that write and require overdue service to report uncertainty. |
| R4-20 | Fixed | Rebinding blocked for timed runs only | 02 lines 154–155 cover outstanding stop obligations from any operation on the node. |

### Shared contract round 5

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R5-1 | Narrowed | Common axis and package work wholly pending | README S4 and S5 record prompts 64 and 65. Lichuan-specific consumers still need migration for another family. |
| R5-2 | Narrowed | Single-frame RPDO admission completes S14 | README S14 and 02 line 348 build on `CanBusOwner::admitRpdo`. Lease, timing and retirement remain wider work. |
| R5-3 | Fixed | Conflicting stage report paths | 02 lines 25 and 235 use the set name for report and progress files. |

## Lichuan C extensions

[Source findings](../prompts/optional/lichuan_c_extensions/audit_application.md) · [Plan](../prompts/optional/lichuan_c_extensions/README.md)

### Lichuan C extensions round 1

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R1-F1 | Fixed | Firmware differences blocked admission | 03b §1 and 04b §1 require same-model behavioral evidence and report firmware differences separately. |
| R1-F2 | Narrowed | A unique identity match proved the installed model | 01 §§6–7 limit confirmation to supplied records and 03a §5 requires independent deployment evidence for future filter writes because three EDS files share defaults. |
| R1-F3 | Fixed | First contact depended on prior qualification | 07a Evidence paths separates available routes from assigned isolated experiments and retains observations for 07b. |
| R1-F4 | Fixed | One model could expose unreviewed peers to SYNC | 03a §6 covers the entire interface and 06 §6 limits mixed-model testing to synthetic configurations. |
| R1-F5 | Decision | CL2 identity assumed documented 1018 support | 04a §§1–2 and 07a K2 make this undocumented upload optional, single-use and disabled by default. |
| R1-F6 | Fixed | Zero traffic was expected even for successful reads | 03a Acceptance permits reviewed upload requests and requires zero downloads to restricted objects. |
| R1-F7 | Fixed | All CL2 variants could home on an index pulse | 04b §6 and 07a K7 withhold index methods on CL2-57C/86C and require a wired Z record on ABZ variants. |
| R1-F8 | Fixed | Saving could leave restart routing uncertain | 03b and 04b §11 retain X18 after success or lost acknowledgement and require fresh route acquisition after restart. |
| R1-F9 | Fixed | Completion could use stale or mismatched observations | 03b §1 binds repeated observations to model, operation, trigger and generations with polling approval, while 04a §4 brackets CL2 status. |
| R1-F10 | Fixed | An old identity result could authorize a later write | 01 §5 requires live outcome and session checks at each changing step and before handoff. |
| R1-F11 | Fixed | Documented 57C names needed runtime selectors | 02 §§5 and 8 allow documentary designations without runtime mapping or write admission. |
| R1-F12 | Fixed | The plans lacked complete operation and evidence dispositions | 02 §§7–9 define X15–X18 and a disposition for every model and operation, including gated release and mode select. |

### Lichuan C extensions round 2

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R2-F1 | Fixed | An identity change could withdraw an otherwise valid stop | 01 §5 and both operation plans §1 preserve reviewed stops subject to independent route, generation and state checks. |
| R2-F2 | Fixed | A timeout could inherit the legacy best-effort word | 03b §3 and 04b §3 reject that path for the new models and require an explicit owner override before traffic. |
| R2-F3 | Fixed | A missing or empty reference could authorize a change | 01 §§6–7 define minimum fields and require a declared-model match for changing requests except reviewed stops. |
| R2-F4 | Fixed | Broadcast NMT and individual SYNC escaped per-model refusals | 03a §6 rejects node-zero NMT, scheduled and single SYNC on affected interfaces until the full S13 guard takes over. |
| R2-F5 | Narrowed | Other callers could still use legacy SDO markers | 01 §5 and 03a §2 check bindings and example routes, leaving unrelated raw callers outside this plan. |
| R2-F6 | Fixed | An acknowledgement-only end could lose the stop obligation | 03b §§1 and 5 and 04b §5 retain the stop time and require an independent stop for unresolved routes. |
| R2-F7 | Fixed | A later mode read could misclassify CL2 status bit 10 | 04a §4 brackets 6041 with matching 6061 reads and records the external-writer limitation. |
| R2-F8 | Fixed | First-contact changes lacked a usable identity record and starting state | 06 §2 loads static records and 07a T5/K5 require fresh preconditions and stop readiness before preparing an actual stop later. |
| R2-F9 | Fixed | Electrical conflicts could be resolved by guessing before power-up | 07a Before first power requires a reviewed fixture record covering markings, supply, connections, outputs and brakes. |

### Lichuan C extensions round 3

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R3-F1 | Fixed | Direct owner calls could bypass best-effort refusal | 03a §2 and 04a §3 require the owner override before even the first upload and retain it across rebinding. |
| R3-F2 | Fixed | Pending SYNC or broadcast NMT could survive a declaration change | 03a §6 serializes changes with owner service and blocks them until cancellation or a terminal, preserving possible prior transmission. |
| R3-F3 | Fixed | A listed stop word was insufficient after losing the start reply | 03b §5 and 04b §5 require an independent stop path, while later §3 wording separates uncertain halt from an unavailable route. |
| R3-F4 | Fixed | Preparing the stop before enable assumed predecessor 15 | 07a T5/K5 check readiness first and require acknowledgement plus fresh state before preparing the stop. |
| R3-F5 | Narrowed | Position clear required stronger stationary evidence | 03b and 04b §8 require qualified reports, prior-motion checks and per-write revalidation, with independent shaft observation for physical claims. |
| R3-F6 | Fixed | CL2 homing lacked method and interruption limits | 04b §6 requires X11 per method and adopts 03b §6 timing, freshness and independent stop rules. |
| R3-F7 | Fixed | The drive current range alone could admit an excessive motor setting | 04b §10 requires both the model range and a positive X14 peak-current limit for the attached motor. |
| R3-F8 | Fixed | A policy change could leave the reuse attestation current | 01 §5 retires unsent work on policy change and 03a §2 refuses a non-NONE policy in the example. |
| R3-F9 | Fixed | CL2 depended on TL-C stages running first | 04a and 04b introductions assign common rules and tests to whichever paired stage lands first. |
| R3-F10 | Fixed | Characterization could count as qualification without pass limits | 07b physical §§3–4 require advance fixture-specific criteria and independent evidence for physical claims. |

### Lichuan C extensions round 4

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R4-F1 | Fixed | The best-effort override could arrive after read traffic | 03a §2 and 04a §3 make the override and its direct owner refusal test prerequisites of the first traffic. |
| R4-F2 | Fixed | Homing had no enforceable stop budget or transfer cutoff | 03b §6 and 04b §6 require a latest interruption time, a separate stop budget and bounded observation age. |
| R4-F3 | Fixed | Equal target and feedback integers could imply a common coordinate | 03b and 04b §2 require a fixture record establishing basis, scale and origin before attended enable. |
| R4-F4 | Fixed | Alarm clearance had no source-state criteria | 03b §7 limits TL-C bit 7 to an FF05 report while 04b §7 keeps CL2 clears under X13 pending fault evidence. |
| R4-F5 | Decision | Bootstrap reads and NMT eligibility were unclear | The execution contract’s Routes by outcome table allows bootstrap reads but withholds targeted NMT without a reviewed Stopped report. |
| R4-F6 | Fixed | Shared implementation ownership omitted several CL2-first cases | 03b and 04b introductions include retained motion, current limits and release decisions in the first stage’s shared responsibilities. |

### Lichuan C extensions round 5

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R5-F1 | Fixed | A declared stop could wait indefinitely | 03b §§5–6 and 04b §§5–6 require a fallback deadline that an unconfirmed urgent-stop acknowledgement cannot retire. |
| R5-F2 | Fixed | TLO controller position could substitute for shaft position | 03b §2 requires independent actual-position evidence for TLO and for TLC or CL2 unless their basis record establishes encoder feedback. |
| R5-F3 | Fixed | An earlier targeted NMT could cross a model change | 03a §6 blocks the affected node’s declaration or rebind while its request is pending and leaves unrelated nodes alone. |
| R5-F4 | Fixed | A configured assignment could substitute for a wired switch | 03b §6 compares the fixture record with function, polarity and 2101 observations before setup, while 04b §6 applies CL2’s own inputs. |
| R5-F5 | Fixed | Returning to a legacy model could leave the wrong owner settings | 06 §2 requires idle, resolved state and restores and reads back both legacy reuse and stop settings before work resumes. |
| R5-F6 | Fixed | Dependencies landing between stages could leave stale operation cells | 02 §9 now recognizes prompt 57 as delivered and requires updated dispositions when dependencies arrive, with tests assigned to their stages. |
| R5-F7 | Fixed | An identity match could authorize TL-C-only reads on CL2 | The execution contract’s Routes by outcome applies model eligibility first and 04a §1 excludes TL-C bitrate and error-history reads. |

### Lichuan C extensions round 6

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R6-F1 | Fixed | Releasing a result could erase a pending stop before redeclaration | 03b §5 retains the obligation independently and 06 §2 refuses a model change while the stop is owed. |
| R6-F2 | Fixed | An expired fallback deadline could permit a late start | 03b §5 refuses an elapsed start and requires immediate fallback plus missed-deadline reporting after late service. |
| R6-F3 | Fixed | S13 integration could remove declaration checks too soon | 03a §6 keeps the declaration check until a tested atomic update revokes earlier approvals for a same-channel model change. |
| R6-F4 | Fixed | Status alone could determine halt state at dispatch | 03b and 04b §3 use transmitted-word history and account for external writers, with the effect of 010B still unqualified. |
| R6-F5 | Fixed | A lost position trigger reply left interruption policy unspecified | 03b §4 and 04b §4 require an explicit interruption choice, with a timed stop path or an acknowledged onboard-completion assumption and no replay. |
| R6-F6 | Fixed | CL2 homing could begin with an unresolved 6098 write policy | 04a §11 permits only listed positive byte values and 04b §6 checks every proposed write before setup. |
| R6-F7 | Fixed | Changing first-contact questions could precede the record loader | 07a Evidence paths requires 06 §2 for ordinary changing work while preserving earlier read-only acquisition and separately assigned experiments. |

## Lichuan DS2-C

[Source findings](../prompts/optional/lichuan_ds2_canopen/audit_application.md) · [Plan](../prompts/optional/lichuan_ds2_canopen/README.md)

### Lichuan DS2-C round 1

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R1-F1 | Fixed | Best-effort stops inherited an unreviewed word at registration | 02b §3 requires S3 denial before the first binding, including timeout and rebind cases, with any opt-in deferred to 04 §7. |
| R1-F2 | Fixed | An override allowed writes to a contradicted drive | The execution contract identity table and 03 §2 remove caller overrides and retain only explicitly requested stops subject to 04’s own checks. |
| R1-F3 | Narrowed | The 607F width conflict blocked torque throughout the family | 02 §4 and 06b §4 withhold DS2 and MINI writes but permit four bytes after ISL ledger confirmation using ISL60 p16 and ISL80 p15. |
| R1-F4 | Fixed | A successful IBL 2406h read could authorize a write | 02 §4 and 06b §4 withhold the write pending scoped meaning and effect evidence beyond IBL60 p13 and an upload. |
| R1-F5 | Fixed | Enable and settings lacked common source-state rules | 04 §§1–3 define the first permitted word and already-enabled result by dialect, while 08 §1 requires a fresh released state even at rest. |
| R1-F6 | Fixed | A terminal or stop could leave an automatic rearm | 05 §6 retires rearm on stop, cancellation, expiry or uncertainty and supersedes the proposed later repair word with 04 §10’s predecessor check. |
| R1-F7 | Fixed | The upper unsigned endpoint could become negative | 05 §4 and 06 §2 limit undeclared targets to 0 through 2147483647 on the exact quantized value before narrowing. |
| R1-F8 | Fixed | Repeated reads could precede polling approval | 03 §8 separates named reads from DS-DEC-1 polling and S10 markers, leaving 05 completion unobserved and 07 homing refused without approval. |
| R1-F9 | Fixed | Setup delay could consume the stop budget | 06 §5 and 06b §6 now count duration from preparation, reserve the stop budget and cap every run transfer at stop due. |
| R1-F10 | Fixed | New headers could precede packaging and coverage checks | 02 §§7–9 require install rules, package entries, C++11 and C++17 consumers and disjoint, complete operation checks with the first headers. |
| R1-F11 | Fixed | Identity reads assumed serial support and unique products | 03 §1 and Acceptance require announced and sourced subindices and separate synthetic matches from the ambiguous manual and EDS pairs. |
| R1-F12 | Fixed | First contact assumed routes before prerequisites | 12a’s opening and Q2a/Q2b separate 03 and 09 snapshots and require a public route, applicable evidence or a separately reviewed experiment. |
| R1-F13 | Fixed | An assumed ramp unit could validate itself | 12a Q6 excludes production discovery through 05 §3’s declaration and requires an independent source or reviewed bounded experiment. |
| R1-F14 | Fixed | A host stop or the clamp under test could bound motion | 12a Q8a, Q8b and Q10 require independent mode-specific bounds without timely host service and exclude unadmitted torque models. |
| R1-F15 | Fixed | Supply and brake assumptions crossed models | 12a §1 requires model-specific sign-off addressing the IBL60 voltage conflict and brake versus braking-resistor terminals before power. |
| R1-F16 | Fixed | Another family could still issue SYNC or broadcasts | 09 §7 and 11 §2 defer sharing until S13 covers both producers and node-zero NMT, including already armed schedules. |

### Lichuan DS2-C round 2

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R2-F1 | Decision | An ambiguous sibling match should block admission | The execution contract keeps prompt 57’s declared-model policy and 03 §4 and Acceptance test sibling servers, raw words and declared dialects. |
| R2-F2 | Fixed | An enabled report could substitute for a known trigger edge | 04 §10, 05 §5 and 07 §3 require an acknowledged 000F in continuous current history followed by fresh enabled evidence. |
| R2-F3 | Fixed | The position stop arrow was generalized to every mode | 04 §§5–7 distinguish DS2C p11 from DS-DEC-2 predecessor decisions and the separate DS-DEC-3 review, with reactions still undocumented. |
| R2-F4 | Fixed | Starting duration at the enable word could defer stopping | 06 §5 and 06b §6 charge queue delay to duration, prevent enable at stop due and give the application’s urgent stop its own deadline. |
| R2-F5 | Fixed | Targeted NMT lacked identity and state gates | 09 §5 applies the execution contract command table, including the later Stopped bootstrap exception, and excludes NMT Stop from the motion-stop exemption. |
| R2-F6 | Fixed | S13 enforcement could arrive after a DS2 binding | 02b §3 denies SYNC and node-zero NMT from registration, revoking armed schedules on DS2-only and mixed interfaces. |
| R2-F7 | Fixed | The probe could precede a read-effect review | 02b §4 and 11 §5 require a dated single-upload review of 1000h before probe or scan, independent of polling and correlation markers. |
| R2-F8 | Fixed | Earlier motion questions lacked independent bounds | 12a §4 and 12 Physical qualification §§3 and 7 extend the rule to all motion and regression runs, including competing 6081 units. |

### Lichuan DS2-C round 3

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R3-F1 | Fixed | A stop row alone could admit a run even after a lost reply | 06 §5 and 06b §6 require an available stop path on an unresolved route before the first changing transfer. |
| R3-F2 | Fixed | A Stopped node could be stranded by the SDO prerequisite | 09 §5 permits targeted Enter Pre-operational on fresh Stopped heartbeat with no pending work unless identity contradicts the declaration. |
| R3-F3 | Fixed | Homing could destroy its own trigger predecessor | 07 §3 puts mode selection and enable outside HomeContext and requires their current mode-6 evidence before any homing writes. |
| R3-F4 | Narrowed | Unknown halt state should refuse every stop | 04 §§1 and 6 supersede that refusal with 010B for an otherwise admitted unknown-halt row, recording uncertainty without claiming drive response. |
| R3-F5 | Narrowed | RW flags made the default SDO identifiers configurable | 09 §9 treats a nonmatching 1200h as contradictory under DS2C p24 and the principles pack §2, while 11 §2 retains isolated identifier checks. |
| R3-F6 | Fixed | Address-only discovery could select a model or read 1018h | 11 §5 limits an undeclared address to the reviewed probe and reserves identity reads and outcomes for declared models. |
| R3-F7 | Fixed | One absolute position rule covered incompatible motion modes | 12a §4 and 12 Physical qualification §3 separate verified relative moves and the velocity, torque and homing bounds. |

### Lichuan DS2-C round 4

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R4-F1 | Fixed | A possibly sent halt-setting stop could leave halt classified clear | 04 §1 and Acceptance include S3 attempts in history and invalidate clear after any possibly sent bit-8-set word. |
| R4-F2 | Fixed | A resolved route could lack a stop with stale state | 04 §1 and 06 §5 require independent cover until DS-DEC-3 admits an every-state 010B for missing, stale or alarmed reports. |
| R4-F3 | Fixed | An unexpected intermediate report could still lead to enable | 04 §3, 06 §1 and 06b §2 gate each next word on acknowledgement and fresh matching state, mode and alarm evidence. |
| R4-F4 | Fixed | Queued NMT commands could outlive their admission facts | 09 §5 rechecks identity, work and freshness at controller handoff and 02b §3 retires unsent broadcasts on DS2 attachment. |
| R4-F5 | Fixed | A stale isolated capture could permit unsafe shared verification | 11 §2 requires continuous session and configuration evidence or a reviewed quiet attachment procedure before any shared frame, otherwise nodes stay isolated. |
| R4-F6 | Fixed | An index or switch under test could serve as a travel bound | 07 §6 and 12a §4 require independent protection even if the signal never appears or the drive ignores it. |
| R4-F7 | Fixed | Restore records keyed only by node and profile could cross bindings | 10 §9 adds interface, model, encoder suffix and generations, with explicit fresh revalidation across restart or rebind and firmware differences reported. |

### Lichuan DS2-C round 5

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R5-F1 | Narrowed | Every timed run should always require an independent stop | 06 §5 requires a fallback deadline and invocation on missed or unconfirmed stops when declared, allowing omission only after DS-DEC-3 acceptance and binding opt-in. |
| R5-F2 | Fixed | Targeted NMT could bypass the console before stage 09 | 02b §3 requires owner denial for all five commands until 09 §5 lands each row, with ordinary rows also dependent on 04. |
| R5-F3 | Fixed | External writers could leave earlier host evidence trusted | 04 §§1 and 10 disqualify control history, 09 §2 leaves maps raw and 10 §9 refuses ordinary restore under a relevant declared writer. |
| R5-F4 | Fixed | Queued changing steps could survive an identity contradiction | The execution contract identity section and 05 §6 retire unsent changes through handoff, preserve eligible stops and retain uncertainty for possibly sent steps. |
| R5-F5 | Fixed | Partial enable and missing history lacked stop dispositions | 04 §§1 and 6 cover acknowledged 0006 and 0007, uncertain words and no history by explicit rows or refusals with separate stop coverage. |
| R5-F6 | Narrowed | A settings write invalidated its own restore record | 10 §9 compares generations left by the operation and separates record from factory restore. This review restores the provisional naming note. The existing reapply helpers are application code. |
| R5-F7 | Fixed | Torque setup omitted prior values and partial-write records | 06b §5 reads 6072, 6087 and the scoped limit before mode selection and records uncertain settings while excluding targets and start words. |
| R5-F8 | Fixed | Signed declarations still admitted the lower wire endpoint | 05 §4 and 06 §2 constrain declared ranges to −2147483647 through 2147483647 and test quantization across the excluded lower edge. |

## Maxon EPOS4

[Source findings](../prompts/optional/maxon_epos4_canopen/audit_application.md) · [Plan](../prompts/optional/maxon_epos4_canopen/README.md)

### Maxon EPOS4 round 1

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R1-01 | Fixed | Profile numbers and lookup rules were ambiguous | 02b items 2–3 require explicit nonzero values, one inventory lookup and Lichuan caller migration. |
| R1-02 | Fixed | Best-effort stops inherited a foreign shape | 02b item 4 denies transmission until 04 item 6 records a per-state review and binding opt-in. |
| R1-03 | Fixed | Registration left network transmissions available | 02b item 5 requires zero SYNC, targeted NMT and broadcast NMT transmissions until stage 09. |
| R1-04 | Fixed | EPOS4 could inherit the Lichuan marker default | 02b item 6 selects SDO reuse `NONE` through the profile lookup and tests late replies. |
| R1-05 | Fixed | Fault recovery depended on unavailable NMT work | 04 item 8 explicitly waits for 09 item 6’s Reset Communication admission. |
| R1-06 | Fixed | Controlwords lacked source-state and intent checks | 04 item 1a specifies the transition table, fresh reports and treatment of unknown halt state. |
| R1-07 | Fixed | Identity conflated software version and model applicability | 03 items 2–3 separate identity outcomes, ambiguous hardware matches and per-operation firmware gates. |
| R1-08 | Fixed | Finite velocity lacked a reserved stop budget | 06 item 3 starts duration at preparation and reserves an independent urgent stop. |
| R1-09 | Fixed | Homing had no bounded host interruption | 07 item 3 requires a latest interruption time and applies the timed-run stop budget. |
| R1-10 | Fixed | Cyclic operation presumed SYNC approval | 09 item 7 gates DLC 0 on S13 and 09b item 3 requires the setpoint transport. |
| R1-11 | Fixed | A cyclic stop could race queued setpoints | 09b item 5 revokes the lease, retires queued values and prioritizes an urgent SDO stop. |
| R1-12 | Fixed | Initial tests assumed mixed-family bus compatibility | 02b item 11 separates interfaces and defers shared-bus operation to the analysis in 11 item 4. |
| R1-13 | Fixed | Package ownership was unclear | 02 item 7 and 02b item 12 assign core headers to the exact archive and owner integration to the bus package. |
| R1-14 | Fixed | External writers invalidated the owner assumption | 04 item 3a covers gateway writes, external RxPDO producers and wired commands with explicit ownership exceptions. |
| R1-15 | Fixed | Drive heartbeat settings presumed a host producer | 09 item 9 requires an operating S11 producer and checks it again at handoff. |
| R1-16 | Fixed | NMT lacked per-command effects and revocation | 09 item 6 specifies affected bindings, bootstrap, admission and renewed checks at handoff. |
| R1-17 | Fixed | RTR-only transmission type lacked an owner service | 09 item 2 decodes type 253 on readback and blocks configuration until the service exists. |
| R1-18 | Fixed | Console dispatch assumed neutral family reads | 02b item 9 keeps API probing separate, preserves admission identity in JSONL and blocks dispatch pending S4. |
| R1-19 | Fixed | Multiple plans could claim the same shared change | README lines 119–126 require checking existing claims and recording ownership before editing. |
| R1-20 | Fixed | Type codes lacked provenance while the EDS was missing | 02 item 2 requires individual specification pages and EP-G02 for every added type. |
| R1-21 | Fixed | Registration acceptance lacked negative checks | 02b Acceptance requires no changing traffic without applicable identity and tests foreign profiles in both directions. |
| R1-22 | Fixed | An operation could start before all writes and deadlines were checked | Execution contract lines 156–163 require preflight and one absolute deadline, including cumulative-delay tests. |
| R1-23 | Fixed | First contact could be mistaken for production qualification | 12A lines 15–21 assign restoration and evidence paths and leave gate closure to the owning review. |
| R1-24 | Fixed | Dependencies differed between the index and stages | README stage table now records the early limit predicate, NMT dependency and separate network and cyclic work. |
| R1-25 | Fixed | A raw-domain interface could admit unsafe address changes | Execution contract lines 120–123 withholds 2000 and 2001 writes on shared interfaces pending profile-aware checks. |
| R1-26 | Fixed | The shared contract started too late | README lines 119–120 apply both shared prerequisites and the integration contract from 01. |
| R1-27 | Fixed | Handoff and report names conflicted | Execution contract lines 45–47 and 207–215 use the full set name and a local progress file. |
| R1-28 | Unsupported | The original execution-contract objection is unspecified | The disposition names only the execution contract, whose Hardware and Handoff sections now define fixture and reporting duties. No unique original defect can be assigned. |
| R1-29 | Fixed | The reference review omitted shared dependencies | Reference review sections 15–16 identify S11–S14 and limit S12 to guarding. |
| R1-30 | Fixed | A new profile appeared to require package export edits | 02b item 12 explicitly preserves `library.json` and `EXPORTS` while adding install and package tests. |

### Maxon EPOS4 round 2

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R2-01 | Fixed | The profile treated a firmware mismatch as a universal refusal | 03 item 3 supplies individual minimum versions and records other releases as unqualified. |
| R2-02 | Fixed | A shared product word could establish the exact model | 03 item 2 keeps multiple 0x6150 matches unconfirmed and carries the declared row. |
| R2-03 | Narrowed | Cyclic modes should always send 0x000B | 04 item 1a retains 0x010B for set or unknown halt. EP-D30 records blank bit 8 cells and 12A Q10 still needs a reaction measurement. |
| R2-04 | Fixed | Reset and NMT actions could bypass binding checks | 09 item 6 applies per-command checks to targeted and broadcast commands, including recovery from 04 item 8. |
| R2-05 | Fixed | A one-shot RPDO admission sufficed for cyclic control | 09b items 3 and 5 require S14 streaming and lease retirement beyond the existing single-frame admission. |
| R2-06 | Fixed | Host loss was inferred from configuration alone | 09 item 9 distinguishes a configured consumer, a transmitting producer and measured EP-G05 reaction. |
| R2-07 | Fixed | New family registration left owner defaults unchecked | 02b items 3–6 bundle profile lookup with stop, reuse and network denial tests. |
| R2-08 | Fixed | Save lacked exclusive admission and PDO history | 10 item 5 reserves the binding, preserves stops and guards against persisting unintended map changes. |
| R2-09 | Fixed | Three run types used inconsistent stop timing | 06 item 3, 07 item 3 and 09b item 5 share preparation-time accounting and independent stop budgets. |
| R2-10 | Fixed | A new setpoint could follow an unresolved predecessor | 05 item 6 requires acknowledged 0x000F, then fresh bit 12 clear and no earlier active or unresolved move. |
| R2-11 | Fixed | Other command paths could silently invalidate motion evidence | 04 item 3a names external control and requires a single-master declaration when applicable. |
| R2-12 | Fixed | A move depended on the later homing implementation | 07 item 7a defines a pure admission check after 03 that 05 and 06 can consume independently. |
| R2-13 | Narrowed | The identifier plan needed a separate family name | 11 item 4 extends `adapters/owner/IdentifierPlan.h` and the existing owner scan instead of introducing a duplicate. |
| R2-14 | Fixed | The node table and console still use Lichuan types | 11 items 1 and 7 assign generalization and explicitly block neutral console routing until its prerequisite exists. |
| R2-15 | Fixed | Configuration quiescence lacked a declared policy | 08 item 3 makes the guard binding-specific, enabled by default and visible when changed. |
| R2-16 | Fixed | Hardware questions lacked a way to gather admissible evidence | 12A requires a supported public path or reviewed experiment and records unavailable cases as NOT RUN. |
| R2-17 | Fixed | Packaging overlooked the optional bus layout | 11 item 3 assigns profile and session additions to `packaging/bus` with `test/bus_package.py`. |
| R2-18 | Fixed | Setup referred to a nonexistent enum value | 05 item 6 and 06 use `WRITE_ALL` and `REUSE_STORED`, matching the two existing setup choices. |
| R2-19 | Fixed | The dependency list omitted delivered shared work | README lines 117–145 record the landed session, packaging, mixed protocol and one-shot RPDO work separately from future changes. |

### Maxon EPOS4 round 3

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R3-01 | Narrowed | An earlier release should fail identity entirely | 03 item 3 gates each dependent operation and keeps other releases visible as unqualified. |
| R3-02 | Fixed | The release table omitted object-level version changes | 03 item 3 and 08 item 5 separate documented gates and inferred mappings for protection and encoder settings. |
| R3-03 | Fixed | Program-stopped identity could appear as an ordinary mismatch | 03 item 2 identifies the bootloader separately and prohibits a program-control write to leave it. |
| R3-04 | Fixed | Composed product and revision words were treated as literal evidence | 03 item 2 compares individual fields, including both application fields. Reference review section 16 labels the earlier words derived. |
| R3-05 | Narrowed | Compact switch and termination rules applied to the Module | 02b item 2 and 10 item 1 distinguish Compact switches from Module pins. A Module-specific termination requirement remains unsupported. |
| R3-06 | Fixed | The CANopen ledger could include EtherCAT-only objects | 01 item 5 marks those objects `excluded_fieldbus` and README lists the excluded ranges. |
| R3-07 | Fixed | Homing capability lacked a method-specific check | 03 item 3 and 07 item 1 combine method support with the current-threshold and virtual-index firmware gates. |
| R3-08 | Fixed | LSS lacked a release-history citation | 03 item 3 and 10 item 4 cite EPRN p. 5 for 0x0160 while keeping transport admission separate. |
| R3-09 | Fixed | Only the recorder required segmented upload | 03 item 1 and EP-D33 identify the five-byte name and wider values that exceed expedited capacity. |

### Maxon EPOS4 round 4

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R4-01 | Fixed | Fault reset could be issued outside Fault | 04 items 1a and 7 restrict the bit-7 edge to a decoded Fault report. |
| R4-02 | Fixed | Completed transitions were treated as measured standstill | 04 item 2 retains all three 30E0 values and flags premature brake engagement under timeout or disabled detection. |
| R4-03 | Fixed | Enable could resume from Quick stop active without review | 04 item 3 withholds transition 16 pending evidence on retained targets in 12A Q7. |
| R4-04 | Fixed | All faults appeared recoverable with the same reset | 04 item 7a maps 603F codes to their documented recovery classes and prerequisites. |
| R4-05 | Fixed | A GPIO brake appeared synchronized to release | 04 item 4 identifies function 0 as host-operated and excludes 60FE writes from release. |
| R4-06 | Fixed | An active STO display was interpreted as powered | 04 and 12A Q3 leave the wiring interpretation open and list rows lacking 3202. |
| R4-07 | Narrowed | Connection faults necessarily stop the axis | 09 items 9–10 trace the option-code reaction. Reference review section 16 flags possible coasting as an inference. |
| R4-08 | Fixed | Quick stop transition numbers were incomplete | 04 item 1 distinguishes command 11 from the additional entries 7 and 10 in the transition table. |
| R4-09 | Fixed | The halt option was assumed on older firmware | 02 item 4 and 04 item 5 gate 605D and homing HALT on 0x0180. |
| R4-10 | Fixed | Quick stop guarantees holding after deceleration | 04 item 5 distinguishes the enabled state from what is held. This review removes the hold assumption in 12 item 2 and 12a Q7. EP-G07 still needs observation. |
| R4-11 | Narrowed | Resetting a communication fault without NMT must fail | 04 item 8 requires the documented sequence for 8120 and 8130 but leaves reset-alone behavior unknown. |
| R4-12 | Narrowed | A 1 ms delay was mandatory for all controlwords | 04 item 2 and EP-D26 scope the source footnotes to PPM and treat broader spacing as host policy. |

### Maxon EPOS4 round 5

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R5-01 | Fixed | Speed limits were compared across unlike units | 05 item 3 and 06 item 1 compare 607F and 3000 subindex 06 in velocity units and keep RPM limits separate. |
| R5-02 | Fixed | Geared position conversion was assumed to be settled | 05 item 2 restricts first use to a motor-mounted main sensor without gearing. Reference review section 16 identifies the unresolved inference. |
| R5-03 | Fixed | Out-of-range profile targets had one predictable drive response | 05 item 10 preserves clamping and fault claims under EP-D31 and refuses such targets before transmission. |
| R5-04 | Fixed | Relative positioning lacked the native reference basis | 05 item 7 selects demand value 6062 and 12A Q5 reserves a separate displacement check. |
| R5-05 | Fixed | The setpoint handshake could clear too early | 05 item 6 waits for bit 12 set after the trigger, clears the word and waits for bit 12 clear. |
| R5-06 | Fixed | Homing methods shared one applicability rule | 07 item 1 separates method-specific version gates and required switch or sensor facts. |
| R5-07 | Fixed | PVM bit 11 meant speed limiting alone | 06 item 1 identifies internal limiting and preserves thermal, current and maximum-velocity alternatives. |
| R5-08 | Fixed | Cyclic mode transport restrictions shared one citation | 09b items 3–4 distinguish CSP and CSV PDO scope under EP-D15 from timeout behavior under EP-D16 and separate CST. |
| R5-09 | Fixed | Every range violation implied abort 06090030 | 05 item 5 lists limits per object and confines that documented abort example to 607B. |

### Maxon EPOS4 round 6

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R6-01 | Fixed | The PDO communication records lacked a state gate | 02 item 4 and 09 item 4 require Pre-operational for both mapping and communication changes. |
| R6-02 | Narrowed | Clearing bit 30 would suffice to configure type 253 | 09 item 2 permits readback decoding only and requires a separate owner RTR service before configuration. |
| R6-03 | Fixed | LSS setup risked stopping all nodes | 10 item 4 preserves the state conflict in EP-D32 and allows only an addressed Stop for a configured node. |
| R6-04 | Narrowed | Saving before the post-restore restart has a known result | 10 item 7 blocks that save and explicitly marks persistence of old RAM values as an inference. |
| R6-05 | Fixed | Backup coverage used broad object ranges | 10 item 6 lists 6068, skips absent 6082 and separates read-only 3000 fields. |
| R6-06 | Fixed | LSS availability lacked an explicit firmware gate | 03 item 3 and 10 item 4 require firmware 0x0160 or later before considering LSS. |
| R6-07 | Fixed | Restart alone would apply communication changes | 10 items 1–3 require storage before restart and separate confirmation of the resulting route. |
| R6-08 | Fixed | Segmented SDO was restricted to the recorder | Reference review section 16 and EP-D33 retain the conflicting statement alongside 1008 and two 64-bit objects. |
| R6-09 | Fixed | The default connection set listed only three transmit PDOs | 09 item 1 uses four while EP-D01 retains the contradiction within EPCOM p. 34 pending EDS comparison. |
| R6-10 | Fixed | The PDO identifier range omitted the disabled zero case | 09 item 3 allows identifier zero only while bit 31 is set and constrains the unused upper bits. |
| R6-11 | Fixed | Node 255 was treated as a timeless factory default | 02b item 2 and 10 item 1 scope the stored default to 0x0170 onward and distinguish hardware overrides. |
| R6-12 | Fixed | A local CAN owner excluded other control paths | Execution contract lines 125–132 include USB and RS232 gateways and require declaring interference with dependent evidence. |

### Maxon EPOS4 round 7

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R7-01 | Fixed | Analog set-value functions could silently alter cyclic offsets | 08b excludes 3161 values 8 and 9 from setters and retains their observed effect on 60B1 and 60B2. |
| R7-02 | Fixed | Changing motor type left stale sensor evidence | 08 item 4 requires ordered 6402 and 3000 writes, invalidation and readback after the Hall field can change. |
| R7-03 | Fixed | Supply limits could be written independently | 08c treats 2201 as a pair, checks hysteresis, orders writes and reads back both values. |
| R7-04 | Fixed | A derived maximum speed appeared settable | 08c treats 3000 subindex 06 as read-only and 05 item 5 bounds 607F against it. |
| R7-05 | Fixed | Changing polarity could overwrite supervision bits | 08a requires read-modify-write of 3000 subindex 04 and separate intent to weaken supervision. |
| R7-06 | Fixed | The position gain used a single assumed unit | 08d identifies the earlier firmware unit and preserves the later selector raw under EP-D34. |
| R7-07 | Fixed | Protection and encoder options lacked scoped version gates | 01 item 5 and 08 item 5 label inferred 0x0170 gates instead of applying them to every object. |
| R7-08 | Fixed | The declared SSI count defined a contiguous object table | 08a and EP-D29 retain the count, described subindices and conflicting default separately. |
| R7-09 | Fixed | Standstill configuration ignored disabling values | 08b names the window and timeout sentinels independently and requires an explicit request for either. |
| R7-10 | Fixed | Input updates could assign the same function twice | 08b validates the complete assignment, releases the old function first and reads every subindex back. |
| R7-11 | Fixed | Velocity caches survived a unit change | 08 item 4 advances the configuration generation on 60A9 writes and requires rereading velocity values. |
| R7-12 | Fixed | Unsupported fieldbus objects lacked a disposition | README Scope and 01 item 5 explicitly list EtherCAT-only exclusions in the ledger. |
| R7-13 | Narrowed | The touch-probe exclusion covered all of 60D0 through 60D6 | 01 item 5 and 08b enumerate only 60D0, 60D5 and 60D6 alongside 60B8–60BB. |
| R7-14 | Fixed | The backup list included read-only or nonexistent settings | 10 item 6 excludes 3000 subindices 05 and 06 and absent 6082 while including 6068. |
| R7-15 | Fixed | Motor RPM and scaled velocity limits were interchangeable | 08c keeps 6080 in rpm with motor-specific maxima. Reference review section 16 separates 607F and the derived system limit. |
| R7-16 | Unsupported | The original stage 08 objection is unspecified | The disposition names 08 and the review, but reference review section 16 supplies no R7-16 mapping. An individual defect or correction cannot be verified from that label. |
| R7-17 | Fixed | The ledger could lose wide values or infer a PDO direction | 02 item 2 includes 3012 subindex 0D as UNSIGNED64. 01 item 5 preserves unspecified mapping direction pending the EDS. |

## MKS SERVO42D and 57D

[Source findings](../prompts/optional/mks_servo_can/audit_application.md) · [Plan](../prompts/optional/mks_servo_can/README.md)

### MKS SERVO42D and 57D round 1

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R1-F1 | Fixed | The raw protocol owner had no clear prerequisite | README S9 and 02b steps 1–3 consume the landed prompt 63 interface with a family-specific rerun before admission. |
| R1-F2 | Fixed | A delayed reply could match new work | 02b step 6 tracks ambiguous code and length per address, including first attachment and host restart. |
| R1-F3 | Fixed | An existing stream could masquerade as polling | 03 step 8 and 09 step 3 initialize reportable codes as unknown and restrict polling until off. |
| R1-F4 | Fixed | A stop competed for the start’s only slot | 04 step 4 retires unsent work and preserves uncertainty and the obligation when a start may have left. |
| R1-F5 | Fixed | Modes and stop forms crossed dialects | 03 step 6 distinguishes CR_CAN and 04 step 2 excludes both F7H forms on V1.0.0. Its identity gate remains. |
| R1-F6 | Fixed | An in-scope board swap could pass identification | 03 step 5 requires equality of declared and observed board codes and invalidates dependent evidence on mismatch. |
| R1-F7 | Fixed | Address changes could leave stale routes usable | 10 step 2 now fences the affected tuples or interface from admission and distinguishes proven unsent writes. |
| R1-F8 | Fixed | A group command could affect unexamined drives | 09 steps 6–7 require an exhaustive recipient record, authorization and separate latch checks for 4BH. |
| R1-F9 | Fixed | First contact could bypass checked command paths | 12A step 4 and Q5, Q6 and Q14 separate permitted isolated experiments from cases without a checked route. |
| R1-F10 | Fixed | Cleanup assumed factory values | 12A step 3 and Q6–Q7 require a captured initial value and comparison after restoration. |
| R1-F11 | Fixed | Restore could introduce startup motion | 10 step 7 and 12A Q11 give 3FH its own post-restore gate even when initial readings were off. |
| R1-F12 | Fixed | Dialect and homing prerequisites were reversed | 01 step 7 selects probes, 02 declares dialects, 02b binds them, and README places 08 before 07. |
| R1-F13 | Fixed | Changing IN_1 direction could invalidate a limit | 08’s I/O row and step 9 require wiring evidence and invalidate input and reference evidence after possible 9FH changes. |
| R1-F14 | Fixed | Speed conversion exceeded the reviewed subdivisions | 06 step 2 limits exact common conversion to 16, 32 and 64 until the ledger establishes another mapping. |
| R1-F15 | Fixed | Persistence policy was confused with observed retention | 01 step 3 and the 08 User ID row keep 42H retention unknown while applying persistent-write precautions. |
| R1-F16 | Fixed | Every printed frame appeared buildable | 01 step 4 classifies vector use and 02 step 8 limits byte-exact construction to supported request forms. |
| R1-F17 | Fixed | Completion terminology obscured hardware status | The execution contract’s handoff section reserves SOFTWARE COMPLETE for the software column. |

### MKS SERVO42D and 57D round 2

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R2-F1 | Decision | Quiet time could upgrade ambiguous results | 02b step 6 treats QUIET_INTERVAL as an explicit residual-risk choice and retains the ambiguous shape. |
| R2-F2 | Fixed | A bootstrap reply could authorize model-dependent work | 03 step 5 requires a current-session handoff and attributable identity observation, with the stream restriction added later. |
| R2-F3 | Fixed | An earlier start could transmit after the stop | 02b step 3 and 04 step 4 distinguish transmission retirement from a stop request and preserve unproved order. |
| R2-F4 | Fixed | A supported unicast form could reach incompatible group members | 01 step 3 and 09 step 6 require reviewed multi-target permission and compatible dialect and check mode. |
| R2-F5 | Fixed | Weak readback could end quarantine | The 10 step 2 decision table distinguishes tuple confirmation, unknown group membership and unresolved reply-policy bytes. |
| R2-F6 | Fixed | Endpoint attribution rules disagreed | This review aligns 02b step 6 with 05 step 7. A possibly late reply cannot supply the attributed trigger or endpoint evidence. The 31H stream must be off. |
| R2-F7 | Fixed | The order omitted prerequisites for limits and groups | README line 60 places 08 before 07, and 05–06 require EndLimit established off until 07 lands. |
| R2-F8 | Fixed | First-contact questions lacked usable entry conditions | The 12A question table assigns minimum stages and dialects and separates position and speed routes in Q4a and Q4b. |
| R2-F9 | Fixed | Source states were missing from operation admission | 04 step 1 and 08 step 8 define state-specific decisions while leaving explicit stops independent of state reads. |
| R2-F10 | Fixed | Undocumented replies could imply a successful stop | 04 steps 3 and 7 keep undocumented F6H statuses and interrupted motion replies as raw observations. |
| R2-F11 | Fixed | Checksum repair could overwrite source errors | 01 step 4 preserves printed bytes and discrepancy references and separates derived examples by checksum domain. |
| R2-F12 | Fixed | Shared prerequisites differed between documents | README and the execution contract identify the shared baseline and condition console integration on the S4 interface. |

### MKS SERVO42D and 57D round 3

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R3-F1 | Fixed | Passing through a target could count as arrival | 05 step 7 brackets the position sample with attributed stationary evidence and excludes intervening invalidations. |
| R3-F2 | Narrowed | Stale staged commands could fire on a later trigger | 09 step 7 tracks live, stale, possible and unknown latches per drive. Round 6 removed automatic clearing by power cycle. |
| R3-F3 | Narrowed | Unsettled starts allowed conflicting changes | 04 step 4 now separates live intent from unresolved effects and defines permitted operations per condition, including urgent stops. |
| R3-F4 | Fixed | A different responder could confirm an address change | 10 step 2 requires intended-drive continuity and attributable readings for tuple changes and discriminating evidence for check mode. |
| R3-F5 | Fixed | A streamed 40H could pass an identity check | 03 step 5 treats 40H as observation only while reporting is active or unknown unless that code cannot stream. |
| R3-F6 | Fixed | Mode switching assumed bus status in pulse mode | 08 step 8 requires separate stationary and pulse-source evidence when the source mode is pulse-controlled or unknown. |
| R3-F7 | Fixed | Limits could be used without renewed homing evidence | 07 steps 6–7 require established limit configuration and fresh wiring and homing evidence after relevant changes. |
| R3-F8 | Fixed | Identity depended on later stream and stop features | 03 step 8 owns initial stream state, 04 checks stop availability and 09 adds setup transitions. |
| R3-F9 | Fixed | First registration could inherit Lichuan-only privileges | 02b step 4 requires default refusal tests for unmatched stop forms, SYNC production and broadcast NMT. |

### MKS SERVO42D and 57D round 4

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R4-F1 | Fixed | One blanket barrier obscured valid active operations | 04 step 4 distinguishes live intent, open transmission, uncertain execution and retained obligations, plus calibration and lost history. |
| R4-F2 | Fixed | A same-code reply could falsely settle a stop | 04 steps 3–4 retain status 2 as observation and require ordered settlement and later independent stop evidence. |
| R4-F3 | Fixed | Latched moves could complete by the wrong trigger rule | 09 step 7 requires accepted staging, a pre-trigger baseline and a position window after the final 4BH transmission report. |
| R4-F4 | Fixed | A late setup success could clear stream state | 09 step 3 leaves streaming unknown after a quiet-interval stop acknowledgement and retains the residual sample restriction. |
| R4-F5 | Fixed | Quarantine began too late and ended too easily | 10 step 2 starts the fence at admission and requires transmission settlement and separate proof before relying on old settings. |
| R4-F6 | Fixed | Old settings could remain usable across an uncertain write | 08 step 9 fences dependent work from admission and preserves old evidence only for proven unsent writes. |
| R4-F7 | Fixed | Barrier tests relied on unavailable settings paths | 04 acceptance covers release and enable, while 08 acceptance adds actual 82H and 84H routes. |
| R4-F8 | Fixed | Reply ordering ignored timestamp uncertainty | 02b steps 3 and 6 require the owner tests and compare earliest capture with latest possible handoff, rejecting overlap. |
| R4-F9 | Decision | Qualification lacked a procedure approval rule | 12B step 8 requires a reviewed fixture procedure and measurable limits before a trial counts toward qualification. |

### MKS SERVO42D and 57D round 5

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R5-F1 | Fixed | Homing and zeroing lacked timed interruption rules | 07 step 8 applies the shared timing and stop budget to 91H and 91H 01, including late service. |
| R5-F2 | Fixed | An unsent stop could discharge an earlier obligation | 04 step 4 requires ordered settlement of changing frames, a stop that could have reached the drive and later observations. |
| R5-F3 | Fixed | A late status 2 had conflicting completion rules | 04 step 3 and 05 step 7 distinguish the stopped move from a later admitted move carrying quiet-interval risk. |
| R5-F4 | Fixed | First attachment and calibration lost pending effects | The Lost history and Calibration rows in 04 step 4 now define admission and distinct reconciliation conditions. |
| R5-F5 | Fixed | Readback before write settlement could renew old evidence | 08 step 9 and 07 step 6 require a later read or declaration after the changing frame settles. |
| R5-F6 | Narrowed | A power cycle could discard outstanding traffic evidence | 02b step 6 preserves shapes for unsettled transmissions. The later 09 step 7 also withholds latch clearing absent specimen evidence. |
| R5-F7 | Fixed | Disabling latching was confused with clearing prior work | 09 step 7 tracks the current 4AH setting separately from the retained history of each staged command. |
| R5-F8 | Fixed | A queued 4BH could outlive a member prerequisite | 09 step 7 reserves all affected recipients and requests retirement upon cancellation, rebinding or loss of eligibility. |
| R5-F9 | Fixed | An interface change could strand pending work | 10 step 2 checks every affected address at admission and keeps explicit stops available during quarantine. |
| R5-F10 | Narrowed | Unknown group IDs could turn reads into writes | Round 5 lead decision 4 superseded the deferral. 02b step 5 and 10 step 2 require declared physical participants and isolation checks even for unicast. Undeclared drives remain unknowable. |
| R5-F11 | Fixed | Unknown settings were indistinguishable from missing fields | 02 step 1 represents unknown values and candidate IDs explicitly. 02b step 5 limits permitted work accordingly. |

### MKS SERVO42D and 57D round 6

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R6-F1 | Fixed | Early evidence could suppress an owed stop | 04 step 4 requires settlement before a terminal decision and checks the capture or handoff bounds for the chosen evidence. |
| R6-F2 | Fixed | Generic group sends lacked the 4BH reservation rule | 09 step 6 extends reservation, revalidation and retirement to all changing multi-target frames. |
| R6-F3 | Fixed | One terminal predicate covered incompatible forms | 04 step 4 selects distinct evidence for position, finite speed, homing and supported latched forms. |
| R6-F4 | Decision | A cycle was assumed to clear a held command | 09 step 7 now sets latch history to UNKNOWN unless specimen evidence supports clearing. 12A Q8 retains the measurement. |
| R6-F5 | Narrowed | A revision note appeared to settle low-current stopping | 04 step 2 keeps the conflicting plain-F7H evidence and requires a usable stop path. 12A Q13 retains physical qualification. |
| R6-F6 | Decision | Several drives might need bitrate migration together | 10 step 3 confines 8AH to one powered participant because interface quarantine cannot admit the next change. |
| R6-F7 | Fixed | Exclusive activation could overlap existing CANopen work | 02b steps 2–3 require both activation orders. `prompt_63.md` and `mixed_protocol_test.cpp` document the shared owner boundary. Family checks remain due. |
| R6-F8 | Fixed | Earlier tests depended on future operation routes | 04 acceptance uses injected state until the owning stage can rerun through the real operation. 08 and 07 split delayed-write cases. |
| R6-F9 | Fixed | Pulse mode could supply misleading post-stop evidence | 04 step 4 requires established bus mode for discharge while allowing a stop request without that evidence. |
| R6-F10 | Fixed | Restart could admit unrelated work despite power-on motion | 04’s Lost history row and 10 steps 6–7 retain possible startup motion after reset, restore or an applicable power cycle. |

## MOONS’ CANopen

[Source findings](../prompts/optional/moons_canopen/audit_application.md) · [Plan](../prompts/optional/moons_canopen/README.md)

### MOONS’ CANopen round 1

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R1-F1 | Fixed | One fresh node could authorize interface-wide SYNC | 09 item 9 requires per-node mode, watchdog and PDO evidence and refuses unreviewed effects or absent producers. |
| R1-F2 | Fixed | Conflicting access and widths lacked a consistent write policy | 02 item 4 withholds conflicting writes and limits signedness-only cases to the shared range. The execution contract requires preflight. |
| R1-F3 | Narrowed | Watchdog actions and applicability were overstated | 10 item 8 and 11 item 6 withhold unresolved segment actions and require an admitted feed. Outside mode 3 the plan reports the scope limit instead of inferring failure. |
| R1-F4 | Fixed | Profile migration could reject existing Lichuan bindings | 02b item 2 preserves Lichuan value 1 and requires both cross-profile refusals, invalid labels and default-deny tests. |
| R1-F5 | Fixed | Schedule ownership could permit a program start on SYNC | 10 item 6 excludes mode −2 writes and 09 item 9 rejects SYNC on an interface with that active mode. |
| R1-F6 | Fixed | Halt release could resume unknown prior work | 04 item 8 records possible pending set-points across the server session. 05 item 7 checks that record before a new trigger. |
| R1-F7 | Narrowed | Firmware and model certainty were treated as one admission lock | 03 item 2 distinguishes layout identification from firmware qualification. Unqualified firmware is reported, with a specific exclusion for evidenced older lines. 13 gates model-specific behavior. |
| R1-F8 | Fixed | An acknowledged halt was taken as mechanical evidence | 04 items 7–8 separate the command, controller observation and shaft effect. 10 item 3 leaves the UM21 program restart point unknown. |
| R1-F9 | Narrowed | Wiring alone established homing approach | 07 items 3–6 separate direction, input wiring and the stop and travel plan. A future explicit direction opt-out must be reported. Methods 35 and 37 have separate rules. |
| R1-F10 | Fixed | First-contact questions assumed unavailable production routes | 14a Q7, Q9 and Q12 specify reviewed alternatives or an unrun verdict and forbid guessing a node-setting width or store group. |
| R1-F11 | Fixed | Homing depended on a later settings context | 07 owns confirmed parameter steps through `HomeContext`. 08 owns the settings context used by 10 and 11. |
| R1-F12 | Fixed | Individual transfers could overrun the motion deadline | 05 item 7 bounds writes, trigger and polls by one absolute deadline. 06 and 07 also bound their inner work. |
| R1-F13 | Fixed | Partial identity strings could count as complete values | 03 item 4 requires per-field capacities within the 32-byte transfer bound and separates complete, oversized, incomplete, failed and unanswered fields. |
| R1-F14 | Fixed | Checker registration had no early shared owner | 01 item 7 claims or extends S7 before checker registration and 02 item 8 carries it through the first generated header. |

### MOONS’ CANopen round 2

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R2-F1 | Fixed | Broadcast NMT could bypass per-node effect checks | 09 items 1 and 9 route NMT through owner admission, default-deny broadcasts and revoke affected approvals for state changes. |
| R2-F2 | Narrowed | Stop access was confused with unconditional controlword transmission | 04 item 9 separates identity outcomes from urgent state checks. Later rounds added a fresh quick-stop read and a local-transition declaration for halt. |
| R2-F3 | Fixed | Enable could trigger stale work in an incompatible mode | 04 items 1 and 3 use source-state and mode tables, preserve an already-enabled state and exclude mode −2. |
| R2-F4 | Narrowed | A finite run lacked a bounded independent stop | 06 item 4 budgets its urgent reads and download from preparation and requires an independent fallback for the unresolved-route case. |
| R2-F5 | Narrowed | Every ambiguous identity should suppress dependent operations | 03 item 2 admits a declared reference match even if other candidates remain indistinguishable and reports every match. Missing or unmatched evidence cannot authorize typed work. |
| R2-F6 | Fixed | Arming a watchdog could revoke its own SYNC feed | 11 item 6 and 14a Q9 keep this path closed pending a reviewed transition, readback, renewed approval and measured first-feed budget. |
| R2-F7 | Fixed | First direction and release experiments were circular | 14a Q4 and Q10 distinguish production routes from isolated, reviewed experiments and exclude disabling a guard as first evidence. |
| R2-F8 | Fixed | Settings writes lacked source-state constraints | 08 item 4 assigns quiescence checks by settings block and distinct output-function, program and current checks. |
| R2-F9 | Fixed | A common session was assumed to supply cross-profile scanning | 12 item 9 explicitly blocks integrated scanning until the shared scanner supports the profile and preserves the bounded 02b probe. |

### MOONS’ CANopen round 3

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R3-F1 | Fixed | Clearing halt during another transition could restart motion | 04 item 8 preserves bit 8 when halt may be set and assigns each literal its separate qualification trial. |
| R3-F2 | Fixed | A stop command was mistaken for a usable unresolved-route path | 04 item 10 retains S3 refusal. 06 item 4 requires a declared independent stop and deadline before changing work. |
| R3-F3 | Fixed | Release, disable voltage and reset lacked distinct state rules | 04 items 4–5 define separate source states, commands and confirmation evidence without inferring free shaft or fault clearance from acknowledgement. |
| R3-F4 | Fixed | A TSM or TXM declaration could override contrary layout evidence | 13 item 3 preserves the shared identity outcome and separates a conflicting UM21 match from an inconclusive timeout or unrelated abort. |
| R3-F5 | Fixed | A stopped node could be stranded without a named recovery path | 09 item 1 requires a fresh Stopped heartbeat for targeted bootstrap and identifies the application fallback when heartbeat evidence is unavailable. |
| R3-F6 | Fixed | A monitored TSM or TXM could escape SYNC and NMT checks | 09 item 9 refuses those interface effects until 13 Part B supplies its own entry. UM21 evidence reads exclude the other layout. |
| R3-F7 | Narrowed | Homing direction could be guarded twice or bypass unrelated checks | 07 item 3 keeps one family-specific direction check. Its future opt-out leaves method, index, function, wiring and stop prerequisites in force. |
| R3-F8 | Fixed | A coordinate-changing operation could leave old targets current | 07 item 12 retires origin, references, dependent motion and limits before handing off homing, 35, 37 or a 0x200C write. |
| R3-F9 | Fixed | Motor-data changes could leave stale current limits trusted | 08 item 4 blocks enable and motion until fresh 0x2601 and 0x2603 reports meet caller limits. These values describe settings. |
| R3-F10 | Fixed | Qualification could bypass withheld operations | 14 items 3–4 require the owning production route or an approved 14a evidence path and record unavailable cases separately. |

### MOONS’ CANopen round 4

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R4-F1 | Fixed | An enabled result could be mistaken for an established halt | 04 item 8 requires fresh state and bit 8 in every candidate. 06 item 2 and 10 item 3 use that prerequisite. |
| R4-F2 | Fixed | A halt command could raise a new trigger edge | 04 item 8 preserves a high bit 4 only for compatible known candidates and otherwise uses 0x010F, with separate program-mode uncertainty. |
| R4-F3 | Narrowed | Motor-data writes were said to require an unconditional interlock | 08 item 4 adds a separate default-on de-energized guard. The owner permits explicit opt-out with reported risk. Current requalification still applies. |
| R4-F4 | Fixed | Early reads could restore approval while NMT was pending | 09 item 9 requires settlement of affected NMT commands before fresh evidence can requalify the interface. |
| R4-F5 | Fixed | Halt release could immediately complete a retained move | 04 item 8 reports release separately. 05 item 10 requires a post-release low then high target indicator and a current retained target. |
| R4-F6 | Fixed | Bootstrap NMT could reach an unsupported product layout | 09 item 1 excludes TSM and TXM from targeted NMT including bootstrap until 13 Part B supplies that route. |
| R4-F7 | Fixed | Stationary coordinate operations lacked an admission table | 07 item 10 checks fresh drive state, mode, activity and pending work before permitting coordinate changes. |
| R4-F8 | Fixed | Pre-power requirements included facts obtainable only by reading | The execution contract and 14a entry distinguish physical pre-power identification from the read-only Q1–Q3 bootstrap. |

### MOONS’ CANopen round 5

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R5-F1 | Fixed | A withdrawn command could settle unrelated earlier NMT traffic | 09 item 9 limits withdrawal to its own command and requires proven final transmission order before a later report settles earlier work. |
| R5-F2 | Decision | Halt admission assumed no intervening local state change | 04 item 9 requires an explicit local-transition declaration and fresh urgent reads, and withdraws halt for conflicting host changes. |
| R5-F3 | Fixed | A blind quick stop assumed validity from every state | 04 item 9 requires a new urgent statusword read, then selects the applicable literal or sends no controlword when evidence fails. |
| R5-F4 | Decision | Program segments lacked an explicit termination policy | 10 items 1 and 9 distinguish qualified self-ending segments from host-ended runs requiring a timed interruption and independent fallback. |
| R5-F5 | Fixed | A late position sample could finish an interrupted move | 05 items 8 and 10 limit eligible samples to the active move before another controlword admission and restart observation after acknowledged resume. |
| R5-F6 | Narrowed | Initial limit refusal was described as unconditional | 07 item 4 keeps the check active until a MOONS-specific opt-out exists. Round 5 decision 4 allows a reported override without waiving in-run observation. |
| R5-F7 | Fixed | Earlier move tests depended on future homing code | 05 item 10 tests `invalidateAxisReference` directly and 07 item 12 verifies each coordinate-changing route calls it before handoff. |
| R5-F8 | Fixed | Stop trials could qualify the wrong words or strand changed settings | 14a Q4 qualifies halted release and disable voltage. Q8 handles quick-stop words and permits changes only with a restorable 0x605A snapshot. |

## Nanotec CANopen

[Source findings](../prompts/optional/nanotec_canopen/audit_application.md) · [Plan](../prompts/optional/nanotec_canopen/README.md)

### Nanotec CANopen round 1

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R1-F1 | Fixed | A new binding could inherit a stop frame | 02b item 2 requires S3 denial with S2 and direct `admitBestEffortStop` refusal tests after timeout and rebinding. |
| R1-F2 | Fixed | Enable depends on later stages | 03 item 3 supplies the supervision snapshot and 04b item 1 must land before 04 exposes enable. |
| R1-F3 | Fixed | Command sequences lack starting states | 04's source-state table selects the first word or refusal for each intent from fresh drive evidence. |
| R1-F4 | Fixed | Competing command paths lack admission rules | 04b item 1 specifies observations, refusals and invalidators for NanoJ, Plug & Drive, RPDOs, vendor modes and other writers. |
| R1-F5 | Fixed | SYNC could activate another node's pending command | 09 item 6 refuses harmful or unknown effects across all declared nodes and identifies the authorized 06c exception. |
| R1-F6 | Fixed | An S11 implementation alone could allow a heartbeat setter | 09b item 3 requires a transmitting producer in the current owner generation with a reserved matching node ID. |
| R1-F7 | Fixed | A released axis could coast during a save | 10 item 5 requires a standstill declaration for every category and rejects measured nonzero velocity where sensor feedback applies. |
| R1-F8 | Fixed | A nonzero configuration stamp could imply a verified save | 10 item 8 requires the application's same-unit baseline from a confirmed 1010h:01 save before reporting an unchanged stamp. |
| R1-F9 | Fixed | Bench questions lack usable evidence routes | 12A's question table lists prerequisites and separates Q5 and Q12 from production operations. |
| R1-F10 | Fixed | Model and hardware qualification are ambiguous | 02 items 2 and 5 and the execution contract compare declared hardware to the row and exclude models without stored EDS scope. |
| R1-F11 | Fixed | Configured closed loop could suffice for torque | 06b item 6 requires fresh active bit 15 in Operation enabled from the current session, subject to stage 13. |
| R1-F12 | Fixed | Cyclic operation lacks an authorized RPDO transmitter | 06c item 8 requires S14 and its consumer checks and excludes a raw family transmitter. |
| R1-F13 | Fixed | Generated headers could precede packaging | 02 item 10 requires package entries and consumer checks in the commit adding those headers. |
| R1-F14 | Fixed | Console dispatch could precede a shared read path | 11 item 2 keeps console routes, common dispatch and parity blocked until shared reads support Nanotec. |
| R1-F15 | Fixed | Bench disposition is unclear during integration | 11 Acceptance prohibits flashing or opening a port and records Nanotec hardware as NOT RUN with missing fixture steps. |

### Nanotec CANopen round 2

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R2-F1 | Fixed | S13 omits broadcast NMT | 02b item 2 blocks node-0 NMT until 09 item 6 requires known and admitted effects on every declared node. |
| R2-F2 | Fixed | Mode selection or enable bypasses later prerequisites | 04 item 6 applies the host mode table to both operations and refuses modes whose owning stage has yet to land. |
| R2-F3 | Fixed | Auto setup conflicts with generic mode restrictions | 04b item 4 gives `prepareAutoSetup` its own admission, exclusive sequence and loss handling for mode −2. |
| R2-F4 | Fixed | FIR-v1650 could lock out unrelated work or imply active feedback | 13's behavior table treats Plug & Drive as absent and gates operations needing active closed loop because bit 15 only reports availability. |
| R2-F5 | Fixed | Identity refusal could block an explicit stop | The execution contract's identity section exempts reviewed HALT, QUICK_STOP, homing interruption and opted-in S3 while retaining their route checks. |
| R2-F6 | Fixed | Stops and releases could clear an existing halt | 04's source-state table preserves bit 8 on release and quick stop, with item 8 covering an unresolved route by opt-in only. |
| R2-F7 | Fixed | A category save could bypass PDO protection | 10 items 5 and 7 apply the configurable guard directly to 1010h:01, :02 and :03 regardless of the request label. |
| R2-F8 | Fixed | A timed run could end without a defined stop | 06a item 3 reserves a stop budget, bounds later transfers and requires a separately timed stop with its own deadline. |
| R2-F9 | Fixed | Q2 and Q13 lack typed reads | 03 item 3 supplies the Boot group with 2007h:02 limited to FIR-v2538 and 12A Q13 also names 09's COB-ID readback. |
| R2-F10 | Fixed | Registration expects an identity outcome too early | 02b Acceptance tests zero changing traffic and places identity refusal tests in 03 before dependent routes become callable. |

### Nanotec CANopen round 3

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R3-F1 | Fixed | NMT rules omit bootstrap from Stopped | 09 item 6 allows targeted Enter Pre-operational on a fresh Stopped report unless contradicted and reports a stranded node without that evidence. |
| R3-F2 | Fixed | Heartbeat checks omit delivery delay and handoff | 09b item 3 blocks a nonzero 1016h:01 write until S11 bounds queueing and arbitration and rechecks the producer at handoff. |
| R3-F3 | Fixed | A lost start reply can strand the ordinary stop | 06a item 3 requires opted-in S3 or a declared independent stop before any changing transmission. |
| R3-F4 | Fixed | An enabled mode change might start a retained target | 04 item 6 requires fresh zero destination readback for VL, PV and PT in addition to the bit 4 check. |
| R3-F5 | Fixed | Bit 8 could be mistaken for an attained halt | 04 item 1 treats the bit only as a request in the modes where it has that meaning. |
| R3-F6 | Fixed | Motion could precede limit admission | 07's status and item 8 place tested limit admission after 03 and before 05 exposes the first move. |
| R3-F7 | Narrowed | The PDO guard alone guarantees unchanged RAM | 10 item 5 limits it to this library's changes and conditions the stronger claim on a separate single-master declaration. |
| R3-F8 | Fixed | COB-ID write confirmation could free the active identifier | 09 item 4 reserves both IDs while pending and distinguishes configuration readback from activation evidence or an explicit application declaration. |
| R3-F9 | Narrowed | Boot ambiguity should block all changing work | 09 item 8 separates SDO response, identity and firmware readiness and leaves a blanket READY requirement to application policy. |

### Nanotec CANopen round 4

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R4-F1 | Fixed | Unknown halt state could prevent a stop | 04's source-state rules retain 010Bh on a resolved route and allow 010Fh with fresh Operation enabled and mode 1–4 evidence. |
| R4-F2 | Fixed | Moving homing lacks a bounded interruption | 07 item 4 limits travel and transfer times, reserves interruption time and requires a stop path even after a lost trigger reply. |
| R4-F3 | Fixed | COB-ID changes precede the identifier check | 09 item 4 blocks identifier changes until 11 item 4 supplies the tested collision check and atomic reservation. |
| R4-F4 | Narrowed | Targeted NMT lacks per-command admission | 09 item 6 now checks the addressed node and handoff, but targeted Reset Node uses 10 item 8's explicit NT-D32 acceptance while the broadcast stays blocked. |
| R4-F5 | Fixed | Boot and activation evidence could be stale | 09 items 4 and 8 require evidence that 2007h:01 was effective at boot for READY and keep the COB-ID pending without a separate activation basis. |
| R4-F6 | Fixed | Restart or NMT could interrupt a save | 10 item 5 extends the save reservation to restart, restore and targeted or broadcast NMT and preserves exclusion after a lost reply. |
| R4-F7 | Fixed | VL and PV lack a defined start write | 06a's table after item 4 identifies the target write with halt clear and the later halt release after readback with halt set. |
| R4-F8 | Fixed | Registration demands a positive Nanotec stop test | 02b Acceptance expects refusal with zero traffic and 04 Acceptance owns the positive two-family case. |
| R4-F9 | Fixed | Save preflight could read absent firmware objects | 10 items 5 and 6 skip documented absences such as FIR-v1650's 3203h and distinguish a failed applicable read. |
| R4-F10 | Fixed | First contact could replay an unrestorable coordinate | 12A Work and Q9 require advance acceptance of a changed reference and limit snapshot restoration to admitted settings routes. |

### Nanotec CANopen round 5

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R5-F1 | Fixed | The owner could send targeted NMT before 09 | 02b item 2 denies every Nanotec target command at owner entry, including bootstrap, until 09 replaces that rule. |
| R5-F2 | Fixed | A declared stop lacks a fallback deadline | 06a item 3 and 07 item 4 require the deadline and preserve fallback when an urgent stop remains unconfirmed. |
| R5-F3 | Fixed | Method 35 lacks a source-state route | 07 item 3 restricts it to explicit operation in enabled mode 6 with fresh bit evidence and invalidates references before the trigger. |
| R5-F4 | Fixed | Torque entry and start omit retained-target checks | 06b item 6 requires fresh bit 4 clear, known halt, active feedback and zero 6071h before mode selection, then distinguishes both start paths. |
| R5-F5 | Fixed | A 6040h readback could predate the last command | 04's source-state rules require read handoff after the last possibly sent word and reject evidence exposed to another writer. |
| R5-F6 | Fixed | Stage 04 asks for positive VL and PV tests too soon | 04 Acceptance requires public refusal and 06a Acceptance runs the positive entry cases when those modes become available. |
| R5-F7 | Fixed | A delayed TPDO might activate a new route | 09 item 4 requires an independent boundary excluding earlier same-ID, same-length traffic before frame-based activation. |
| R5-F8 | Fixed | Firmware restart lacks predecessor and effect admission | 10 item 8 requires fresh no-torque evidence, no outstanding operation and explicit NT-D32 acceptance, then blocks changes pending boot-up or rebinding. |
| R5-F9 | Fixed | S13 ignores declared external writers | 09 item 6 invalidates affected observations, revokes approvals and retires unsent NMT while preserving independent routes. |

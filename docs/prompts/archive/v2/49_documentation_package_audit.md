> Completed prompt of promptset version 2, archived on 2026-12-07 for traceability. Do not execute this copy. [PROGRESS](../../PROGRESS.md) records its state and [report 49](../../../reports/prompt_49.md) what it delivered; the [prompt index](../../README.md) lists the active prompts. Relative links were relocated; task wording is retained from `7c7015ce`.

# Prompt 49 User documentation and package audit

Apply [COMMON.md](../../COMMON.md). Prerequisites: [42](42_cli_motion_routes.md), [44](44_python_campaigns.md), [46](46_consumer_contrasts.md).

Prompts [47](../../47_hardware_finite.md) and [48](../../48_hardware_stress.md) supply only physical claims their actual evidence supports; they are not prerequisites for an honest software-candidate audit.

## Objective and boundaries

Audit usable documentation, package/export boundaries and support coverage as a new user and maintainer. Close confirmed omissions in existing contracts rather than writing source documentation for the first time. Produce a coherent software candidate with physical limitations explicit. Final independent hard-contract review and exact-commit verification follow in prompt 50. Prompts 49-50 close as a scoped software candidate listing all inherited gates. Prompt 18 is not an ancestor of this prompt: PDO remapping and gate Q17 stay listed as open inherited gates and do not hold this prompt, and prompt 18 is never marked complete to close it. This prompt does not authorize release tags, package publication or republishing vendor material.

## Read and audit

For this prompt, refresh MotorControl-RS HEAD and dirty state and read its source/install/package/version and documentation conventions; RS is authoritative. Check HEAD and dirty state only for ADS1115 and INA228, and inspect only their checker, Doxygen and release practice. Inspect current FieldCore-node read-only, only to verify the handoff's prospective claims. If HEAD, dirty state and seam match the last recorded row, write "unchanged since prompt N" and do not reread. A sibling row must name a behavior adopted or rejected, with path and symbol. This does not relax vendor evidence, safety, uncertainty or verification rules. Inspect actual target code, exported headers, consumers, workflow commands, generated ledger, CLI, runners and retained reports. Apply the complete inventory in [DOCUMENTATION.md](../../DOCUMENTATION.md), [CONVENTIONS.md](../../CONVENTIONS.md), [MULTIDRIVE.md](../../MULTIDRIVE.md), [MAINTAINABILITY.md](../../MAINTAINABILITY.md) and [DELEGATION.md](../../DELEGATION.md).

### Concrete evidence to recheck

Audit the [concrete evidence map](../../DEVICE_EVIDENCE.md) against the final reviewed ledger/code/docs. Resolve or visibly retain every recorded contradiction, particularly DO layout, status dialects, node activation, scale and velocity sequence. Unmodified reference snapshots and their accompanying licenses stay in the reference pack; retain all required notices for code actually adapted or linked. The public Lichuan example is GPL-3.0 reference code; do not silently copy it into differently licensed library code. Documentary research and protocol fixtures are not supported-driver or hardware-qualification claims.

## Implement

1. Follow README alone through native install/include/link and an ordinary exact preparation example of the implemented read, move and stop operations, using public functions and supplied events; for gated operations verify the rejection and documented gate. Then verify separate firmware build/configuration and Python offline/live instructions. Every documented command must exist and match its actual prerequisite, traffic and evidence behavior; hardware configuration is not a requirement for pure native use.
2. Audit general files: README/docs index/source map, CHANGELOG, CONTRIBUTING, SECURITY, LICENSE, AGENTS, metadata, Doxyfile and formatting guidance. Keep verified reporting routes/version policy honest; do not invent addresses or guarantees. Describe public semantics/migration in CHANGELOG rather than agent activity.
3. Audit maintained contracts for units/axis/reference, profile/native coverage, service/owner/health, CLI/JSONL, verification, commissioning, bench/scenarios and prospective consumer integration. Check public declaration/field/enum documentation, implementation invariants and Python helper docstrings. Prefer one authoritative contract linked from reports instead of duplicated contradictory prose. Remove process numbers from the installed API: `ObjectDescriptor.ownerPrompt` and "Prompt 19/20/21/22" in `Types.h` (generated, so change `scripts/generate_lichuan_objects.py`) and the prompt numbers in the `Reads.h` Doxygen, updating `test/objects_test.cpp`. Owner prompts stay in the ledger.
4. Finalize descriptor/codec/read/setting/action/workflow/API/CLI/test coverage independently. Run `python scripts/check_lichuan_operations.py`, which prompt 46 creates, for the mechanical reconciliation. Every confirmed in-scope feature has real typed code, tests and CLI coverage or an explicit API-only rationale. Missing confirmed work remains unfinished. Keep researched, fixture-tested, implemented, firmware-built and physically qualified inventories separate; unresolved documentary facts withhold the affected support claim.

   For A-17, remove process metadata from the generator's public type and every affected aggregate initializer,
   then regenerate; never hand-edit `Types.h`, `Objects.h` or `Catalogue.h`. Keep semantic/read ownership in
   `docs/reference/lichuan_objects.json` for the coverage checker. Replace the `objects_test.cpp` owner-number
   assertion with meaningful object/type/access checks. Document the public descriptor layout/source migration,
   search all consumers for `ownerPrompt`, and run generator freshness, object/read tests, isolated installed
   consumers and strict Doxygen. This is a small API cleanup with a real compatibility effect, not a field rename.
5. Verify one version source and generated freshness across manifests, headers and documents. Check source/install/export consumers, a consumer that includes only core headers, PlatformIO, IDF component and standalone Arduino/IDF examples. There is one library and Lichuan is always built, so no selected-profile option exists to check unless prompt 46 added a real CMake option. Core packages require no sibling, Python, PDF, SDK or stack unless an adapter is explicitly selected.
6. Audit distribution/license boundaries. Preserve MIT attribution for adapted code and actual stack/SDK license notices. Exclude vendor PDFs/EDS/full extracts, copied snapshots, tests/tools and hardware logs from distributable core software. Local acquisition does not establish redistribution rights; verify those separately before any future publishing. Preserve original reference bytes and provenance in this repository. Settle CANopenNode packaging here: the copy stays at `experiments/canopen_service_fit/vendor` until this prompt, because `scripts/check_promptset.py` hash-checks it (DEC-5 in the [repair audit](../../PROMPTSET_AUDIT_34_50_2026-11-02.md)). A move updates that check and its manifest in the same commit, preserves the upstream bytes and license, and keeps the optional adapter and owner targets outside the installed portable core.

## Verify and exit

Run strict Doxygen and confirm real public free functions/generated declarations appear in outputs. Check maintained links and actual example compilation, not only warning-free empty extraction. Run package consumers and freshness checks affected by fixes. Reconcile support text with retained hardware status; never claim all CAN motors or universal CiA402 compatibility. Review the new-drive playbook and document bounded architecture extension limits without listing design fixtures as supported products. Do not mark pending qualification complete or archive its obligations.

## Documentation and delegation

Update existing user docs/release-candidate notes and source map; remove obsolete duplicate instructions only after fixing inbound references and preserving history. Normal engineering agents can independently follow native/firmware instructions or inspect package contents on disjoint paths. Use stronger review for support/units/evidence claims. The lead owns support wording and reconciles findings, following [DELEGATION.md](../../DELEGATION.md) for models and same-branch work.

Close this prompt's owned scope and checks; record `docs/reports/prompt_49.md` with verified user workflows and remaining evidence limits. Commit and sync on the same recorded execution branch before handoff, including useful complete checkpoints when appropriate.

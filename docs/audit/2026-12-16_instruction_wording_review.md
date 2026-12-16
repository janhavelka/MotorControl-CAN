# Instruction and contract wording review, 2026-12-16

Reviewed on 16 December 2026 against `main` at
`5384ea0abc14b531f0ffedf16cc2fb29e38628ad`. The working tree held uncommitted
work from another session at the time; every file was read from the commit,
not from the working tree. `main` advanced by two commits to `a829651` during
the review; neither changes a file cited below. This record is the only file
added; no reviewed file was changed.

Origin: a cross-repository documentation review on 2026-12-16. Its candidate
points for this repository were checked one by one against the files at the
commit above. Two are filed here (X01, X02); the others are listed under
"Checked and not filed" with the reason.

This is a documentation review. Nothing was built, flashed or run. The
proposed corrections are suggestions to review;
they are not instructions to apply without review. **Decision** marks a point
that needs the owner.

## Scope and method

- Read at the commit: `AGENTS.md`, `CLAUDE.md`, `CONTRIBUTING.md`,
  `SECURITY.md`, `README.md`, `LICENSE`, `docs/prompts/COMMON.md`,
  `docs/prompts/README.md`, `docs/prompts/PROGRESS.md`, `docs/host_loss.md`,
  the bus package files under `packaging/bus/`, `scripts/export_package.py`
  and `experiments/canopen_service_fit/UPSTREAM.json`.
- For each candidate the cited lines were opened and the repository was
  searched for a later statement that already settles the point.
- For the licensing candidate the licence and notice files themselves were
  read, including the vendored Apache-2.0 text.
- Evidence is cited as `path:line` at `5384ea0`.

Out of scope: source code behavior, the bench and the uncommitted work.

## Findings

| ID | Severity | Finding | Kind |
| --- | --- | --- | --- |
| X01 | Medium | `AGENTS.md` and the prompt index describe the owner absence and its rules as current; the common contract records the return on 2026-12-05 | Correction, with one **Decision** |
| X02 | Low | `AGENTS.md` names prompt 8 as the place where the strict Doxygen gate is established; prompt 8 is Complete | Correction |

### X01. The instruction file states an ended absence and its rules as current. Medium

Claim: the root instruction file tells the reader that nobody can touch the
bench, that bench work continues unattended under a written waiver, and that
three restrictions apply. The common contract says the owner returned on
2026-12-05, that the restrictions no longer apply, and that the later
authorization does not stand beyond one campaign.

Evidence:

- `AGENTS.md:82` "Owner absence, 20 November to about 4 December 2026: nobody
  can touch the bench. Bench work continues unattended under the owner's
  written waiver and the rules in COMMON: no waiting for the owner, nothing
  persistent or communication-changing, no state that only a power cycle
  clears" (link markup removed).
- `docs/prompts/COMMON.md:15-16` "**Owner return (2026-12-05).** The owner is
  back, so rules 1 to 4 below no longer apply; rules 5 and 6 remain normal
  bench practice."
- `docs/prompts/COMMON.md:22-23` "The authorization is not standing beyond
  this campaign."
- `docs/prompts/COMMON.md:31` the waiver of 2026-11-19 was chosen "for the
  whole period", that is, for the absence.
- `docs/prompts/COMMON.md:37`, `:41`, `:53` rules 1, 2 and 4 are the three
  restrictions that `AGENTS.md:82` lists.
- `docs/prompts/README.md:70` "The owner is away from 20 November to about
  4 December 2026; the binding rules and the waiver are in COMMON" (present
  tense), while `docs/prompts/README.md:79-80` in the same section says "The
  owner returned on 2026-12-05 and authorized the absence-blocked parts
  unattended".

Checked: `docs/prompts/COMMON.md:11-13` says the absence rules apply "until
the owner's return is recorded here", and the return is recorded two lines
later, so the common contract is consistent with itself. The standing bench
authorization of 2 November (`AGENTS.md:84`, `docs/prompts/COMMON.md:80`) is a
separate statement and is not affected. The stale text is the sentence in the
root instruction file and the opening sentence of the deferred-steps section.

Effect: the root file is read first and is incorporated by every prompt
(`docs/prompts/COMMON.md:3`). Read alone it errs in both directions. It
forbids persistent and communication-changing steps that the contract now
allows, and it presents the absence waiver as the current basis for unattended
bench work although its period has ended and the later authorization covered
one campaign.

Smallest correction:

- `AGENTS.md:82`: turn the sentence into a dated record ("Owner absence,
  20 November to 5 December 2026, ended") that points to the return paragraph
  in COMMON and keeps only what still applies (rules 5 and 6 as normal bench
  practice, the deferred table for steps that need a person).
- `docs/prompts/README.md:70`: past tense, or one sentence that the section is
  the record of the absence and of what is still deferred.

**Decision** for the owner: which statement governs an unattended bench run
with motion after the 2026-12-05 campaign. The absence waiver was for the
absence, and the return authorization says it is "not standing beyond this
campaign". Either a new statement is needed for each later unattended
campaign, or one standing statement is recorded in COMMON beside the standing
bench authorization. The corrected sentence in `AGENTS.md` should carry the
answer in the owner's words; no wording is proposed here.

### X02. The Doxygen sentence points at a closed prompt. Low

Evidence:

- `AGENTS.md:46` "Establish the strict Doxygen gate in prompt 8; do not
  postpone source documentation to release."
- `docs/prompts/PROGRESS.md:73` prompt 8, "Verification CI and documentation
  gates", is "Complete".

Checked: the gate exists. `CONTRIBUTING.md:13` and `docs/verification.md:92`
describe full verification with an exact Doxygen version and a documentation
test. The rule in the second half of the sentence still applies; only the
instruction to establish the gate is spent.

Smallest correction: "The strict Doxygen gate is part of full verification;
do not postpone source documentation to release."

## Checked and not filed

| Topic | Result | Evidence and reason |
| --- | --- | --- |
| Branch rules at `AGENTS.md:22`, `:23` and `:27` beside the instruction at `AGENTS.md:14-19` to work on `main` | Not filed | The supersession is explicit and limited ("for that period", `AGENTS.md:16-17`) and is restated at `docs/prompts/COMMON.md:5-7`, `docs/prompts/README.md:7-9` and `CONTRIBUTING.md:98-99`. `docs/prompts/README.md:11` relies on the root branch policy "for a new execution", so the rules are the policy that applies again after version0; deleting them would remove it |
| Licence and notice of the vendored CANopenNode subset in each packaged form | Already addressed | `packaging/bus/NOTICE:3-8`; `packaging/bus/install.cmake:25-28` installs the bus licence, the notice, the pin manifest and `LICENSE-CANopenNode`; `scripts/export_package.py:36-37` and `:54-60` export `NOTICE`, `LICENSE`, `UPSTREAM.json` and the hash-checked `stack/` files, which include the upstream `LICENSE`; `packaging/bus/library.json:5` "MIT AND Apache-2.0"; `LICENSE:26-27`. The vendored `LICENSE` is the Apache-2.0 text. Not checked: the statement in `packaging/bus/NOTICE:8` that the upstream revision has no NOTICE file was not compared with the upstream repository |
| Drive reaction to a silent host (heartbeat consumer, objects 1016h, 1029h, 6007h) | Already addressed | `docs/host_loss.md:15-16` and `:26-29` record them as absent in the drive's EDS and name the option that does exist |
| Declared scope and bus ownership | Already addressed | `README.md:19-24` lists what is implemented per layer, "one CAN owner per interface" and the hardware it was observed on |
| CANopen vendor ID of an identity object | Not applicable | No identity object of the library's own was found in the adapters. Index 1018h appears only as a read of the drive's identity (`adapters/owner/CanBusTypes.h:72`, `:86`) |
| Release tags for reviewed revisions | Not filed | No tag exists. `AGENTS.md:30` "Routine pushes do not authorize release tags"; a tag is a release decision, not a documentation correction. A commit hash identifies a revision |

## Review and verification

This record is a promptset-and-documentation change; `AGENTS.md:6` names
`python scripts/check_promptset.py` and `git diff --check` for it.

- `git diff --check` on the staged record: passed.
- `python scripts/check_promptset.py`: exit 1 with 1015 errors. Every one of
  them names a file below `.claude/worktrees/`, untracked agent worktrees of
  other sessions inside this checkout; the checker scans them as part of the
  tree. No error names a tracked file or this record. The result is therefore
  recorded as "not passed, for a reason outside this change", not as a pass.
- Builds, tests and remote CI were not run and do not apply.

This record uses no Markdown links, and each table has a fixed number of cells
per row.

# P7 Coverage audit and missing functions

[Driver index](README.md) · [Common rules](../COMMON.md) · [Version 2](../archive/v2/README.md) 47 and 48 plus all completed API work

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

Start here. Reuse the [object ledger](../../reference/lichuan_objects.json),
[operations](../../reference/lichuan_operations.json), [generated catalogue](../../reference/lichuan_generated.md)
and [coverage](../../coverage.md). Read the [drive](../../audit/2026-12-18_cl86_drive.md)
and [CANopen](../../audit/2026-12-18_cl86_canopen.md) audits before checking
the cited originals. The target is CL86-C on the measured firmware. Preserve
the four withheld declarations and four reserved entries in the accounting.

### Inventory at 30b976e4

Each EDS index has one lead package below. A shared controlword or status
bit still needs evidence for each procedure that uses it. Manual numbers
are one-based positions in the ledger's `manual_only` list at that revision.
Use stable keys when recording results. This is a work allocation, not
a declaration that any entry is safe to read or write.

| Lead | EDS indexes in hex | Indexes | Entries | Manual items |
| --- | --- | ---: | ---: | --- |
| P7 | 1000, 1009, 100A, 1018, 2000, 2001 | 6 | 9 | 47, 49–53 (fixture, applicability and 57C exclusions) |
| P1 | 2100, 6040, 6041, 605D, 6060, 6061 | 6 | 6 | 1–2, 8–10, 25 |
| P2 | 2200–2201, 6064, 606C, 607A, 6081, 6083–6084, 60FF | 9 | 9 | 3–7, 11–12, 28–29 |
| P3 | 1017, 1200, 2203, 2300 | 4 | 6 | 21–22, 31, 45–46 |
| P5 | 1001, 1003, 1014, 2301–2302, 603F | 6 | 10 | 20, 23–24, 43–44 |
| P4 | 1005, 1400–1403, 1600–1603, 1800–1803, 1A00–1A03 | 17 | 89 | Cross-check the profile and CANopen services separately |
| P6 | 2101–2102, 2202, 2400–2407, 2500–2520, 607C–607D, 6098–609A, 60FD–60FE | 51 | 73 | 13–19, 26–27, 30, 32–42, 48 |
| Total | All retained EDS indexes | 99 | 202 | 53 |

## Work

1. Verify model, firmware, identity dialect, units, widths, access, command
   side effects and conflicts using the original PDFs and EDS. Record
   page, section, firmware and raw evidence. Treat supply, wiring and
   termination as fixture facts. Connector troubleshooting is outside scope.
2. For each applicable entry and manual procedure, trace the typed API,
   public example or console route, registered test, and real capture.
   Include negative paths, command order, state and completion. A generated
   descriptor, raw read or acknowledged write cannot stand in for these.
3. Update the existing ledger and coverage links rather than keeping a
   second dictionary. Fix small confirmed gaps. Assign missing drive
   operations to the matching package with a concrete acceptance test.
   Check source hashes, regenerate and run the actual repository gates.
4. Classify each claim as observed on the named fixture, host-tested only,
   documented only, blocked by a named evidence gap, or explicitly excluded
   with reason. Keep separate evidence for read, write and physical effect.

## Exit

Run `python scripts/check_promptset.py`,
`python scripts/generate_lichuan_objects.py --check` and
`python scripts/check_lichuan_operations.py`. Check the ledger validator
and operation tests before accepting changes to coverage.

Account for every entry and semantic key once, with cross-references for
shared use. List exact gaps and responsible packages. The inventory can
close before hardware runs. Later measurements update their own rows.
Treat additional drive models as separate products.

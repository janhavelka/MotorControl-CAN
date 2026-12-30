#!/usr/bin/env python3
"""Plan, rehearse, replay or explicitly attend the CL86-C campaign."""

import argparse
import json
import sys
from pathlib import Path

if __name__ == "__main__":
    sys.dont_write_bytecode = True
from check_promptset import HOST_STEPS, check_plan


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--plan", action="store_true", help="List all trial groups and instruments")
    mode.add_argument("--preflight", action="store_true", help="Require every host exit")
    mode.add_argument("--rehearse", action="store_true", help="Synthetic instruments only")
    mode.add_argument("--replay", type=Path, help="Recheck saved evidence without initiating work")
    mode.add_argument("--attended", type=Path, metavar="FREEZE", help="Require the independent handoff and attendance")
    parser.add_argument("--review", type=Path)
    parser.add_argument("--pin", help="Independently supplied SHA-256 of the review file")
    parser.add_argument("--out", type=Path, help="New run directory")
    args = parser.parse_args(argv)
    if bool(args.out) != bool(args.rehearse or args.attended):
        parser.error("--out required only with --rehearse or --attended")
    if any(bool(item) != bool(args.attended) for item in (args.review, args.pin)):
        parser.error("--review and --pin required only with --attended")
    result, cases, progress = check_plan()
    if not result["passed"]:
        print(json.dumps({"offline": True, "errors": result["errors"]}, indent=2))
        return 1

    pending = {key: progress[key][1] for key in HOST_STEPS if progress[key][1] != "COMPLETE"}
    if args.attended and pending:
        print(json.dumps({"offline": True, "pending_host": pending}))
        return 2
    if args.rehearse or args.attended or args.replay:
        import hil_campaign as campaign
        try:
            if args.rehearse:
                from hil_rehearsal import Fake, candidate
                plan = candidate(cases, campaign.git("rev-parse", "HEAD"))
                report = campaign.execute(plan, cases, args.out, Fake(plan, args.out), {"synthetic": True})
            elif args.replay:
                report = campaign.replay(args.replay, cases)
            else:
                report = campaign.attended(args, cases, pending)
        except (Exception, KeyboardInterrupt, SystemExit) as exc:
            print(json.dumps({"inhibited": True, "error": str(exc) or type(exc).__name__}))
            return 1
        print(json.dumps({k: v for k, v in report.items() if k != "procedures"}, indent=2))
        return 0 if report["status"] == "recorded" else 1
    summary = {
        "assignment": "30_hil.md",
        "offline": True,
        "scope": "Planning and host exits only. No live execution or admission.",
        "pending_host": pending,
        "case_count": len(cases),
        "trial_groups": sum(len(case["trials"]) for case in cases),
    }
    if args.plan:
        from hil_plan import inventory
        summary["procedures"] = inventory(cases)
        summary["cases"] = [{
            "id": case["id"], "package": case["legacy_id"], "specification": case["file"],
            "host": case["host"], "state": progress[case["id"]][1],
            "report": "docs/reports/" + case["legacy_id"] + ".md", "trials": case["trials"],
        } for case in cases]
    print(json.dumps(summary, indent=2))
    return 2 if args.preflight and pending else 0


if __name__ == "__main__":
    sys.exit(main())

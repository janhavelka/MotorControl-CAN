#!/usr/bin/env python3
"""Inspect the CL86-C qualification campaign offline. No hardware access."""

import argparse
import json
import sys

if __name__ == "__main__":
    sys.dont_write_bytecode = True
from check_promptset import HOST_STEPS, check_plan


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--plan", action="store_true", help="List all trial groups and instruments")
    mode.add_argument("--preflight", action="store_true", help="Require every host exit")
    args = parser.parse_args(argv)
    result, cases, progress = check_plan()
    if not result["passed"]:
        print(json.dumps({"offline": True, "errors": result["errors"]}, indent=2))
        return 1

    pending = {key: progress[key][1] for key in HOST_STEPS if progress[key][1] != "COMPLETE"}
    summary = {
        "assignment": "30_hil.md",
        "offline": True,
        "scope": "Planning and host exits only. No live execution or admission.",
        "pending_host": pending,
        "case_count": len(cases),
        "trial_groups": sum(len(case["trials"]) for case in cases),
    }
    if args.plan:
        summary["cases"] = [{
            "id": case["id"], "package": case["legacy_id"], "specification": case["file"],
            "host": case["host"], "state": progress[case["id"]][1],
            "report": "docs/reports/" + case["legacy_id"] + ".md", "trials": case["trials"],
        } for case in cases]
    print(json.dumps(summary, indent=2))
    return 2 if args.preflight and pending else 0


if __name__ == "__main__":
    sys.exit(main())

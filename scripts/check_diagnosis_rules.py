#!/usr/bin/env python3
"""Checks runners/diagnosis-rules.json, the session classifier's rules (launcher/src/core/Diagnosis).

Beside its schema (diagnosis-rules.schema.json, when the jsonschema package is there) it checks what a
schema cannot: ids are unique, every "matches" pattern compiles, every rule has a source to cite, and
the last rules leave no category the launcher shows a text for without a rule. Exit 0 when it passes,
1 with each problem named, 2 when the file cannot be read. Stdlib only, except the optional schema check.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RULES = ROOT / "runners" / "diagnosis-rules.json"
SCHEMA = ROOT / "runners" / "diagnosis-rules.schema.json"

CATEGORIES = {"deviceLost", "outOfVram", "outOfRam", "gameCrash", "larpCrash", "modCrash", "experimental", "cleanExit"}
FACTS = {"endedBy", "exitCode", "runSeconds", "crashModule", "crashModuleIsMod", "crashCode", "stackModules",
         "heapAtDefault", "shaderHeapMiB", "deviceRemovedLine", "vramNearLimit", "ramFreeMinMb", "riskyOn",
         "modsLoaded", "modMenuAction", "gpuVendor"}
OPS = {"eq", "ne", "in", "matches", "lt", "gte"}


def _check_group(group, rule: str, problems: list[str]) -> None:
    if not isinstance(group, dict) or not group:
        problems.append(f"rule {rule}: an empty or broken group")
        return
    for key, tests in group.items():
        if key not in ("all", "any") or not isinstance(tests, list):
            problems.append(f"rule {rule}: a group holds lists under all/any only, not {key!r}")
            continue
        for t in tests:
            if not isinstance(t, dict):
                problems.append(f"rule {rule}: a test that is not an object")
            elif "fact" not in t:
                _check_group(t, rule, problems)
            else:
                if t["fact"] not in FACTS:
                    problems.append(f"rule {rule}: unknown fact {t['fact']!r}")
                ops = [k for k in t if k != "fact"]
                if len(ops) != 1 or ops[0] not in OPS:
                    problems.append(f"rule {rule}: a test on {t['fact']} needs exactly one of {sorted(OPS)}")
                elif ops[0] == "matches":
                    try:
                        re.compile(t["matches"])
                    except re.error as e:
                        problems.append(f"rule {rule}: the pattern {t['matches']!r} does not compile ({e})")


def check(doc) -> list[str]:
    problems: list[str] = []
    if not isinstance(doc, dict) or doc.get("version") != 1 or not isinstance(doc.get("rules"), list):
        return ["not a version 1 rules file with a list of rules"]
    seen: set[str] = set()
    covered: set[str] = set()
    for r in doc["rules"]:
        rid = r.get("id", "?")
        if rid in seen:
            problems.append(f"rule {rid}: the id is used twice")
        seen.add(rid)
        if r.get("category") not in CATEGORIES:
            problems.append(f"rule {rid}: unknown category {r.get('category')!r}")
        else:
            covered.add(r["category"])
        if r.get("certainty") not in ("sure", "possible"):
            problems.append(f"rule {rid}: certainty is 'sure' or 'possible'")
        if len(str(r.get("source", ""))) < 10:
            problems.append(f"rule {rid}: no source")
        _check_group(r.get("when"), rid, problems)
    for c in sorted(CATEGORIES - covered):
        problems.append(f"no rule names the category {c}")
    return problems


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("path", nargs="?", default=str(RULES))
    args = ap.parse_args(argv)
    try:
        doc = json.loads(Path(args.path).read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        print(f"cannot read {args.path}: {e}")
        return 2
    problems = check(doc)
    try:
        from jsonschema import Draft202012Validator
    except ImportError:
        Draft202012Validator = None
    if Draft202012Validator is not None:
        schema = json.loads(SCHEMA.read_text(encoding="utf-8"))
        problems += [f"schema: {e.message}" for e in Draft202012Validator(schema).iter_errors(doc)]
    for p in problems:
        print(p)
    if not problems:
        print(f"{args.path}: {len(doc['rules'])} rules, all fine")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())

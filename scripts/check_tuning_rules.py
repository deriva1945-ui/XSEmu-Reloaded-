#!/usr/bin/env python3
"""Checks runners/tuning-rules.json, the settings proposals of Analyze my PC (launcher/src/core/TuningRules).

Beside its schema (tuning-rules.schema.json, when the jsonschema package is there) it checks what a
schema cannot: ids are unique, every fact and test is one the launcher knows, every "matches" pattern
compiles, every change names an option, setting or setup step a runner of runners/catalog.json has (or
a console, an app setting or a computed value the launcher knows), every rule cites a source and says
why, and advice is never applied by a preset. Exit 0 when it passes, 1 with each problem named, 2 when
a file cannot be read. Stdlib only, except the optional schema check.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RULES = ROOT / "runners" / "tuning-rules.json"
SCHEMA = ROOT / "runners" / "tuning-rules.schema.json"
CATALOG = ROOT / "runners" / "catalog.json"

# TuningRules::facts: what "Analyze my PC", the hardware, the game's overrides and its last reports say
FACTS = {"gpuVendor", "vramGiB", "ramGiB", "displayWidth", "displayHeight", "refreshHz", "hdr", "nvidiaProfile",
         "hags", "gameMode", "powerSaver", "ramBelowRated", "diskFreeGiB", "diskHdd", "barAutoHide", "console",
         "resolutionAboveDisplay", "fpsSessions", "fpsLowRatio", "frameRateTarget"}
FACT_PREFIXES = ("option.", "setting.")
OPS = {"eq", "ne", "in", "matches", "lt", "gte"}
KINDS = {"option", "setting", "console", "step", "app", "advice"}
CONSOLES = {"lockhart", "anaconda"}
APP_KEYS = {"windowBarAutoHide"}
COMPUTED = {"$fitDisplay", "$fpsFit", "$seriesXFit"}
PRESETS = {"stable", "balanced", "quality"}


def catalog_keys(catalog) -> dict[str, set[str]]:
    keys = {"options": set(), "settings": set(), "setup": set()}
    for r in catalog.get("runners", []):
        for kind in keys:
            for item in r.get(kind, []):
                k = item.get("key") or item.get("id")
                if k:
                    keys[kind].add(k)
    return keys


def _check_group(group, rule: str, known: dict[str, set[str]], problems: list[str]) -> None:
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
                _check_group(t, rule, known, problems)
            else:
                fact = str(t["fact"])
                if fact.startswith("option."):
                    if fact[7:] not in known["options"]:
                        problems.append(f"rule {rule}: no runner has the option {fact[7:]!r}")
                elif fact.startswith("setting."):
                    if fact[8:] not in known["settings"]:
                        problems.append(f"rule {rule}: no runner has the setting {fact[8:]!r}")
                elif fact not in FACTS:
                    problems.append(f"rule {rule}: unknown fact {fact!r}")
                ops = [k for k in t if k != "fact"]
                if len(ops) != 1 or ops[0] not in OPS:
                    problems.append(f"rule {rule}: a test on {fact} needs exactly one of {sorted(OPS)}")
                elif ops[0] == "matches":
                    try:
                        re.compile(t["matches"])
                    except re.error as e:
                        problems.append(f"rule {rule}: the pattern {t['matches']!r} does not compile ({e})")


def _check_change(r, rid: str, known: dict[str, set[str]], problems: list[str]) -> None:
    change = r.get("change")
    if not isinstance(change, dict) or change.get("kind") not in KINDS:
        problems.append(f"rule {rid}: a change needs a kind among {sorted(KINDS)}")
        return
    kind = change["kind"]
    key = change.get("key")
    value = change.get("value")
    if isinstance(value, str) and value.startswith("$") and value not in COMPUTED:
        problems.append(f"rule {rid}: unknown computed value {value!r}")
    if kind == "option":
        if key not in known["options"]:
            problems.append(f"rule {rid}: no runner has the option {key!r}")
        if not isinstance(value, bool):
            problems.append(f"rule {rid}: an option is switched on or off (true or false)")
    elif kind == "setting":
        if key not in known["settings"]:
            problems.append(f"rule {rid}: no runner has the setting {key!r}")
        if not isinstance(value, str):
            problems.append(f"rule {rid}: a setting's value is a string")
    elif kind == "step":
        if key not in known["setup"]:
            problems.append(f"rule {rid}: no runner has the setup step {key!r}")
    elif kind == "console":
        if value not in CONSOLES:
            problems.append(f"rule {rid}: the console is one of {sorted(CONSOLES)}")
    elif kind == "app":
        if key not in APP_KEYS:
            problems.append(f"rule {rid}: unknown app setting {key!r}")
        if not str(r.get("label", "")).strip():
            problems.append(f"rule {rid}: an app setting's change needs a label to show")
    elif kind == "advice":
        if r.get("presets") or r.get("recommended"):
            problems.append(f"rule {rid}: advice changes nothing, so no preset or recommendation applies it")
        if not str(r.get("label", "")).strip():
            problems.append(f"rule {rid}: advice needs a label to show")


def check(doc, catalog) -> list[str]:
    problems: list[str] = []
    if not isinstance(doc, dict) or doc.get("version") != 1 or not isinstance(doc.get("rules"), list):
        return ["not a version 1 rules file with a list of rules"]
    known = catalog_keys(catalog)
    seen: set[str] = set()
    for r in doc["rules"]:
        rid = r.get("id", "?")
        if rid in seen:
            problems.append(f"rule {rid}: the id is used twice")
        seen.add(rid)
        if not isinstance(r.get("revision"), int) or r["revision"] < 1:
            problems.append(f"rule {rid}: revision is a whole number from 1")
        if r.get("certainty") not in ("sure", "possible"):
            problems.append(f"rule {rid}: certainty is 'sure' or 'possible'")
        if r.get("risk") not in ("low", "medium", "high"):
            problems.append(f"rule {rid}: risk is 'low', 'medium' or 'high'")
        if len(str(r.get("source", ""))) < 10:
            problems.append(f"rule {rid}: no source")
        if len(str(r.get("why", ""))) < 10:
            problems.append(f"rule {rid}: no reason to show (why)")
        presets = r.get("presets", [])
        if not isinstance(presets, list) or any(p not in PRESETS for p in presets):
            problems.append(f"rule {rid}: presets are among {sorted(PRESETS)}")
        if r.get("risk") == "high" and presets:
            problems.append(f"rule {rid}: a high-risk change is never in a preset")
        _check_group(r.get("when"), rid, known, problems)
        _check_change(r, rid, known, problems)
    return problems


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("path", nargs="?", default=str(RULES))
    ap.add_argument("--catalog", default=str(CATALOG))
    args = ap.parse_args(argv)
    try:
        doc = json.loads(Path(args.path).read_text(encoding="utf-8"))
        catalog = json.loads(Path(args.catalog).read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        print(f"cannot read the rules or the catalog: {e}")
        return 2
    problems = check(doc, catalog)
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

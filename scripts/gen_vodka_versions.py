#!/usr/bin/env python3
"""Builds runners/vodka-versions.json: what the launcher knows about VODKA versions, from data the
repository already holds. Nothing is downloaded and no network is used.

  - asset: the pinned release's zip and its sha256 (runners/catalog.json, assetSha256);
  - fetchSha256: the sha256 of every runtime file the pinned release brings in (the catalog's
    fetches), and fetchLists: the sha256 of the files that list them (fileSha256);
  - cacheEpochs: the versions where VODKA's own CHANGELOG says its shader cache is rebuilt, so the
    launcher can say whether going from one version to another keeps the cache;
  - minVersion: the oldest version VODKA's own launcher offers;
  - settings: the keys of the game's settings.ini that have a LARP_* variable the launcher sets,
    from VODKA 0.9.1's own settings.ini (its comments name the variable and the values);
  - keys: every key of that settings.ini with the values its comment lists, and for the [picture] ones
    its label (the comment's first words). The text is scripts/data/vodka-settings-template.ini, a copy of
    the file VODKA 0.9.1 writes with every value at `default`, made from its source (game_settings.rs and
    panels.rs). A key with no comment is left out, and so are the ones in NOT_INSTALLED; descriptions
    are not kept, so the launcher shows nothing VODKA did not say.

Versions other than the pinned one are not listed: their sha256 lists are not in the repository, so
they stay empty (the launcher installs another version with the pin's runtimes and refuses it when
the file that lists them differs). `python -I scripts/gen_vodka_versions.py` writes the file,
`--check` compares it with the catalog.
"""

import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CATALOG = os.path.join(HERE, "..", "runners", "catalog.json")
OUT = os.path.join(HERE, "..", "runners", "vodka-versions.json")
TEMPLATE = os.path.join(HERE, "data", "vodka-settings-template.ini")

MIN_VERSION = "0.4.15"
CACHE_EPOCHS = ["0.5.0", "0.5.5", "0.7.0", "0.7.1", "0.7.2", "0.7.7"]  # 0.9.0 translates again only what changed: the cache is kept
SETTINGS_SINCE = "0.7.2"
SETTINGS = [
    {"variable": "LARP_FRAME_RATE", "file": "settings.ini", "section": "picture", "key": "frame_rate",
     "values": ["20", "30", "40", "60", "120"]},
]
# Settings that do nothing without files the launcher does not fetch (the DLSS neural rendering models and
# nvngx_latewarp.dll): not shown until the catalog's fetches bring them in
NOT_INSTALLED = ("neural_rendering", "frame_warp")


def parse_template(text):
    """[{key, section, label (picture only), values}] in file order, from VODKA's commented settings.ini."""
    keys, section, comment = [], "", []
    for line in text.replace("\r\n", "\n").split("\n"):
        if line.startswith("["):
            section, comment = line.strip()[1:-1], []
        elif line.startswith(";"):
            comment.append(line[1:].strip())
        elif re.match(r"\w+\s*=", line):
            key = re.match(r"(\w+)", line).group(1)
            if key.startswith(NOT_INSTALLED):
                pass
            elif len(comment) >= 2 and comment[1].startswith("Values:"):
                listed = re.split(r"\.\s", comment[1][len("Values:"):].strip(), maxsplit=1)[0]
                values = [v.strip() for v in listed.rstrip(".").split(",") if v.strip()]
                if any(" to " in v for v in values):
                    values = []  # a range, not a list: shown as it is, not edited
                entry = {"key": key, "section": section, "values": values}
                if section == "picture":
                    entry["label"] = comment[0].split(". ")[0].rstrip(".")
                keys.append(entry)
            comment = []
        elif not line.strip():
            comment = []
    return keys


def build(catalog, template=""):
    runner = next((r for r in catalog["runners"] if r.get("id") == "vodka"), None)
    if runner is None:
        raise SystemExit("runners/catalog.json has no vodka entry")
    tag = runner["releaseTag"]
    listed = runner.get("fetchLists", [])
    hashes = runner.get("fileSha256", {})
    fetch_sha = sorted({f["sha256"] for f in runner.get("fetches", []) if f.get("sha256")})
    return {
        "source": "runners/catalog.json (scripts/gen_vodka_versions.py)",
        "minVersion": MIN_VERSION,
        "cacheEpochs": CACHE_EPOCHS,
        "settingsSince": SETTINGS_SINCE,
        "settings": SETTINGS,
        "keys": parse_template(template),
        "versions": {
            tag: {
                "asset": {"name": runner["assetName"], "sha256": runner["assetSha256"]},
                "fetchLists": {p: hashes[p] for p in listed if p in hashes},
                "fetchSha256": fetch_sha,
            }
        },
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="compare with runners/vodka-versions.json")
    ap.add_argument("--catalog", default=CATALOG)
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--template", default=TEMPLATE)
    args = ap.parse_args()
    with open(args.template, encoding="utf-8") as t:
        template = t.read()
    with open(args.catalog, encoding="utf-8") as f:
        text = json.dumps(build(json.load(f), template), indent=2, ensure_ascii=False) + "\n"
    if args.check:
        with open(args.out, encoding="utf-8") as f:
            same = f.read() == text
        print("up to date" if same else "differs")
        return 0 if same else 1
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("written", args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())

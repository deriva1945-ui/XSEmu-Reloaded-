#!/usr/bin/env python3
"""Fills launcher/i18n/<code>.json from a TSV (first column the English text, one column per code).

es-mx takes the es column with a few Mexican Spanish word swaps unless the TSV has its own column.
Only texts the launcher still uses are written; a non-empty translation already in a file is kept
unless --overwrite is given.

  python scripts/i18n_apply_tsv.py scripts/i18n_data/short.tsv [--overwrite]
"""
from __future__ import annotations

import csv
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
I18N = ROOT / "launcher" / "i18n"
MX = [("ratón", "mouse"), ("Ratón", "Mouse"), ("Mando", "Control"), ("mando", "control"),
      ("Ajustes", "Configuración"), ("vídeos", "videos"), ("este PC", "esta PC"), ("Este PC", "Esta PC"),
      ("inténtalo", "inténtalo"), ("Pulsar", "Presionar"), ("pulsar", "presionar"), ("pulsa", "presiona"), ("Pulsa", "Presiona"),
      ("ordenador", "computadora"), ("Ordenador", "Computadora")]


def mexican(text: str) -> str:
    for a, b in MX:
        text = text.replace(a, b)
    return text


def main(argv: list[str]) -> int:
    overwrite = "--overwrite" in argv
    path = Path([a for a in argv if not a.startswith("--")][0])
    rows = list(csv.reader(path.open(encoding="utf-8"), delimiter="\t", quoting=csv.QUOTE_NONE))
    head, body = rows[0], rows[1:]
    cols = {code: i for i, code in enumerate(head)}
    if "es" in cols and "es-mx" not in cols:
        cols["es-mx"] = None
    unknown = 0
    for code, idx in cols.items():
        if code == "en":
            continue
        file = I18N / f"{code}.json"
        data = json.loads(file.read_text(encoding="utf-8"))
        for row in body:
            if len(row) != len(head):
                raise SystemExit(f"bad row ({len(row)} cols): {row[0]!r}")
            key = row[0]
            if key not in data:
                if code == "es":
                    print(f"not used by the launcher: {key!r}")
                    unknown += 1
                continue
            value = mexican(row[cols["es"]]) if idx is None else row[idx]
            if value and (overwrite or not data[key]):
                data[key] = value
        file.write_text(json.dumps(data, ensure_ascii=False, indent=1) + "\n", encoding="utf-8", newline="\n")
    print(f"applied {len(body)} rows; {unknown} not used")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

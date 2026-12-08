#!/usr/bin/env python3
"""XSEmu Reloaded: fills launcher/i18n/<code>.json from translation blocks.

A list file holds one English text per line (a newline inside a text written as \\n). A blocks file
holds, for line N of that list:

    #N
    es: ...
    fr: ...
    (one line per language: es fr de it pt pl ru ja ko zh tw)

pt is pt-br, zh is zh-hans, tw is zh-hant; es-mx is made from es (scripts/i18n_apply_tsv.py's
mexican()). A text already translated is kept unless --overwrite.

  python scripts/i18n_apply_blocks.py <list.txt> <blocks.txt> [more blocks...] [--overwrite]
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from i18n_apply_tsv import mexican  # noqa: E402

I18N = Path(__file__).resolve().parent.parent / "launcher" / "i18n"
SHORT = {"es": "es", "fr": "fr", "de": "de", "it": "it", "pt": "pt-br", "pl": "pl", "ru": "ru",
         "ja": "ja", "ko": "ko", "zh": "zh-hans", "tw": "zh-hant"}


def parse(path: Path) -> dict[int, dict[str, str]]:
    blocks: dict[int, dict[str, str]] = {}
    current: dict[str, str] | None = None
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.rstrip()
        if not line:
            continue
        m = re.fullmatch(r"#(\d+)", line)
        if m:
            current = blocks.setdefault(int(m.group(1)), {})
            continue
        m = re.fullmatch(r"([a-z]{2}):\s?(.*)", line)
        if not m or current is None or m.group(1) not in SHORT:
            raise SystemExit(f"{path}: cannot read line: {line[:80]}")
        current[SHORT[m.group(1)]] = m.group(2).replace("\\n", "\n")
    return blocks


def main(argv: list[str]) -> int:
    overwrite = "--overwrite" in argv
    args = [a for a in argv if a != "--overwrite"]
    texts = [t.replace("\\n", "\n") for t in Path(args[0]).read_text(encoding="utf-8").splitlines()]
    files = {code: json.loads((I18N / f"{code}.json").read_text(encoding="utf-8"))
             for code in list(SHORT.values()) + ["es-mx"]}
    filled = 0
    for blocks_path in args[1:]:
        for index, langs in parse(Path(blocks_path)).items():
            key = texts[index - 1]
            if "es" in langs:
                langs = dict(langs, **{"es-mx": mexican(langs["es"])})
            for code, text in langs.items():
                data = files[code]
                if key not in data:
                    print(f"not a launcher text any more: {key[:60]!r}")
                    break
                for p in re.findall(r"%\d", key):
                    if p not in text:
                        raise SystemExit(f"#{index} {code}: {p} missing in {text!r}")
                if overwrite or not data[key]:
                    data[key] = text
                    filled += 1
    for code, data in files.items():
        (I18N / f"{code}.json").write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"{filled} translations written")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

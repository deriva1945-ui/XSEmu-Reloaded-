#!/usr/bin/env python3
"""XSEmu Reloaded: keeps launcher/i18n/<code>.json in step with the texts the launcher translates.

It collects every English text that goes through the language in use:
  - XT("...") anywhere in launcher/src,
  - the Settings rows, group captions and section headings (SettingsKit translates them centrally),
  - the Settings sub-navigation names (SettingsPage.cpp),
  - the runner list's texts people read (runners/catalog.json: summary, note, options, settings and
    setup steps; RunnerCatalog translates them as it reads them),
  - the settings proposals' texts (runners/tuning-rules.json: label and why; TuningRules translates them).

Each language file maps the English text to its translation; "" means not translated yet (the
launcher then shows English). Existing translations are kept, texts no longer used are dropped, and
new ones are added empty. en.json lists every text with itself as its value.

  python scripts/i18n_sync.py            # rewrite the files
  python scripts/i18n_sync.py --check    # exit 1 when a file is out of step (CI)
  python scripts/i18n_sync.py --report   # how much of each language is translated
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "launcher" / "src"
I18N = ROOT / "launcher" / "i18n"
CATALOG = ROOT / "runners" / "catalog.json"
TUNING_RULES = ROOT / "runners" / "tuning-rules.json"
VODKA_VERSIONS = ROOT / "runners" / "vodka-versions.json"
CODES = ["es", "es-mx", "en", "fr", "de", "it", "pt-br", "pl", "ru", "ja", "ko", "zh-hans", "zh-hant"]

STRING = r'"((?:[^"\\]|\\.)*)"'
LIT = r'QStringLiteral\(\s*' + STRING + r'\s*\)'
XT_RE = re.compile(r'\bXT\(\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\)')  # one literal, or adjacent ones
SETTINGS_CALLS = re.compile(r'\b(?:sec\.(?:row|caps)|makeSection|SettingsKit::makeSection)\(\s*' + LIT + r'(?:\s*,\s*' + LIT + r')?')
SETHELP = re.compile(r'->setHelp\(\s*' + LIT)


ESCAPES = {"n": "\n", "t": "\t", '"': '"', "\\": "\\", "'": "'", "r": "\r"}


def unescape(text: str) -> str:
    """A C++ string literal's text as the program sees it (UTF-8 source, \\uXXXX and simple escapes)."""
    def one(m: re.Match[str]) -> str:
        esc = m.group(1)
        if esc[0] in "uUx" and len(esc) > 1:
            return chr(int(esc[1:], 16))
        return ESCAPES.get(esc, esc)
    return re.sub(r'\\(u[0-9A-Fa-f]{4}|U[0-9A-Fa-f]{8}|x[0-9A-Fa-f]{2}|.)', one, text)


def collect() -> list[str]:
    found: dict[str, None] = {}

    def add(text: str | None, raw: bool = False) -> None:
        if text:
            found.setdefault(text if raw else unescape(text), None)

    for path in sorted(SRC.rglob("*.cpp")) + sorted(SRC.rglob("*.h")):
        if path.name in ("DevLever.cpp", "DevFixtures.cpp", "Language.h"):
            continue
        source = path.read_text(encoding="utf-8")
        for m in XT_RE.finditer(source):
            add("".join(re.findall(STRING, m.group(1))))
        if "pages" in path.parts and "settings" in path.parts:
            for m in SETTINGS_CALLS.finditer(source):
                add(m.group(1))
                add(m.group(2))
            for m in SETHELP.finditer(source):
                add(m.group(1))
        if path.name == "SettingsPage.cpp":
            names = re.search(r'QStringList names = \{(.*?)\};', source, re.S)
            if names:
                for m in re.finditer(LIT, names.group(1)):
                    add(m.group(1))
            linux = re.search(r'names << ' + LIT, source)
            if linux:
                add(linux.group(1))

    catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
    for runner in catalog.get("runners", []):
        for key in ("summary", "note", "recommendWhy", "withdrawn"):
            add(runner.get(key, ""), raw=True)
        for group in ("options", "settings", "setup"):
            for item in runner.get(group, []):
                for key in ("label", "description", "action", "undoAction"):
                    add(item.get(key, ""), raw=True)
                # XSEmu Reloaded: a setting's choices that are words (not values such as 512 or auto)
                for choice in item.get("choices", []):
                    label = choice.get("label", "")
                    if " " in label or label in ("Default", "On", "Off", "Auto"):
                        add(label, raw=True)
                # XSEmu Reloaded: what Default comes to, as Game settings shows it (RunnerCatalog's
                # defaultChoiceText): "Default (off)" gives "off" when it is words
                first = (item.get("choices") or [{}])[0].get("label", "")
                if first.startswith("Default (") and first.endswith(")"):
                    first = first[len("Default ("):-1]
                if first != "Default" and re.search(r"[A-Za-z]{2}|'", first):
                    add(first, raw=True)
        # XSEmu Reloaded: what each of the runner's own keys does (its page lists them)
        for key in runner.get("keys", []):
            add(key.get("action", ""), raw=True)
        for channel in runner.get("channels", []):
            add(channel.get("label", ""), raw=True)
    # XSEmu Reloaded, plan 5: what Analyze my PC proposes, and why
    if TUNING_RULES.exists():
        for rule in json.loads(TUNING_RULES.read_text(encoding="utf-8")).get("rules", []):
            for key in ("label", "why"):
                add(rule.get(key, ""), raw=True)
    # XSEmu Reloaded, block 3: the labels VODKA gives its own settings (VodkaVersions::keys)
    if VODKA_VERSIONS.exists():
        for key in json.loads(VODKA_VERSIONS.read_text(encoding="utf-8")).get("keys", []):
            add(key.get("label", ""), raw=True)
    return list(found)


def load(code: str) -> dict[str, str]:
    path = I18N / f"{code}.json"
    if not path.exists():
        return {}
    return json.loads(path.read_text(encoding="utf-8"))


def render(texts: list[str], code: str, old: dict[str, str]) -> str:
    out = {"@language": code, "@note": "English text -> translation. Empty: not translated yet (shown in English). scripts/i18n_sync.py keeps the keys."}
    for text in texts:
        out[text] = text if code == "en" else old.get(text, "")
    return json.dumps(out, ensure_ascii=False, indent=1) + "\n"


def main(argv: list[str]) -> int:
    texts = collect()
    check = "--check" in argv
    report = "--report" in argv
    stale = []
    for code in CODES:
        old = load(code)
        new = render(texts, code, old)
        path = I18N / f"{code}.json"
        if report and code != "en":
            done = sum(1 for t in texts if old.get(t))
            print(f"{code:8} {done:5}/{len(texts)}  {100 * done // max(1, len(texts))}%")
        if path.exists() and path.read_text(encoding="utf-8") == new:
            continue
        stale.append(code)
        if not check and not report:
            path.write_text(new, encoding="utf-8", newline="\n")
    # a text that ends in a space is followed by another one: the translation keeps it (Japanese and Chinese
    # write none)
    glued = [f"{code}: {t!r}" for code in CODES if code not in ("en", "ja", "zh-hans", "zh-hant") for t in texts
             if t.endswith(" ") and load(code).get(t, " ")[-1:] not in ("", " ")] if check else []
    if glued:
        print("the space at the end is missing in " + "; ".join(glued))
        return 1
    if check and stale:
        print("out of step: " + ", ".join(stale) + " (run scripts/i18n_sync.py)")
        return 1
    if not check and not report:
        print(f"{len(texts)} texts; rewrote: {', '.join(stale) or 'nothing'}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

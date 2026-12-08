#!/usr/bin/env python3
"""XSEmu Reloaded: wraps the English texts people see in XT() so the language in use translates them.

A QStringLiteral("...") becomes XT("...") when it reads like a sentence or a label (it starts with a
capital letter, a digit or %N and holds a lowercase letter) and nothing on its line says it is a key,
a path, an icon or a setting. Files that only hold keys or parse runner output are left alone.

  python scripts/i18n_wrap.py            # rewrite the files
  python scripts/i18n_wrap.py --dry-run  # list what would change
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "launcher" / "src"

DIRS = ["pages", "shell", "widgets"]
CORE_FILES = [
    "core/RunnerInstall.cpp", "core/RunnerManager.cpp", "core/UpdateService.cpp", "core/RunnerSetup.cpp",
    "core/SaveTransfer.cpp", "core/SaveArchive.cpp", "core/SaveImport.cpp", "core/ModLibrary.cpp",
    "core/ModDeploy.cpp", "core/EmulatorController.cpp", "core/WarmupController.cpp", "core/CustomRunner.cpp",
    "core/SettingsProfile.cpp", "core/GameOverrides.cpp",
]
SKIP = {"DevLever.cpp", "DevFixtures.cpp", "Icon.cpp"}

LIT = re.compile(r'QStringLiteral\(\s*"((?:[^"\\]|\\.)*)"\s*\)(?!\s*")')
TEXT = re.compile(r'^(?:[A-Z0-9]|%\d|\\u201C)')
BAD_TEXT = re.compile(r'[/\\]{1}(?!u20|u00|n)|^[A-Z0-9_]+$|::|\.(?:exe|json|toml|ini|zip|dll|asi|txt|cfg|log|png|svg)\b|^https?:|^[A-Z]:|\{\w+\}')
BAD_LINE = re.compile(
    r'setObjectName|setProperty|QSettings|\.value\(|\.contains\(|\.insert\(|startsWith|endsWith|'
    r'==|!=|QLatin1String\(|qputenv|qgetenv|environment|Q_DECLARE|static_assert|#|indexOf|\.remove\(|'
    r'QRegularExpression|\["|\.split\(|qWarning|qDebug|qInfo|qCritical|setStyleSheet|fromUtf8|toLower')


def wrap(source: str, found: list[str], core: bool = False) -> str:
    out = []
    for line in source.splitlines(keepends=True):
        stripped = line.lstrip()
        if stripped.startswith("//") or BAD_LINE.search(line):
            out.append(line)
            continue

        def repl(m: re.Match[str]) -> str:
            text = m.group(1)
            if not TEXT.match(text) or not re.search(r'[a-z]', text) or BAD_TEXT.search(text):
                return m.group(0)
            if core and " " not in text:  # core code also holds names: only sentences there
                return m.group(0)
            found.append(text)
            return 'XT("' + text + '")'

        out.append(LIT.sub(repl, line))
    return "".join(out)


def add_include(source: str, path: Path) -> str:
    if '"core/Language.h"' in source or "XT(" not in source:
        return source
    lines = source.splitlines(keepends=True)
    for i, line in enumerate(lines):
        if line.startswith("#include"):
            # after the file's own header, the first include
            lines.insert(i + 1, '#include "core/Language.h"\n')
            return "".join(lines)
    return '#include "core/Language.h"\n' + source


def main() -> int:
    dry = "--dry-run" in sys.argv
    files = [p for d in DIRS for p in sorted((SRC / d).rglob("*.cpp"))] + [SRC / f for f in CORE_FILES]
    total: list[str] = []
    for path in files:
        if path.name in SKIP or not path.exists():
            continue
        source = path.read_text(encoding="utf-8")
        found: list[str] = []
        new = add_include(wrap(source, found, path.parent.name == "core"), path)
        if found:
            total += found
            print(f"{len(found):4d} {path.relative_to(ROOT)}")
            if not dry:
                path.write_text(new, encoding="utf-8", newline="")
    print(f"{len(total)} texts, {len(set(total))} distinct")
    return 0


if __name__ == "__main__":
    sys.exit(main())

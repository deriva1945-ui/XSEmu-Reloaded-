#!/usr/bin/env python3
"""XSEmu Reloaded: second pass of i18n_wrap.py, for the texts the first pass leaves.

The first pass skips a line that compares (==, !=) and a text split over several literals, so a
label chosen by a ternary or a long sentence written over a few lines stays in English. This pass
wraps, in pages/, shell/ and widgets/ only:
  - a QStringLiteral of one or more adjacent literals ("a " "b") that reads like words: it holds a
    space and a lowercase letter, or starts with a capital letter;
  - fragments that start with a space or a lowercase word (" after %1", "last played %1"), since in
    these folders they are joined into sentences people read.
It leaves date formats, file-dialog filters, regular expressions, HTML links, icon and object
names, comments and anything i18n_wrap.py's line rules call a key.

  python scripts/i18n_wrap2.py            # rewrite the files
  python scripts/i18n_wrap2.py --dry-run  # list what would change
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from i18n_wrap import ROOT, SRC, SKIP, add_include  # noqa: E402

DIRS = ["pages", "shell", "widgets"]

PIECE = r'"(?:[^"\\]|\\.)*"'
MULTI = re.compile(r'QStringLiteral\(\s*(' + PIECE + r'(?:\s*' + PIECE + r')*)\s*\)')
# A line where a literal is data, not words people read.
BAD_LINE = re.compile(
    r'setObjectName|setProperty|QSettings|\.value\(|\.contains\(|\.insert\(|startsWith|endsWith|'
    r'QLatin1String\(|qputenv|qgetenv|Q_DECLARE|static_assert|^\s*#|indexOf|\.remove\(|'
    r'QRegularExpression|\["|\.split\(|qWarning|qDebug|qInfo|qCritical|setStyleSheet|fromUtf8|'
    r'toString\(QStringLiteral|getSaveFileName|getOpenFileName|Icon::|icon\(|begin\(d, QStringLiteral')
BAD_TEXT = re.compile(
    r'^(?:[a-z0-9_.\-]+|[A-Z0-9_]+|%\d(?: %\d)*|%\d %\d)$|::|;;|\(\*\.|<a href|^\s*\\\\|\$$|'
    r'^[dhHmMsy ,:.]+$|^https?:|\.(?:exe|json|toml|zip|log)$|^[A-Z]:|\{\w+\}')
WORDS = re.compile(r'[A-Za-z]{2,}')


def join(pieces: str) -> str:
    return "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', pieces))


def wrap(source: str, found: list[str]) -> str:
    def repl(m: re.Match[str]) -> str:
        start = source.rfind("\n", 0, m.start()) + 1
        line = source[start:source.find("\n", m.start())]
        if line.lstrip().startswith("//") or BAD_LINE.search(line):
            return m.group(0)
        text = join(m.group(1))
        if BAD_TEXT.search(text) or not WORDS.search(text):
            return m.group(0)
        if " " not in text.strip() and not re.match(r'[A-Z]', text):
            return m.group(0)  # one lowercase word: a key or a name
        found.append(text)
        return "XT(" + m.group(1) + ")"

    return MULTI.sub(repl, source)


def main() -> int:
    dry = "--dry-run" in sys.argv
    files = [p for d in DIRS for p in sorted((SRC / d).rglob("*.cpp"))]
    total: list[str] = []
    for path in files:
        if path.name in SKIP:
            continue
        source = path.read_text(encoding="utf-8")
        found: list[str] = []
        new = add_include(wrap(source, found), path)
        if found:
            total += found
            print(f"{len(found):4d} {path.relative_to(ROOT)}")
            if dry:
                for t in found:
                    print("       ", t[:110])
            else:
                path.write_text(new, encoding="utf-8", newline="")
    print(f"{len(total)} texts, {len(set(total))} distinct")
    return 0


if __name__ == "__main__":
    sys.exit(main())

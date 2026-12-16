#!/usr/bin/env python3
"""Builds runners/larp-settings-map.json: which LARP_* variable is which key of which of larp's
per-title files, for each larp release the catalog can install.

It reads larp's source text from LarpCity's own Forgejo server, git.larpcity.xyz/larpcity/larp/raw/tag/<tag>/
(github.com/larpcity/larp answers 404 since larp left GitHub; nothing downloaded is run, no zip is fetched):
  - crates/larp-hle/src/settings/extra.rs: each `Start { key, store: Store::Menu, values, first:
    Some("LARP_...") }` is a key of menu_style.ini (no section); `first: Some("--...")` is a
    command-line option and is left out, as are the rows kept in controls.ini (Store::Controls).
  - every `Setting { key, page, ..., choices, ..., env: Some("LARP_...") }` of the tag's settings
    sources (the .rs files under crates/ with "settings" in their path, found from the tag's tree):
    a key of settings.ini, in the section file.rs writes its page to ([picture] or [untested]).

Run it with `python -I scripts/gen_larp_settings_map.py` (--check compares with the file instead of
writing it). A tag whose sources cannot be read is left out of the map: the launcher then passes that
version's settings through the environment, as before.
"""

import argparse
import json
import os
import re
import sys
import urllib.request

TAGS = ["v1.2.3", "v1.2.4", "v1.2.5", "v1.2.6-rc.2", "v1.3.0-rc.1", "v1.3.0", "v1.3.1", "v1.4-rc.1"]
FORGE = "https://git.larpcity.xyz"
RAW = FORGE + "/larpcity/larp/raw/tag/{tag}/{path}"
TREE = FORGE + "/api/v1/repos/larpcity/larp/git/trees/{tag}?recursive=true&per_page=1000&page={page}"
EXTRA = "crates/larp-hle/src/settings/extra.rs"
FILE_RS = "crates/larp-hle/src/settings/file.rs"
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "runners", "larp-settings-map.json")


def fetch(url):
    req = urllib.request.Request(url, headers={"User-Agent": "xsemu-reloaded-map-generator"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read().decode("utf-8")


def blocks(text, name):
    """Every `name { ... }` block, braces balanced, string literals respected."""
    out = []
    for m in re.finditer(r"\b" + name + r"\s*\{", text):
        i = m.end()
        depth = 1
        in_str = False
        while i < len(text) and depth:
            ch = text[i]
            if in_str:
                if ch == "\\":
                    i += 1
                elif ch == '"':
                    in_str = False
            elif ch == '"':
                in_str = True
            elif ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
            i += 1
        out.append(text[m.end():i - 1])
    return out


def field(block, name):
    m = re.search(r"\b" + name + r"\s*:\s*", block)
    return block[m.end():] if m else None


def string_field(block, name):
    rest = field(block, name)
    if rest is None:
        return None
    m = re.match(r'"((?:[^"\\]|\\.)*)"', rest)
    return m.group(1) if m else None


def some_string(block, name):
    rest = field(block, name)
    if rest is None:
        return None
    m = re.match(r'Some\(\s*"((?:[^"\\]|\\.)*)"\s*\)', rest)
    return m.group(1) if m else None


def bracketed(rest):
    """The text of the &[ ... ] (or [ ... ]) list at the start of rest."""
    m = re.match(r"&?\s*\[", rest)
    if not m:
        return None
    i = m.end()
    depth = 1
    in_str = False
    while i < len(rest) and depth:
        ch = rest[i]
        if in_str:
            if ch == "\\":
                i += 1
            elif ch == '"':
                in_str = False
        elif ch == '"':
            in_str = True
        elif ch == "[":
            depth += 1
        elif ch == "]":
            depth -= 1
        i += 1
    return rest[m.end():i - 1]


def constants(text):
    """const NAME: ... = &[ ... ]; lists of a file, by name."""
    out = {}
    for m in re.finditer(r"const\s+([A-Z_][A-Z0-9_]*)\s*:[^=]*=\s*", text):
        body = bracketed(text[m.end():])
        if body is not None:
            out[m.group(1)] = body
    return out


def list_values(rest, consts, pattern):
    """The first string of each tuple or c(...) of a list, or of the named constant it refers to."""
    if rest is None:
        return None
    body = bracketed(rest)
    if body is None:
        m = re.match(r"([A-Z_][A-Z0-9_]*)", rest)
        if not m or m.group(1) not in consts:
            return None
        body = consts[m.group(1)]
    return re.findall(pattern, body)


def menu_keys(extra):
    consts = constants(extra)
    out = []
    for b in blocks(extra, "Start"):
        if not re.search(r"\bstore\s*:\s*Store::Menu\b", b):
            continue
        variable = some_string(b, "first")
        key = string_field(b, "key")
        if not variable or not key or not variable.startswith("LARP_"):
            continue  # a command-line option ("--stream-budget"), or none
        values = list_values(field(b, "values"), consts, r'\(\s*"((?:[^"\\]|\\.)*)"\s*,')
        if values is None:
            raise ValueError(f"menu key {key}: its values were not read")
        out.append({"variable": variable, "file": "menu_style.ini", "section": "", "key": key, "values": values})
    return out


def sections(file_rs):
    """Page::X => "name" of file.rs's section()."""
    m = re.search(r"fn\s+section\s*\([^)]*\)[^{]*\{", file_rs)
    if not m:
        raise ValueError("file.rs has no section()")
    end = file_rs.find("\n}", m.end())
    text = file_rs[m.end():end if end > 0 else None]
    pages = dict(re.findall(r"Page::(\w+)\s*=>\s*\"(\w+)\"", text))
    if not pages:
        raise ValueError("file.rs's section() names no page")
    return pages


def setting_keys(sources, pages):
    out = []
    for text in sources:
        consts = constants(text)
        for b in blocks(text, "Setting"):
            variable = some_string(b, "env")
            key = string_field(b, "key")
            if not variable or not key or not variable.startswith("LARP_"):
                continue
            pm = re.search(r"\bpage\s*:\s*Page::(\w+)", b)
            if not pm or pm.group(1) not in pages:
                raise ValueError(f"setting {key}: its page was not read")
            values = list_values(field(b, "choices"), consts, r'\bc\(\s*"((?:[^"\\]|\\.)*)"')
            if values is None:
                values = []  # free text (a range): the launcher writes what it has
            out.append({"variable": variable, "file": "settings.ini", "section": pages[pm.group(1)], "key": key, "values": values})
    return out


def for_tag(tag):
    # Forgejo pages the tree: each page says the total, and truncated while more pages follow
    paths = []
    page = 1
    while True:
        tree = json.loads(fetch(TREE.format(tag=tag, page=page)))
        entries = tree.get("tree") or []
        paths += [t["path"] for t in entries if t.get("type") == "blob"]
        if not tree.get("truncated") or not entries or page >= 50:
            break
        page += 1
    if tree.get("truncated"):
        raise ValueError("the tag's tree was cut short")
    if EXTRA not in paths or FILE_RS not in paths:
        raise ValueError("no settings/extra.rs or settings/file.rs")
    candidates = sorted(p for p in paths if p.startswith("crates/") and p.endswith(".rs") and "settings" in p)
    sources = []
    for p in candidates:
        text = fetch(RAW.format(tag=tag, path=p))
        if "env: Some(" in text:
            sources.append(text)
    pages = sections(fetch(RAW.format(tag=tag, path=FILE_RS)))
    keys = menu_keys(fetch(RAW.format(tag=tag, path=EXTRA))) + setting_keys(sources, pages)
    seen = set()
    unique = []
    for k in keys:
        if k["variable"] in seen:
            continue
        seen.add(k["variable"])
        unique.append(k)
    return sorted(unique, key=lambda k: (k["file"], k["section"], k["key"]))


def build():
    versions = {}
    problems = []
    for tag in TAGS:
        try:
            versions[tag] = for_tag(tag)
        except Exception as e:  # noqa: BLE001 - a tag left out is reported, the others still made
            problems.append(f"{tag}: {e}")
    return {"source": "git.larpcity.xyz/larpcity/larp (scripts/gen_larp_settings_map.py)", "versions": versions}, problems


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="compare with runners/larp-settings-map.json")
    ap.add_argument("--out", default=OUT)
    args = ap.parse_args()
    data, problems = build()
    for p in problems:
        print("left out:", p, file=sys.stderr)
    text = json.dumps(data, indent=2, ensure_ascii=False) + "\n"
    if args.check:
        with open(args.out, encoding="utf-8") as f:
            same = f.read() == text
        print("up to date" if same else "differs")
        return 0 if same else 1
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    for tag, keys in data["versions"].items():
        print(tag, len(keys), "keys")
    return 0


if __name__ == "__main__":
    sys.exit(main())

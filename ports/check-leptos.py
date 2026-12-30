#!/usr/bin/env python3
"""check-leptos.py - every port's and example's leptos.json (ports/README.md).

  ports/check-leptos.py            the fields, and the files they name
  ports/check-leptos.py --fetch    and the sources' SHA-256
"""
import hashlib
import json
import re
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ALWAYS = {"format", "title", "description", "gives", "on_leptos"}
BUILDS = {"prefix", "needs", "source", "patches", "build", "pack"}
bad = 0


def problem(where, what):
    global bad
    bad += 1
    print(f"{where}: {what}")


def words(value):
    return isinstance(value, list) and all(isinstance(w, str) and w for w in value)


def check(folder, entries, fetch):
    where = folder.relative_to(ROOT).as_posix()
    e = entries[folder]
    here = e.get("on_leptos")
    for key in ("title", "description"):
        if not isinstance(e.get(key), str) or not e[key] or "\n" in e[key]:
            problem(where, f"{key}: one line of text")
    if e.get("format") != 1:
        problem(where, "format: 1")
    if e.get("gives") not in ("pack", "library", "tools"):
        problem(where, "gives: pack, library or tools")
    if not isinstance(here, bool):
        problem(where, "on_leptos: true or false")
        return
    for key in sorted(set(e) - ALWAYS - (BUILDS if here else {"why"})):
        problem(where, f"{key}: not a field here")
    if not here:
        if not isinstance(e.get("why"), str) or not e["why"]:
            problem(where, "why: the reason it does not build on LeptOS")
        return

    if not isinstance(e.get("prefix", False), bool):
        problem(where, "prefix: true or false")
    elif e.get("prefix") and "PREFIX" not in (folder / "build-leptos.sh").read_text(encoding="utf-8") and \
            "/apps/" in (folder / "build-leptos.sh").read_text(encoding="utf-8"):
        problem(where, "prefix: its build-leptos.sh has /apps/ in it, and does not look at PREFIX")
    for need in e.get("needs", []):
        if e.get("prefix") and not entries.get(ROOT / "ports" / need, {}).get("prefix"):
            problem(where, f"prefix: {need}, which it needs, has none")
        other = entries.get(ROOT / "ports" / need)
        if not other or not other.get("on_leptos"):
            problem(where, f"needs: {need} is no port that builds on LeptOS")
    for patch in e.get("patches", []):
        if "source" not in e or not (folder / patch).is_file():
            problem(where, f"patches: no {patch}, or no source to patch")
    if not words(e.get("build")):
        problem(where, "build: a list of words")
    elif e["build"][0] == "sh" and not (folder / e["build"][1]).is_file():
        problem(where, f"build: no {e['build'][1]}")
    elif e["build"][0] == "make" and "make" not in e.get("needs", []):
        problem(where, "build: runs make, so needs it")
    if not re.fullmatch(r"[A-Za-z0-9._-]+\.lapp", str(e.get("pack", ""))):
        problem(where, "pack: a .lapp in the folder")

    if "source" in e:
        url, digest = e["source"].get("url", ""), e["source"].get("sha256", "")
        if not re.fullmatch(r"https://\S+\.tar\.(gz|bz2|xz)", url):
            problem(where, "source: an https address of a .tar.gz, .tar.bz2 or .tar.xz")
        elif not re.fullmatch(r"[0-9a-f]{64}", digest):
            problem(where, "source: sha256 is 64 hex digits")
        elif fetch:
            with urllib.request.urlopen(url, timeout=60) as r:
                got = hashlib.sha256(r.read()).hexdigest()
            if got != digest:
                problem(where, f"source: its SHA-256 is {got}")


def main():
    entries = {}
    for file in sorted(ROOT.glob("ports/*/leptos.json")) + sorted(ROOT.glob("examples/*/leptos.json")):
        try:
            entries[file.parent] = json.loads(file.read_text(encoding="utf-8"))
        except ValueError as err:
            problem(file.relative_to(ROOT), err)
    for folder in sorted(ROOT.glob("ports/*")) + sorted(ROOT.glob("examples/*")):
        if ((folder / "build.sh").is_file() or (folder / "Makefile").is_file()) and not (folder / "leptos.json").is_file():
            problem(folder.relative_to(ROOT), "no leptos.json")
    for folder in entries:
        check(folder, entries, "--fetch" in sys.argv[1:])
    print(f"{len(entries)} entries, {bad} problems")
    return 1 if bad else 0


sys.exit(main())

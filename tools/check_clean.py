#!/usr/bin/env python3
"""Fails when something is in the repository that must never be: the game's
files, code or shaders made from it, built programs, keys.

    python3 tools/check_clean.py            what git tracks and would add
    python3 tools/check_clean.py --history  every version of every file, too
"""
import re, subprocess, sys

# Kinds of file that are the game's, are made from it, or hold its code.
NAMES = re.compile(r"\.(iso|xex|xexp|pe|ff|ffm|xpak|ipak|iwd|bik|sabs|sabl|xma|xwb|god|pictures|stream|vkcache|nro|nso|nsp|elf|a|o|so|dll|"
                   r"exe|zip|7z|rar|jks|keystore|pem)$|(^|/)(shaders|more)\.bin$|(^|/)\.env$|_switch_tables[^/]*\.toml$|(^|/)ppc_recomp\.|"
                   r"(^|/)ppc_func_mapping", re.I)
# The binary files this project has.
KNOWN = re.compile(r"^(switch/icon\.jpg|switch/launcher/fonts/[\w-]+\.ttf|docs/images/[\w-]+\.png)$")
# How the game's files begin.
STARTS = {b"XEX2": "an Xbox 360 executable", b"XEX1": "an Xbox 360 executable", b"TAff": "a fastfile", b"IWff": "a fastfile",
          b"CON ": "an Xbox 360 package", b"LIVE": "an Xbox 360 package", b"PIRS": "an Xbox 360 package", b"BIK": "a Bink film",
          b"KB2": "a Bink film", b"\x7fELF": "a program", b"MZ": "a Windows program"}
TEXTS = [
    (re.compile(rb"PPC_FUNC_IMPL\(__imp__sub_[0-9A-F]{8}\) *\{"), "recompiled game code"),
    (re.compile(rb"-----BEGIN [A-Z ]*PRIVATE KEY"), "a private key"),
    (re.compile(rb"\b(ghp|gho|ghs|github_pat)_[A-Za-z0-9_]{20,}"), "a GitHub token"),
    (re.compile(rb"\\Users\\(?!you\b)[A-Za-z0-9._-]+\\", re.I), "somebody's folder"),
]
# Sixteen bytes written out: a key. A shader's or a table's words are longer.
KEY = re.compile(rb"(?<![0-9A-Za-z, ])\s*(?:0x[0-9A-Fa-f]{2},\s*){15}0x[0-9A-Fa-f]{2}\s*,?\s*\}")
KEY_FINE = {"runtime/install/crypto.cpp"}       # the cipher's own tables


def git(*words):
    return subprocess.run(["git", *words], check=True, capture_output=True).stdout


def look(path, data):
    if NAMES.search(path): yield "a kind of file that is never committed"
    for start, what in STARTS.items():
        if data.startswith(start): yield what
    if b"\0" in data[:8192]:
        if not KNOWN.search(path): yield "a binary file nobody has named in tools/check_clean.py"
        return
    if path == "tools/check_clean.py": return
    for pattern, what in TEXTS:
        if pattern.search(data): yield what
    if path not in KEY_FINE and KEY.search(data): yield "sixteen bytes that look like a key"
    if len(data) > 400_000: yield "larger than any source here"


def main():
    bad = 0
    seen = 0
    for path in git("ls-files", "-z", "--cached", "--others", "--exclude-standard").decode().split("\0"):
        if not path: continue
        try: data = open(path, "rb").read()
        except (FileNotFoundError, IsADirectoryError): continue
        seen += 1
        for what in look(path, data):
            bad += 1
            print(f"{path}: {what}")
    if "--history" in sys.argv:
        for line in git("rev-list", "--objects", "--all").decode().splitlines():
            name, _, path = line.partition(" ")
            if not path or git("cat-file", "-t", name).strip() != b"blob": continue
            seen += 1
            for what in look(path, git("cat-file", "blob", name)):
                bad += 1
                print(f"{path} ({name[:12]}, in the history): {what}")
    print(f"{seen} files looked at, {bad} problem(s)")
    return 1 if bad else 0


sys.exit(main())

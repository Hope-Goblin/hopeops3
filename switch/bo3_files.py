#!/usr/bin/env python3
"""The player's own files for the Black Ops III build (switch/recomp_bo3.sh).

    bo3_files.py executables <disc image or folder> <dlc folder> <out>
        <out>/tu0/default.xex, default_zm.xex      the disc's
        <out>/tu5/default.xexp, default_zm.xexp    the title update's patches
    bo3_files.py patched <xex> <config .toml>
        the patched executable against the one the configuration names
    bo3_files.py check <recompiled folder> <expected .sha256>
        the recompiled code against the code the runtime is written for
    bo3_files.py card <disc image or folder> <dlc folder> <sd folder>
        the game folder and the packages, as the SD card has them; a file
        that is there already, whole, is kept
"""
import glob, hashlib, os, shutil, struct, sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
TITLE = 0x4156091D
DISC = {"default.xex": "e64ed5fa25ca8c97d3970efc9b0d17bc32253cc43dbf9f5f96637aada064d8bb",
        "default_zm.xex": "d0eb63c97f69cf14ecaf5171429fa4afcce6f0fd5ca3d774c7a0af343f33fe4e"}
NEEDED = 0x805     # what bo3-recomp's code was made from (config/BO3.toml, 0.0.8.5)
SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"


class Disc:
    """A disc image (XDVDFS) or a folder with its files: names and readers."""
    def __init__(self, path):
        self.path, self.files, self.image = path, {}, None
        if os.path.isdir(path):
            isos = [f for f in os.listdir(path) if f.lower().endswith(".iso")]
            if not os.path.isfile(self.find(path, "default.xex") or "") and len(isos) == 1:
                path = self.path = os.path.join(path, isos[0])
        if os.path.isdir(path):
            for at, _, names in os.walk(path):
                for name in names:
                    full = os.path.join(at, name)
                    self.files[os.path.relpath(full, path).replace(os.sep, "/")] = (full, os.path.getsize(full))
            return
        self.image = open(path, "rb")
        for base in (0x0, 0xFD90000, 0x2080000, 0x18300000, 0x18310000):
            self.image.seek(base + 32 * SECTOR)
            head = self.image.read(SECTOR)
            if head[:20] == MAGIC and head[0x7EC:0x800] == MAGIC:
                break
        else:
            raise SystemExit(f"{path} is not an Xbox 360 disc image")
        self.base = base
        self.walk(*struct.unpack_from("<II", head, 0x14), "")

    @staticmethod
    def find(folder, name):
        for f in os.listdir(folder):
            if f.lower() == name:
                return os.path.join(folder, f)

    def walk(self, sector, size, prefix):
        if not size:
            return
        self.image.seek(self.base + sector * SECTOR)
        table, nodes, seen = self.image.read(size), [0], set()
        while nodes:
            at = nodes.pop() * 4
            if at in seen or at + 14 > len(table):
                continue
            seen.add(at)
            left, right, start, length, attributes, count = struct.unpack_from("<HHIIBB", table, at)
            if left == 0xFFFF:
                continue
            nodes += [n for n in (left, right) if n]
            name = table[at + 14:at + 14 + count].decode("latin-1")
            if not name or name in (".", "..") or any(c in name for c in "/\\:"):
                continue
            if attributes & 0x10:
                self.walk(start, length, prefix + name + "/")
            else:
                self.files[prefix + name] = (start, length)

    def copy(self, name, to):
        where, size = self.files[name]
        source = self.image or open(where, "rb")
        source.seek(self.base + where * SECTOR if self.image else 0)
        os.makedirs(os.path.dirname(to), exist_ok=True)
        with open(to + ".part", "wb") as out:
            left = size
            while left:
                piece = source.read(min(left, 8 << 20))
                if not piece:
                    raise SystemExit(f"{self.path} ends inside {name}: copy it again")
                out.write(piece)
                left -= len(piece)
        os.replace(to + ".part", to)
        if source is not self.image:
            source.close()


def packages(folder):
    """The title's packages below a folder: (path, content type)."""
    for at, _, names in os.walk(folder):
        for name in sorted(names):
            path = os.path.join(at, name)
            with open(path, "rb") as f:
                head = f.read(0x400)
            if head[:4] in (b"LIVE", b"PIRS") and struct.unpack_from(">I", head, 0x360)[0] == TITLE:
                yield path, struct.unpack_from(">I", head, 0x344)[0]


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while piece := f.read(1 << 20):
            h.update(piece)
    return h.hexdigest()


def executables(game, dlc, out):
    import stfs
    disc = Disc(game)
    for name, want in DISC.items():
        to = os.path.join(out, "tu0", name)
        if not (os.path.isfile(to) and sha256(to) == want):
            found = next((n for n in disc.files if n.lower() == name), None)
            if not found:
                raise SystemExit(f"{disc.path} has no {name}: it has to be the Xbox 360 disc of Black Ops III")
            disc.copy(found, to)
            got = sha256(to)
            if got != want:
                os.remove(to)
                raise SystemExit(f"This disc's {name} is not the USA/Europe disc's this port is made for\n  (SHA-256 {got}).")
        print(f"  {name}: the USA/Europe disc's")
    updates = [path for path, kind in packages(dlc) if kind == 0x000B0000]
    if not updates:
        raise SystemExit(f"{dlc} has no title update package of Black Ops III (tu00000005_00000000).")
    # Every update for this disc has the same file name and says 5 in its
    # header, the disc's own version; which update it is, is the version its
    # patches make: 0.0.<update>.5.
    others = []
    for path in updates:
        package = stfs.Package(path)
        entries = {package.path(e).replace(os.sep, "/").lower(): e for e in package.entries if not e["folder"]}
        if not all(x in entries for x in ("default.xexp", "default_zm.xexp")):
            others.append("one without patches")
            continue
        patches = {x: package.read(entries[x]) for x in ("default.xexp", "default_zm.xexp")}
        version = made_version(patches["default.xexp"])
        if version != NEEDED:
            others.append(f"title update {version >> 8 & 0xFF}")
            continue
        for x, data in patches.items():
            to = os.path.join(out, "tu5", x)
            if not (os.path.isfile(to) and open(to, "rb").read() == data):
                with open(to, "wb") as f:
                    f.write(data)
        print(f"  title update {version >> 8 & 0xFF}: {os.path.basename(path)}")
        return
    raise SystemExit(f"This is {', '.join(others)}, and the port is made for title update {NEEDED >> 8} (it makes version\n"
                     f"0.0.{NEEDED >> 8}.5; bo3-recomp calls it 'title update 5'). All of them are named tu00000005_00000000.")


def made_version(xexp):
    """The version a delta patch makes (its descriptor, header 0x5FF)."""
    for i in range(struct.unpack_from(">I", xexp, 20)[0]):
        key, at = struct.unpack_from(">II", xexp, 24 + 8 * i)
        if key == 0x5FF:
            return struct.unpack_from(">I", xexp, at + 4)[0]
    return 0


def patched(path, toml):
    want = next(l.split()[-1] for l in open(toml, encoding="utf-8") if l.startswith("# Executable SHA-256:"))
    got = sha256(path)
    if got == want:
        print(f"  {os.path.basename(path)}, updated: the one this port is made for")
    else:
        print(f"  WARNING: {os.path.basename(path)}, updated, is not byte for byte the one this port is made for ({got[:16]}).")


def check(folder, expected):
    # As cmake/game_abi.cmake makes it (mw2_abi_tree).
    names = [os.path.basename(p) for p in glob.glob(os.path.join(folder, "ppc_recomp.*.cpp"))]
    names += ["ppc_func_mapping.cpp", "ppc_config.h", "ppc_context.h", "ppc_recomp_shared.h"]
    lines = ""
    for name in sorted(names):
        data = open(os.path.join(folder, name), "rb").read().replace(b"\r", b"")
        lines += f"{hashlib.sha256(data).hexdigest()}  {name}\n"
    got, want = hashlib.sha256(lines.encode()).hexdigest(), open(expected).read().strip()
    if got == want:
        print("  the recompiled code is exactly the code this port was written for")
    else:
        print(f"  WARNING: the recompiled code differs from the recorded one ({got[:16]} against {want[:16]}).\n"
              "  It may still work; say so if you report a problem.")


def card(game, dlc, sd):
    disc = Disc(game)
    names = [n for n in disc.files if not n.startswith("$SystemUpdate")]
    for i, name in enumerate(sorted(names)):
        to = os.path.join(sd, "game", *name.split("/"))
        if not (os.path.isfile(to) and os.path.getsize(to) == disc.files[name][1]):
            print(f"  [{i + 1}/{len(names)}] {name} ({disc.files[name][1] >> 20} MB)", flush=True)
            disc.copy(name, to)
    for path, _ in packages(dlc):
        to = os.path.join(sd, "dlc", os.path.basename(path))
        if not (os.path.isfile(to) and os.path.getsize(to) == os.path.getsize(path)):
            print(f"  package {os.path.basename(path)} ({os.path.getsize(path) >> 20} MB)", flush=True)
            os.makedirs(os.path.dirname(to), exist_ok=True)
            shutil.copyfile(path, to + ".part")
            os.replace(to + ".part", to)


if __name__ == "__main__":
    commands = {"executables": (executables, 3), "patched": (patched, 2), "check": (check, 2), "card": (card, 3)}
    if len(sys.argv) < 2 or sys.argv[1] not in commands or len(sys.argv) != 2 + commands[sys.argv[1]][1]:
        raise SystemExit(__doc__)
    commands[sys.argv[1]][0](*sys.argv[2:])

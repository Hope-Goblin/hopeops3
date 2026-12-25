#!/usr/bin/env python3
"""The second console of a split screen, and on (runtime/split.h).

    split_copies.py <out.o> <player> <ld> <nm> <objcopy> <inputs...>

Links every object of the runtime and the recompiled title into one relocatable
file and gives each symbol it defines a name of its own (p2_, p3_, p4_ before the
old one), so that the program can hold it beside the first. What it leaves undefined
-- the C and C++ libraries, the graphics driver, split_shared.cpp -- all copies
share; getenv and setenv are given each copy's own (split_shared.cpp).
"""
import re, subprocess, sys, tempfile, os

def groups(readelf, path):
    """The names of the section groups in an object: of those with one name the linker keeps the first alone."""
    text = subprocess.run([readelf, "-gW", path], check=True, capture_output=True, text=True).stdout
    return set(re.findall(r"section \[ *\d+\] `[^']*' \[(.+)\] contains", text))

def main():
    out, player, ld, nm, objcopy, *inputs = sys.argv[1:]
    prefix = f"p{player}_"
    with tempfile.TemporaryDirectory(dir=os.path.dirname(os.path.abspath(out))) as folder:
        whole = os.path.join(folder, "whole.o")
        objects = [i for i in inputs if i.endswith((".o", ".obj")) and "split_shared" not in i]
        archives = [i for i in inputs if i.endswith(".a")]
        with open(os.path.join(folder, "in"), "w") as f:
            f.write("\n".join(objects) + "\n--whole-archive\n" + "\n".join(archives) + "\n--no-whole-archive\n")
        subprocess.run([ld, "-r", "-o", whole, "@" + f.name], check=True)
        names = set()
        for line in subprocess.run([nm, "-g", "--defined-only", "--format=posix", whole],
                                   check=True, capture_output=True, text=True).stdout.splitlines():
            names.add(line.split()[0])
        # GCC names a constructor's or destructor's group for no symbol that is defined (C5, D5).
        # Left as they were, the linker took a copy's for the first console's, dropped them, and
        # left null pointers in the copy's virtual tables: it ended at the first object destroyed.
        readelf = os.path.join(os.path.dirname(nm), os.path.basename(nm)[:-2] + "readelf")
        names |= groups(readelf, whole)
        table = os.path.join(folder, "names")
        with open(table, "w") as f:
            for name in sorted(names):
                f.write(f"{name} {prefix}{name}\n")
            for name in ("getenv", "setenv"):
                f.write(f"{name} {prefix}{name}\n")
        subprocess.run([objcopy, f"--redefine-syms={table}", whole, out], check=True)
        if left := [g for g in groups(readelf, out) if not g.startswith(prefix)]:
            os.remove(out)
            sys.exit(f"split: player {player}: {len(left)} section groups still have the first console's name, as {left[0]}")
    print(f"split: player {player}: {len(names)} symbols", file=sys.stderr)

main()

#!/usr/bin/env python3
"""A stand-in for a title's recompiled code, to compile and link the Switch
runtime where the game is not: the extent and the imports are the recorded
ones (config/abi/<title>), every function of the title that title.h names is
a function that does nothing. Nothing in it is the game's, and the program it
makes does not play.

    switch/dev/placeholder_ppc.py bo3 ppc_bo3        (or bo3zm ppc_bo3_zm)

XenonRecomp/ (its register context) must be there. Needs a compiler for the
preprocessor alone: CC, or cc.
"""
import os, re, subprocess, sys

title, out = sys.argv[1:3]
root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
defines = {"bo3": ["BO3_TITLE"], "bo3zm": ["BO3_TITLE", "BO3_TITLE_ZM"]}[title]
out = os.path.join(root, out)
if os.path.exists(os.path.join(out, "ppc_recomp.0.cpp")):
    raise SystemExit(out + " has recompiled code in it")
os.makedirs(out, exist_ok=True)
read = lambda *p: open(os.path.join(root, *p)).read()
macros = subprocess.check_output([os.environ.get("CC", "cc"), "-E", "-dM", "-x", "c++", "-DMW3_TITLE=1", "-DMW2_SWITCH=1",
                                  *["-D%s=1" % d for d in defines], os.path.join(root, "runtime/title.h")], text=True)
names = sorted({m.group(1) for m in re.finditer(r"^#define T_\w+\s+(8[0-9A-F]{7})\s*$", macros, re.M)})
write = lambda name, text: open(os.path.join(out, name), "w").write(text)
write("ppc_config.h", read("config", "abi", title, "ppc_config.h"))
write("ppc_context.h", '#pragma once\n#include "ppc_config.h"\n\n' + read("XenonRecomp", "XenonUtils", "ppc_context.h"))
write("kernel_imports.txt", read("config", "abi", title, "kernel_imports.list"))
header = re.search(r'HEADER = """(.*?)"""', read("tools", "genshared.py"), re.S).group(1).replace("\\\\\n", "\\\n")
write("ppc_recomp_shared.h", header + "".join("PPC_FUNC(sub_%s);\nPPC_FUNC(__imp__sub_%s);\n" % (n, n) for n in names) + "}\n")
write("ppc_func_mapping.cpp", '#include "ppc_recomp_shared.h"\nPPCFuncMapping PPCFuncMappings[] = {\n' +
      "".join("    { 0x%s, sub_%s },\n" % (n, n) for n in names) + "    { 0, nullptr }\n};\n")
write("ppc_recomp.placeholder.cpp", '#include "ppc_recomp_shared.h"\nextern "C" {\n' + "".join(
      "PPC_FUNC(__imp__sub_%s) { ctx.r3.u64 = 0; }\nPPC_WEAK_FUNC(sub_%s) { __imp__sub_%s(ctx, base); }\n" % (n, n, n) for n in names) + "}\n")
print(f"{out}: {len(names)} functions that do nothing")

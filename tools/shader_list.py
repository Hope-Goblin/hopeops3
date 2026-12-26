#!/usr/bin/env python3
"""shader_list.py <out.bin> <shaders.bin> [<shaders.bin> ...]

One list of shaders and pipelines out of the ones several runs left
(runtime/gpu/vulkan/renderer_pipelines.cpp, WriteShaderCache), for
MW2_SHADER_MORE: what a map draws with, made ready before its first visit.
The lists hold the game's shaders: they are the player's, never to be shared.

A pipeline of the scene's surface (2_10_10_10) recorded in a run without
multisampling is followed by the same one at the 2 samples the title gives
that surface; the reader takes the one its run draws with.
"""
import struct
import sys

RECORD = struct.Struct("<QQ8I")   # Recorded: ..., samples last
SCENE = 64                        # VK_FORMAT_A2B10G10R10_UNORM_PACK32


def read(path):
    data = open(path, "rb").read()
    magic, version, shaders, pipelines = struct.unpack_from("<4I", data)
    at, programs = 16, {}
    for _ in range(shaders):
        name, _, words = struct.unpack_from("<QII", data, at)
        programs[name] = data[at:at + 16 + words * 4]
        at += 16 + words * 4
    return (magic, version), programs, [data[at + i * RECORD.size:at + (i + 1) * RECORD.size] for i in range(pipelines)]


def main(out, paths):
    programs, records, head = {}, {}, None
    for path in paths:
        this, more, made = read(path)
        if head not in (None, this):
            raise SystemExit(f"{path}: of another version")
        head, before = this, len(records)
        programs = {**more, **programs}
        for record in made:
            records.setdefault(record)
        print(f"{path}: {len(more)} shaders, {len(made)} pipelines, {len(records) - before} of them new")
    written = []
    for record in records:
        fields = RECORD.unpack(record)
        twin = RECORD.pack(*fields[:-1], 2)
        if fields[2] == SCENE and fields[-1] > 1 and RECORD.pack(*fields[:-1], 1) in records:
            continue
        written.append(record)
        if fields[2] == SCENE and fields[-1] == 1:
            written.append(twin)
    with open(out, "wb") as file:
        file.write(struct.pack("<4I", *head, len(programs), len(written)))
        file.write(b"".join(programs.values()) + b"".join(written))
    print(f"{out}: {len(programs)} shaders, {len(written)} pipelines")


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    main(sys.argv[1], sys.argv[2:])

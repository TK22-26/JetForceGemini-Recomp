"""Build a private, host-only copy of the original camera collision query."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import re
import struct
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from scripts.prepare_native_collision import extract, Source
from scripts.regional.native_operations import load

# Hash of (PC, original instruction) in address order for all sixteen callees.
FINGERPRINTS = {
    "jfg-us-r0": "dd139355e2c3f5604261117aab1a6c7fbc6146bf4deb3b9c8fc4e55054de847f",
    "jfg-pal-r0": "45876f271b005e3508257abbdfb4eafccf6df8c9811da93795d407052035825b",
    "star-twins-jp-r0": "a992a36ea3b769f5318cd0df029759b7bef63647d6b711df391647aafb3a93f8",
}
PROBE = re.compile(r"jfg_phase9_execution_probe_predecoded\(0x[\da-f]+U, 0x([\da-f]+)U, 0x([\da-f]+)U", re.I)
ENTRY = re.compile(r"^\s*\{(\d+)u, UINT32_C\(0x([\da-fA-F]+)\), (fn_\d+_\d+), 0u\},", re.M)


def inputs(root):
    _, bindings, descriptor = load(root)
    sections = {s["source_index"]: s for s in descriptor["model"]["sections"]}
    owner = bindings["code"]["game.controlCameraSceneryCollision"]
    main = next(s for s in sections.values() if s["id"] == owner["section"])
    entry = main["linked_vram"] + owner["offset"]
    table = {}
    for index, offset, symbol in ENTRY.findall((root / "support/lookup_table.c").read_text()):
        section = sections[int(index)]
        if section["kind"] == "main" or section.get("overlay_slot") == 105:
            table[section["linked_vram"] + int(offset, 16)] = (section, symbol + "_recomp")
    pending = [entry]
    bodies = {}
    while pending:
        target = pending.pop()
        if target in bodies:
            continue
        section, symbol = table[target]
        path = root / "baseline" / (symbol + ".c")
        source = path.read_bytes().decode()
        bodies[target] = (section, symbol, path, source)
        pending.extend(int(pc, 16) for pc in re.findall(r"LOOKUP_FUNC\((0x[0-9a-fA-F]+)\)", source))
    return bindings["revision_id"], entry, bodies


def generate(revision, entry, bodies):
    names = {pc: f"camera_{pc:08x}_core" for pc in bodies}
    digest = hashlib.sha256()
    declarations, functions = [], []
    for pc, (section, symbol, path, source) in sorted(bodies.items()):
        words = {}
        for addr, word in PROBE.findall(source):
            addr, word = int(addr, 16), int(word, 16)
            if words.setdefault(addr, word) != word:
                raise ValueError("Conflicting instruction in camera query")
        for addr, word in sorted(words.items()):
            digest.update(struct.pack(">II", addr, word))

        spec = Source(names[pc][:-5], path.name, symbol, hashlib.sha256(source.encode()).hexdigest(),
                      source.count("JFG_NATIVE_TIMING_SPAN"))
        body = extract(source, spec, names)
        signature = f"static void {names[pc]}(CameraProbe* probe, uint8_t* rdram, recomp_context* ctx)"
        original = f"RECOMP_FUNC void {names[pc]}(uint8_t* rdram, recomp_context* ctx) {{"
        if body.count(original) != 1:
            raise ValueError("Unexpected camera body signature")
        declarations.append(signature + ";")
        start = signature + " {"
        if section["kind"] == "overlay":
            start += "\n    if (!probe->overlay_loaded) longjmp(probe->unavailable, 1);"
        body = body.replace(original, start).replace("(rdram, ctx);", "(probe, rdram, ctx);")
        functions.append(body)
    if digest.hexdigest() != FINGERPRINTS[revision] or len(bodies) != 16:
        raise ValueError("Unrecognized regional camera collision call graph")
    return "\n".join([*declarations, *functions, f"#define CAMERA_COLLISION_ROOT {names[entry]}", ""])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generated-root", type=Path, required=True)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--sources", action="store_true")
    group.add_argument("--output", type=Path)
    args = parser.parse_args()
    revision, entry, bodies = inputs(args.generated_root)
    if args.sources:
        print(";".join(row[2].as_posix() for row in bodies.values()))
    else:
        code = generate(revision, entry, bodies)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(code, encoding="utf-8", newline="\n")

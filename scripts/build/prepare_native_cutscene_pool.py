"""Build the two resident allocator variants from the owner's verified regional game."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import re
import struct
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from scripts.regional.native_operations import load

# Offsets relative to the verified mmAlloc symbol, followed by the loop offset
# and SHA-256 of the *complete* body. Normalize only call targets and the two
# instructions forming the regional table address.
BODIES = (
    ("fit", 0x120, 0x74, "ccc17182a8e289fc5f844e39e2faecb0e29e56459945b367af3c73d41d87e359"),
    ("release", 0x678, 0x34, "cf9170cd53a29356848717fb960a8dfa08be6d69c90ed3b91993489b80cffbbe"),
)
PROBE = re.compile(
    r"jfg_phase9_execution_probe_predecoded\(0x[0-9a-f]+U, 0x([0-9a-f]+)U, 0x([0-9a-f]+)U", re.I)
PROLOGUE = "    const gpr guest_return_link = ctx->r31;"


def pool_inputs(root: Path):
    _, bindings, descriptor = load(root)
    owner = bindings["code"]["game.mmAlloc"]
    section = next(s for s in descriptor["model"]["sections"] if s["id"] == owner["section"])
    if section["kind"] != "main":
        raise ValueError("The allocator must be resident")
    lookup = (root / "support/lookup_table.c").read_text()
    entries = {int(offset, 16): symbol for offset, symbol in re.findall(
        rf"^\s*\{{{section['source_index']}u, UINT32_C\(0x([0-9a-fA-F]+)\), (fn_\d{{3}}_\d{{4}}), 0u\}},",
        lookup, re.M)}
    for name, relative, loop, digest in BODIES:
        offset = owner["offset"] + relative
        symbol = entries[offset] + "_recomp"
        yield name, section["linked_vram"] + offset, loop, digest, symbol, root / "baseline" / (symbol + ".c")


def variant(name, entry, loop, expected, symbol, source):
    words = {}
    for pc_text, word_text in PROBE.findall(source):
        pc, word = int(pc_text, 16), int(word_text, 16)
        if words.setdefault(pc, word) != word:
            raise ValueError(f"Conflicting instruction in {name}")
    if not words or sorted(words) != list(range(entry, entry + 4 * len(words), 4)):
        raise ValueError(f"Incomplete timed body for {name}")
    release = name == "release"
    hi_pc, lo_pc = (entry + 20, entry + 32) if release else (entry, entry + 4)
    high, low = words[hi_pc], words[lo_pc]
    address = (high & 0xffff) << 16
    address += struct.unpack(">h", struct.pack(">H", low & 0xffff))[0] - (8 if release else 0)
    normalized = [word & 0xffff0000 if pc in (hi_pc, lo_pc) else
                  (word >> 26) << 26 if word >> 26 in (2, 3) else word
                  for pc, word in sorted(words.items())]
    if hashlib.sha256(struct.pack(f">{len(normalized)}I", *normalized)).hexdigest() != expected:
        raise ValueError(f"Unrecognized resident allocator ABI for {name}")
    label = f"L_{entry + loop:08X}:"
    declaration = f"RECOMP_FUNC void {symbol}("
    if any(source.count(anchor) != 1 for anchor in (label, PROLOGUE, declaration)):
        raise ValueError(f"Ambiguous entry for {name}")
    body = source.replace(declaration, f"static void jfg_pool_{name}(")
    body = body.replace(PROLOGUE, PROLOGUE + "\n    int first_pool_slot = 1;")
    call = f"jfg_cutscene_pool_search({int(release)}U, 0x{address:08x}U, ctx);"
    body = body.replace(label, f"{label}\n    if (first_pool_slot) {{\n"
                        f"        first_pool_slot = 0;\n        {call}\n    }}")
    return address, body


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generated-root", type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--sources", action="store_true")
    mode.add_argument("--output", type=Path)
    args = parser.parse_args()
    inputs = list(pool_inputs(args.generated_root.resolve()))
    if args.sources:
        print(";".join(row[-1].as_posix() for row in inputs))
        return
    code = ['#include "recomp.h"\n#include "funcs.h"\n',
            'extern void jfg_cutscene_pool_search(unsigned, unsigned, recomp_context*);\n']
    tables, cases = set(), []
    for name, entry, loop, digest, symbol, path in inputs:
        table, body = variant(name, entry, loop, digest, symbol, path.read_text())
        tables.add(table)
        # funcs.h defines the fast probe macro after declaring its slow entry.
        # Include that preamble once for the combined C translation unit.
        for include in ('#include "recomp.h"', '#include "funcs.h"'):
            if body.splitlines().count(include) != 1:
                raise ValueError(f"Unexpected generated includes for {name}")
            body = body.replace(include + "\n", "", 1)
        code.append(body)
        cases.append(f"    case 0x{entry:08x}U: return jfg_pool_{name};")
    if len(tables) != 1:
        raise ValueError("The two original routines disagree on the pool table")
    code.extend(["recomp_func_t* jfg_cutscene_pool_variant(unsigned target) {", "    switch (target) {",
                 *cases, "    default: return 0;", "    }", "}"])
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text("\n".join(code) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

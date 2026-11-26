"""Prepare the revision-qualified, CPU-only RZIP decoder for covered cutscene loads."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from scripts.build.prepare_native_collision import extract, operation_input
from scripts.regional.native_operations import load

# Each row lists the complete set of direct callees in the original body.
DECODER = (
    ("clear", "sdk.bzero", ()),
    ("codes", "game.inflateCodes", ()),
    ("table", "game.inflateBuildTable", ("clear",)),
    ("stored", "game.inflateStored", ()),
    ("fixed", "game.inflateFixed", ("table", "codes")),
    ("dynamic", "game.inflateDynamic", ("table", "codes")),
    ("block", "game.inflateBlock", ("fixed", "dynamic", "stored")),
    ("uncompress", "game.rzipUncompress", ("block",)),
)
TYPES = {"B": "int8_t", "BU": "uint8_t", "H": "int16_t", "HU": "uint16_t", "W": "int32_t"}
MEM = r"MEM_(BU|HU|B|H|W)\(([^,()\n]+), ([^,()\n]+)\)"


def bounded_body(source, spec, calls, expected):
    body = extract(source, spec, calls)
    callees = set(re.findall(r"\b(\w+)_core\(rdram, ctx\);", body))
    if callees != set(expected):
        raise ValueError(f"Unexpected call graph for {spec.name}")
    body = re.sub(r"//[^\n]*", "", body)
    body = body.replace("uint8_t* rdram, recomp_context* ctx", "Transaction& memory, recomp_context* ctx")
    body = body.replace("_core(rdram, ctx);", "_core(memory, ctx);")
    # Merge the original unaligned store using the same bit mask as recomp.h.
    body = body.replace("do_swl(rdram, U64(S64(0X0)), ctx->r4, 0);", "memory.clear_word_left(ctx->r4);")
    body = re.sub(MEM + r" = ([^;\n]+);", lambda m:
                  f"memory.write<{TYPES[m[1]]}>({m[2]}, {m[3]}, {m[4]});", body)
    # These two bodies emit the uncompressed stream through individual byte stores.
    if spec.name in ("codes", "stored"):
        if "memory.write<int8_t>(" not in body:
            raise ValueError(f"Missing output stores in {spec.name}")
        body = body.replace("memory.write<int8_t>(", "memory.output_byte(")
    if spec.name == "stored":
        # The original unrolled loop enters its four-byte copy when LEN % 4
        # is zero, even for LEN == 0. A valid empty block still consumes its
        # header. Reuse the decoder's existing write-back after that header.
        exit_edge = re.search(r"if \((ctx->r\d+) == 0\) \{\s*goto (L_[0-9A-Fa-f]+);\s*\}\s*(L_[0-9A-Fa-f]+):", body)
        if not exit_edge:
            raise ValueError("Missing stored-block copy and write-back edges")
        length, finish, copy = exit_edge.groups()
        prefix = body[:exit_edge.start()]
        jump = "goto " + copy + ";"
        if (prefix.count(jump) != 1 or f"{length} & 0X3" not in prefix or
                f"ADD32({length}, -0X4)" not in body[exit_edge.end():]):
            raise ValueError("Unexpected stored-block length or copy loop")
        prefix = prefix.replace(jump, f"if ({length} == 0) goto {finish};\n            {jump}")
        body = prefix + body[exit_edge.start():]
    if spec.name == "block":
        # The original block dispatcher extracts BTYPE once, then branches to
        # fixed, dynamic or stored. Surface the reserved value before a store.
        selector = r"(ctx->r[0-9]+) = U64\(ctx->r[0-9]+ & 0X3\);"
        body, count = re.subn(selector, lambda m: m[0] + "\n    memory.block_type(" + m[1] + ");", body)
        if count != 1:
            raise ValueError("Unexpected RZIP block selector")
    body = re.sub(MEM, lambda m: f"memory.read<{TYPES[m[1]]}>({m[2]}, {m[3]})", body)
    # Every branch target consumes budget, including backward edges.
    body = re.sub(r"^(L_[0-9A-Fa-f]+:)$", r"\1\n    memory.step();", body, flags=re.M)
    allowed = {"ADD32", "SUB32", "S64", "S32", "U32", "U64", "SIGNED", "if", "return",
               "step", "clear_word_left", "output_byte", "block_type", spec.name + "_core", *(n + "_core" for n in expected)}
    registers = set(re.findall(r"ctx->(\w+)", body))
    if any(not re.fullmatch(r"r(?:[0-9]|[12][0-9]|3[01])", reg) for reg in registers):
        raise ValueError(f"Unexpected non-integer guest state in {spec.name}")
    functions = set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", body))
    if functions - allowed or re.search(r"\b(rdram|MEM_\w+|while|for|switch|do|asm)\b", body):
        raise ValueError(f"Unhandled instruction or memory operation in {spec.name}: {functions - allowed}")
    return body


def generate(root, output):
    doc, _, _ = load(root)
    calls = {doc["operations"][op]["entry_pc"]: alias + "_core" for alias, op, _ in DECODER}
    parts, sources = [], {}
    for alias, op, expected in DECODER:
        source, spec = operation_input(root, doc, op, alias)
        parts.append(bounded_body(source, spec, calls, expected))
        sources[op] = spec.sha256
    text = "// Generated privately from the selected original image.\n" + "\n".join(parts)
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary = output.with_suffix(".tmp")
    temporary.write_text(text, encoding="utf-8", newline="\n")
    temporary.replace(output)
    receipt = dict(sources=sources, sha256=hashlib.sha256(text.encode()).hexdigest())
    output.with_suffix(output.suffix + ".json").write_text(json.dumps(receipt, indent=2) + "\n")
    return receipt


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generated-root", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    generate(args.generated_root, args.output)

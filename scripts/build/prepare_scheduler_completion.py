"""Build the original regional RSP handler with its late-yield completion path repaired."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

# Digests include each region's SDK query, completion, schedule and dispatch targets.
HANDLER_SHA256 = {
    "ac804bbc1a6a6c263b4e619d1ed7b591e8e1cf6a697deb731d2a6fad658ef39c",  # USA
    "418ebd4f7faab2830ed595f22b93e78eb69046981e503e76829f01c5fced4ec5",  # PAL
    "e6b79328339ac0fbedacd1df725e78f6f8ff40c41483235da641ec6b30a8587b",  # Japan
}


def handler_source(root):
    code = json.loads((root / "game-bindings.json").read_bytes())["code"]
    sections = json.loads((root / "game-descriptor.json").read_bytes())["model"]["sections"]
    resident, = (s for s in sections if s["kind"] == "main")
    schedule = code["game.scSchedule"]
    query = code["sdk.osSpTaskYielded"]
    if schedule["section"] != resident["id"] or query["section"] != resident["id"]:
        raise ValueError("Scheduler bindings must be resident")
    offset = schedule["offset"] - 0x498
    lookup = (root / "support/lookup_table.c").read_text()
    pattern = rf"^\s*\{{{resident['source_index']}u, UINT32_C\(0x{offset:08X}\), (fn_\d{{3}}_\d{{4}}), 0u\}},"
    symbol, = re.findall(pattern, lookup, re.M | re.I)
    base = resident["linked_vram"]
    return root / "baseline" / (symbol + "_recomp.c"), base + offset, base + query["offset"], base + schedule["offset"]


def build_variant(path, entry, query, schedule):
    source = path.read_text()
    probes = re.findall(r"jfg_phase9_execution_probe_predecoded\(0x[0-9a-f]+U, 0x([0-9a-f]+)U, 0x([0-9a-f]+)U", source, re.I)
    words = {int(pc, 16): int(word, 16) for pc, word in probes}
    def jal(target):
        return 0x0c000000 | ((target >> 2) & 0x03ffffff)
    if (sorted(words) != list(range(entry, entry + 0x12c, 4))
            or words[entry + 0x34] != jal(query) or words[entry + 0xf8] != jal(schedule)):
        raise ValueError("Unexpected scheduler control flow")
    original = b"".join(struct.pack(">I", word)
                          for _, word in sorted(words.items()))
    if hashlib.sha256(original).hexdigest() not in HANDLER_SHA256:
        raise ValueError("Unrecognized scheduler handler")
    failed_yield = f"L_{entry + 0x98:08X}:"
    normal_completion = f"L_{entry + 0xc4:08X}"
    signature = "RECOMP_FUNC void " + path.stem + "("
    if any(source.count(anchor) != 1 for anchor in (failed_yield, normal_completion + ":", signature)):
        raise ValueError("Missing unique generated handler labels")
    # The SDK query has already returned false. If only SP is outstanding, DP
    # has already run. Rejoin the game's ordinary completion branch with its
    # expected v0 (task state). It clears SP, applies normal message/frame
    # bookkeeping, and calls the original scheduler exactly once.
    source = source.replace(signature, "RECOMP_FUNC void jfg_fixed_rsp_handler(")
    source = source.replace(failed_yield, failed_yield + f"""
    if ((MEM_W(4, ctx->r5) & 3) == 2) {{
        ctx->r2 = U64(S32(MEM_W(4, ctx->r5)));
        jfg_note_late_graphics_yield((unsigned)ctx->r5);
        goto {normal_completion};
    }}""")
    return ("extern void jfg_note_late_graphics_yield(unsigned task);\n"
            + f"const unsigned jfg_rsp_handler_address = 0x{entry:08x}U;\n" + source)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generated-root", type=Path, required=True)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--source", action="store_true")
    modes.add_argument("--output", type=Path)
    args = parser.parse_args()
    inputs = handler_source(args.generated_root)
    if args.source:
        print(inputs[0].as_posix())
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(build_variant(*inputs), encoding="utf-8")

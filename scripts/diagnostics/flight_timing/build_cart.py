"""Build the private US flight logger from the hardware-qualified SummerCart v4 image."""
import argparse
import hashlib
import struct
import subprocess
import tempfile
from pathlib import Path

from elftools.elf.elffile import ELFFile

SOURCE = Path(__file__).resolve().parent
V4_SHA256 = "44c68e08f78691f5885c162978120dfda65b6fda6d1f10f0a72991d90a6e6c54"
EXTENSION = 0x80682000
EXTENT = 0x5000
PAYLOAD = 0x80680000


def jump(address):
    return 0x08000000 | ((address >> 2) & 0x03ffffff)


def build(v4, output, zig, *, ground=False, workload=False, task_counters=False, scene=False, task_irqs=False):
    if sum((ground, workload, task_counters, scene, task_irqs)) > 1:
        raise ValueError("Choose one timing profile")
    defines = []
    if ground:
        defines.append("-DJFG_GROUND_TIMING=1")
    if scene:
        defines.append("-DJFG_SCENE_TIMING=1")
    if workload or task_counters or scene or task_irqs:
        defines.append("-DJFG_WORKLOAD_TIMING=1")
    if task_irqs:
        defines.append("-DJFG_TASK_IRQS=1")
    if task_counters or task_irqs:
        defines.append("-DJFG_TASK_COUNTERS=1")
    image = bytearray(v4.read_bytes())
    if hashlib.sha256(image).hexdigest() != V4_SHA256:
        raise ValueError("Expected the hardware-qualified US JFG Timing v4 image")
    start = len(image) - 0x8000
    if image[start:start + EXTENT] != b"\xff" * EXTENT:
        raise ValueError("Private observer ROM area is occupied")
    loader = len(image) - 0x1000
    payload = loader + 0x200
    first = bytes.fromhex("400b48003c08a068")
    frame = image.index(first, payload, payload + 0x500)
    if image.count(first, payload, payload + 0x500) != 1:
        raise ValueError("Ambiguous frame hook")
    resume = PAYLOAD + (frame - payload) + 8
    flags = [str(zig), "cc", "-g", "-target", "mips-freestanding-none", "-march=mips3",
             "-mabi=32", "-msoft-float", "-mfp32", "-mno-abicalls", "-fno-pic", "-G0",
             "-ffreestanding", "-fno-builtin", "-fno-stack-protector", "-Os"]
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        for name in ("bridge.S", "cart.c", "copy.S"):
            if name.endswith(".c"):
                # Invoke clang's frontend with the N64 integer-only O32 ABI.
                subprocess.run([str(zig), "clang", "-cc1", "-triple", "mips-unknown-none",
                                "-target-cpu", "mips3", "-target-abi", "o32", "-target-feature", "+soft-float", "-target-feature", "+noabicalls",
                                "-mrelocation-model", "static", "-mllvm", "-mips-ssection-threshold=0",
                                *defines,
                                "-ffreestanding", "-fno-builtin", "-Oz", "-S", str(SOURCE / name), "-o", "cart.s"],
                               cwd=work, check=True)
            source = "cart.s" if name.endswith(".c") else str(SOURCE / name)
            subprocess.run([*flags, *(defines if name == "bridge.S" else []), "-c", source, "-o", name + ".o"],
                           cwd=work, check=True)
        script = work / "flight.ld"
        script.write_text(
            f"V4_FRAME_CONTINUATION = 0x{resume:x};\n"
            "SECTIONS { . = 0x80682000; .observer : { *(.text*) *(.rodata*) *(.data*) *(.sdata*) } "
            ". = ALIGN(32); .zero (NOLOAD) : { *(.bss*) *(.sbss*) *(COMMON) } "
            "/DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.eh_frame*) } }\n",
            encoding="ascii")
        subprocess.run([*flags, "-nostdlib", "-static", "-Wl,-T,flight.ld", "-Wl,-e,frame_entry",
                        "bridge.S.o", "cart.c.o", "-o", "flight.elf"], cwd=work, check=True)
        with (work / "flight.elf").open("rb") as stream:
            elf = ELFFile(stream)
            code = elf.get_section_by_name(".observer")
            zero = elf.get_section_by_name(".zero")
            if elf.little_endian or code["sh_addr"] != EXTENSION or zero["sh_addr"] + zero["sh_size"] > EXTENSION + EXTENT:
                raise ValueError("Observer exceeds private Expansion Pak allocation")
            symbols = elf.get_section_by_name(".symtab")
            entry = symbols.get_symbol_by_name("frame_entry")[0]["st_value"]
            body = code.data()
        with (work / "copy.S.o").open("rb") as stream:
            elf = ELFFile(stream)
            assert elf.get_section_by_name(".rel.text") is None
            copy = elf.get_section_by_name(".text").data()
    if len(copy) > 0x100:
        raise ValueError("Extension loader exceeds v4 padding")
    # All writes are outside the CIC's original checksum window.
    image[start:start + EXTENT] = body.ljust(EXTENT, b"\0")
    old = bytes.fromhex("3c0f806801e0000800000000")
    if image.count(old, loader, loader + 0x100) != 1:
        raise ValueError("Missing v4 initialization handoff")
    handoff = image.index(old, loader, loader + 0x100)
    image[handoff:handoff+8] = struct.pack(">II", jump(0xb1fff100), 0)
    image[loader+0x100:loader+0x100+len(copy)] = copy
    image[frame:frame+8] = struct.pack(">II", jump(entry), 0)
    with output.open("xb") as stream:
        stream.write(image)
    print(hashlib.sha256(image).hexdigest(), output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("v4", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--zig", default="zig")
    profiles = parser.add_mutually_exclusive_group()
    profiles.add_argument("--task-irqs", action="store_true", help="pair kernel interrupt service with task callbacks and RDP counters")
    profiles.add_argument("--task-counters", action="store_true", help="record individual task and RDP counters")
    profiles.add_argument("--workload", action="store_true", help="trace scheduler, graphics wait and VI sync timings")
    profiles.add_argument("--scene", action="store_true", help="trace player position, input and scheduler timing across rooms")
    profiles.add_argument("--ground", action="store_true", help="trace ZombieAnt and Juno control updates in Swamp bog")
    args = parser.parse_args()
    build(args.v4, args.output, args.zig, ground=args.ground, workload=args.workload, task_counters=args.task_counters, scene=args.scene, task_irqs=args.task_irqs)

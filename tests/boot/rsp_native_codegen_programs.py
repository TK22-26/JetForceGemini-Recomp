"""Check that independent RSP images keep their own alignment and lookahead."""
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile


def kernel_ranges(generator, first, output, *more):
    subprocess.run([generator, first, output, *more], check=True)
    contents = output.read_text(encoding="utf-8")
    return [(int(start), int(size)) for start, size in re.findall(
        r"\{(\d+)u, (\d+)u, block_\d+\}", contents)]


def main():
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        first, second = root / "first.bin", root / "second.bin"
        # An odd first length makes the second entry alignment observable.
        first.write_bytes(b"".join(struct.pack(">I", 0x24420000 + i) for i in range(9)))
        second.write_bytes(b"".join(struct.pack(">I", 0x24630000 + i) for i in range(13)))
        blocks_a = kernel_ranges(sys.argv[1], first, root / "a.h")
        blocks_b = kernel_ranges(sys.argv[1], second, root / "b.h")
        combined = kernel_ranges(sys.argv[1], first, root / "both.h", second)
        expected = blocks_a + [(9 + start, size) for start, size in blocks_b]
        if not blocks_a or not blocks_b or sorted(combined) != sorted(expected):
            raise AssertionError((blocks_a, blocks_b, combined))


if __name__ == "__main__":
    main()

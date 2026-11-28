"""Build a synthetic, ROM-free input for the production RSP kernel compiler."""
from pathlib import Path
import random
import struct
import sys

rng = random.Random(0x351FE27B)
words = []
for block in range(72):
    count = 5 + block % 26
    for index in range(count):
        bits = rng.getrandbits(32)
        if index == count - 1:
            word = 0x10C6FFFC  # Conditional branch at the end of a kernel.
        elif index == 0:
            word = 0x8C270000  # Load register 7, consumed by the next operation.
        elif index == 1:
            word = 0x24E70001
        elif index % 5 == 0:
            word = (rng.choice([32, 33, 35, 36, 37, 40, 41, 43]) << 26) | (1 << 21) | (bits & 0x001F001F)
        elif index % 5 == 1:
            word = (rng.choice([0x32, 0x3A]) << 26) | (1 << 21) | (bits & 0x001F07FF) | (rng.randrange(12) << 11)
        elif index % 5 == 2:
            word = (rng.randrange(8, 16) << 26) | (bits & 0x03FFFFFF)
        elif index % 5 == 3:
            word = (bits & 0x03FFFFC0) | rng.choice([0, 2, 3, 4, 6, 7, 32, 33, 34, 35, 36, 37, 38, 39, 42, 43])
        else:
            word = 0x4A000000 | (bits & 0x01FFFFC0) | rng.choice([0, 4, 5, 8, 13, 15, 16, 17, 20, 32, 33, 36, 37, 39, 44, 49, 52, 54, 55])
        words.append(word)
    words.append(0x0000000D)  # Device-visible BREAK ends a local region.
Path(sys.argv[1]).write_bytes(struct.pack(f">{len(words)}I", *words))

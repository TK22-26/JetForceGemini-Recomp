"""Decode Original RSP bus observations from one recomp scene trace, in capture order."""
import argparse
import json
from pathlib import Path

COUNTERS = ("visible_line_starts", "instruction_misses", "data_misses", "writebacks",
            "uncached_accesses_including_mmio")
VIDEO = ("control", "origin", "width", "x_scale", "y_scale", "horizontal_window",
         "vertical_window")


def decode(lines):
    started = None
    unpaired_starts = unpaired_interrupts = 0
    segments = []
    for number, line in enumerate(lines, 1):
        fields = line.split()
        if fields[1:2] != ["scene-rsp-bus"]:
            continue
        if len(fields) != 18:
            raise ValueError(f"Invalid bus record at line {number}")
        row = [int(word, 16) for word in fields[2:]]
        launch, observed, kind, irq = row[:4]
        if irq == 0:
            unpaired_starts += started is not None
            started = row
            continue
        if irq != 1:
            raise ValueError(f"Invalid interrupt flag at line {number}")
        if started is None or (launch, kind) != (started[0], started[2]):
            unpaired_interrupts += 1
            unpaired_starts += started is not None
            started = None
            continue
        deltas = [end - begin for begin, end in zip(started[11:], row[11:])]
        if observed < started[1] or min(deltas) < 0:
            raise ValueError(f"Nonmonotonic counter within task at line {number}")
        segments.append({
            "launch_count": launch, "task_type": kind,
            "observation_duration_count_ticks": observed - started[1],
            "video_at_start": dict(zip(VIDEO, started[4:11])),
            "video_at_interrupt": dict(zip(VIDEO, row[4:11])),
            **dict(zip(COUNTERS, deltas)),
        })
        started = None
    return {"segments": segments, "unpaired_starts": unpaired_starts + (started is not None),
            "unpaired_interrupts": unpaired_interrupts}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    args = parser.parse_args()
    with args.trace.open(encoding="utf-8") as stream:
        print(json.dumps(decode(stream), indent=2))


if __name__ == "__main__":
    main()

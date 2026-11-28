"""Measure room 118 ground control updates using guest Count or native wall time."""
import argparse
import csv
import json
import math
import struct
from collections import Counter, defaultdict
from pathlib import Path

from analyze import cart_rows, interval, native_rows, COUNT_HZ


def position(row):
    return tuple(struct.unpack(">f", struct.pack(">I", row[key]))[0] for key in ("x", "y", "z"))


def input_phase(row):
    x, y = struct.unpack(">bb", struct.pack(">H", row["stick_xy"]))
    if max(abs(x), abs(y)) <= 8:
        return "neutral"
    if abs(x) <= 20 and abs(y) >= 50:
        return "forward" if y > 0 else "back"
    if abs(y) <= 20 and abs(x) >= 50:
        return "right" if x > 0 else "left"
    return "other"


def samples(pairs):
    count = len(pairs)
    seconds = sum(span["seconds"] for _, _, span in pairs)
    if not count or not seconds:
        return {}
    distance = 0.0
    for a, b, _ in pairs:
        p, q = position(a), position(b)
        distance += math.hypot(q[0]-p[0], q[2]-p[2])
    return {"intervals": count, "seconds": seconds, "updates_per_s": count/seconds,
            "stages_per_s": sum(span["stages"] for _, _, span in pairs)/seconds,
            "horizontal_units_per_s": distance/seconds, "horizontal_units_per_update": distance/count,
            "timestep_counts": dict(Counter(a["dt"] for a, _, _ in pairs)),
            "first_seq": pairs[0][0]["seq"], "last_seq": pairs[-1][1]["seq"]}


def report(rows, limit=30):
    if limit < 1:
        raise ValueError("Positive sample size required")
    previous = None
    tracks = defaultdict(list)
    gaps = []
    epoch = 0
    for row in rows:
        if (row["event"], row["species"]) not in ((1, 3), (3, 4)) or row["room"] != 118:
            raise ValueError("Unexpected actor or room")
        if not all(map(math.isfinite, position(row))):
            raise ValueError("Nonfinite position")
        if previous and row["boot"] == previous["boot"] and row["seq"] != previous["seq"]+1:
            if row["seq"] <= previous["seq"]:
                raise ValueError("Duplicate or out-of-order event")
            gaps.append([row["boot"], previous["seq"]+1, row["seq"]-1])
            epoch += 1
        tracks[(row["boot"], row["species"], row["actor"], epoch)].append(row)
        previous = row
    actors = []
    for (boot, species, address, epoch), track in tracks.items():
        windows = defaultdict(list)
        for a, b in zip(track, track[1:]):
            span = interval(a, b)
            phase = input_phase(a)
            # Do not bridge button/stick phase changes, retrace gaps, or room re-entry.
            if ("seconds" not in span or not 0 < span["seconds"] < 0.35 or span["stages"] > 8 or
                    input_phase(b) != phase or a["buttons"] != b["buttons"]):
                continue
            runs = windows[phase]
            if not runs or runs[-1][-1][1]["seq"] != a["seq"]:
                runs.append([])
            runs[-1].append((a, b, span))
        stats = {}
        for phase, runs in windows.items():
            good = next((items for items in runs if len(items) >= limit), None)
            if good:
                stats[phase] = samples(good[:limit])
        actors.append({"boot": boot, "species": "Juno" if species == 4 else "ZombieAnt",
                       "actor": address, "epoch": epoch, "rows": len(track), "spawn": position(track[0]),
                       "first_windows": stats})
    return {"rows": len(rows), "gaps": gaps, "intervals_per_window": limit, "actors": actors}


def frame_control(directory, limit=80):
    groups = defaultdict(list)
    with (directory/"frames.csv").open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            row = {k: int(v) for k,v in row.items()}
            if row["room"] == 118 and row["mode"] == 16:
                groups[row["boot"]].append(row)
    result = {}
    for boot, frames in groups.items():
        runs = []
        for a, b in zip(frames, frames[1:]):
            dt = (b["count"]-a["count"]) & 0xffffffff
            if (b["seq"] != a["seq"]+1 or not 0 < dt < COUNT_HZ*0.35 or
                    (b["vi"]-a["vi"]) & 0xffffffff > 20):
                continue
            if not runs or runs[-1][-1][1]["seq"] != a["seq"]:
                runs.append([])
            runs[-1].append((a, b, dt))
        good = next((run[:limit] for run in runs if len(run) >= limit), None)
        if good:
            elapsed = sum(dt for _,_,dt in good)/COUNT_HZ
            result[boot] = {"frames": limit, "seconds": elapsed, "frame_returns_per_s": limit/elapsed,
                            "stages_per_s": sum((b["stage"]-a["stage"]) & 0xffffffff for a,b,_ in good)/elapsed}
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, help="cartridge capture directory or native TSV file")
    parser.add_argument("--intervals", type=int, default=30)
    args = parser.parse_args()
    cart = args.trace.is_dir()
    rows, metadata = (cart_rows if cart else native_rows)(args.trace, ground=True)
    result = report(rows, args.intervals)
    result["metadata"] = metadata
    if cart:
        result["frames"] = frame_control(args.trace)
    print(json.dumps(result, indent=2, allow_nan=False))

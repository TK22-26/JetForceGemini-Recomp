"""Summarize a contiguous window of physical SummerCart scheduler records."""
import argparse
import csv
import json
import statistics
from collections import Counter
from pathlib import Path

from analyze import COUNT_HZ
from capture import WORKLOAD_COLUMNS


def delta(end, start):
    return (end - start) & 0xffffffff


def report(rows):
    if len(rows) < 2:
        raise ValueError("At least two scheduler records are required")
    phases = {name: [] for name in (
        "update", "before_wait", "graphics_wait", "after_wait", "vi_sync",
        "graphics_start_to_handler", "audio_start_to_handler"
    )}
    retraces = Counter()
    for previous, current in zip(rows, rows[1:]):
        if (previous["boot"] != current["boot"] or previous["room"] != current["room"] or
                current["seq"] != previous["seq"] + 1 or
                delta(current["stage"], previous["stage"]) != 1):
            raise ValueError("Window crosses a boot, room, missing record or skipped stage")
        ticks = delta(current["count"], previous["count"])
        vi = delta(current["vi"], previous["vi"])
        if not ticks or vi >= 4200 or abs(ticks/COUNT_HZ - vi/60) > max(0.1, vi/60*0.015):
            raise ValueError("VI and Count disagree or a Count wrap is ambiguous")
        cuts = (previous["count"], current["wait_enter"], current["wait_return"],
                current["sync_enter"], current["count"])
        parts = [delta(b, a) for a, b in zip(cuts, cuts[1:])]
        if sum(parts) != ticks:
            raise ValueError("Graphics wait and sync timestamps lie outside this update")
        if current["anomalies"] != previous["anomalies"]:
            raise ValueError("Task pairings changed inside the selected window")
        for name, value in zip(("before_wait", "graphics_wait", "after_wait", "vi_sync"), parts):
            phases[name].append(value)
        phases["update"].append(ticks)
        phases["graphics_start_to_handler"].append(delta(current["gfx_ticks"], previous["gfx_ticks"]))
        phases["audio_start_to_handler"].append(delta(current["audio_ticks"], previous["audio_ticks"]))
        retraces[vi] += 1
    return {
        "boot": rows[0]["boot"], "room": rows[0]["room"],
        "first_seq": rows[0]["seq"], "last_seq": rows[-1]["seq"],
        "intervals": len(rows) - 1, "vi_histogram": dict(sorted(retraces.items())),
        "mean_ms": {name: statistics.mean(values)*1000/COUNT_HZ for name, values in phases.items()},
        "median_ms": {name: statistics.median(values)*1000/COUNT_HZ for name, values in phases.items()}
    }


def scheduler_events(rows):
    counts = Counter()
    sizes = Counter()
    notification_offsets = []
    wait_return_offsets = []
    for previous, current in zip(rows, rows[1:]):
        for field, high_name, low_name in (
                ("submitted", "graphics_submissions", "audio_submissions"),
                ("handled", "rsp_handlers", "dp_handlers")):
            counts[high_name] += ((current[field] >> 16) - (previous[field] >> 16)) & 0xffff
            counts[low_name] += (current[field] - previous[field]) & 0xffff
        if (current["handled"] - previous["handled"]) & 0xffff:
            final_dp = delta(current["last_dp"], previous["count"])
            if final_dp > delta(current["count"], previous["count"]):
                raise ValueError("Final DP callback lies outside its update")
            notification_offsets.append(final_dp)
            wait_return_offsets.append(delta(current["wait_return"], previous["count"]) - final_dp)
        sizes[current["gfx_raw_size"]] += 1

    def mean_ms(ticks):
        return statistics.mean(ticks) * 1000 / COUNT_HZ if ticks else None

    return {
        "task_counts": dict(counts),
        "last_graphics_raw_size": dict(sorted(sizes.items())),
        "intervals_with_dp": len(notification_offsets),
        "mean_previous_sync_to_final_dp_handler_ms": mean_ms(notification_offsets),
        "mean_final_dp_handler_to_graphics_wait_return_ms": mean_ms(wait_return_offsets),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("events", type=Path)
    parser.add_argument("--boot", type=int, help="required when the CSV contains multiple boots")
    parser.add_argument("--first-seq", type=int, default=1)
    parser.add_argument("--intervals", type=int, default=160)
    args = parser.parse_args()
    if min(args.first_seq, args.intervals) < 1:
        parser.error("Sequence and interval count must be positive")
    with args.events.open(newline="", encoding="utf-8") as stream:
        reader = csv.DictReader(stream)
        if reader.fieldnames != WORKLOAD_COLUMNS:
            parser.error("Expected the events.csv from a --workload recording")
        rows = [{key: int(value) for key, value in row.items()} for row in reader]
    if args.boot is None and len({r["boot"] for r in rows}) != 1:
        parser.error("Select one boot with --boot")
    window = [row for row in rows if (args.boot is None or row["boot"] == args.boot)
              and args.first_seq <= row["seq"] <= args.first_seq + args.intervals]
    if len(window) != args.intervals + 1:
        parser.error("Requested window is incomplete")
    try:
        result = report(window)
        result.update(scheduler_events(window))
        print(json.dumps(result, indent=2))
    except ValueError as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()

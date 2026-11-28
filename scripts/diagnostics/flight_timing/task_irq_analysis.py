"""Summarize paired US console task events from capture.py --task-irqs."""
import argparse
import csv
import json
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median

from capture import TASK_IRQ_COLUMNS


def ticks(after, before):
    delta = (after - before) & 0xFFFFFFFF
    if delta >= 0x80000000:
        raise ValueError("Ambiguous Count interval")
    return delta


def summarize(rows):
    groups = defaultdict(list)
    previous = {}
    missing = Counter()
    for row in rows:
        boot, seq = row["boot"], row["seq"]
        if boot in previous:
            if seq <= previous[boot]:
                raise ValueError("Expected increasing sequences per boot")
            missing[boot] += seq - previous[boot] - 1
        previous[boot] = seq
        kind = {1: "graphics", 2: "audio", 3: "display"}[row["kind"]]
        if kind == "graphics" and row["sp_status"] & 0x100:
            kind = "graphics_yield"
        groups[boot, row["room"], row["pause"], kind].append(row)
    report = []
    for (boot, room, pause, kind), group in sorted(groups.items()):
        paired = [r for r in group if r["irq_count"]]
        delivery = [ticks(r["count"], r["irq_count"]) for r in paired]
        entry = dict(boot=boot, room=room, pause=pause, kind=kind, rows=len(group),
                     paired=len(paired), unpaired=len(group) - len(paired))
        if paired:
            entry["median_kernel_to_callback_ms"] = median(delivery) / 46875
            if kind != "display":
                entry["median_sdk_start_to_kernel_ms"] = median(
                    ticks(r["irq_count"], r["start"]) for r in paired) / 46875
                # On SP rows these are modular 24-bit counter deltas. On
                # display rows the wire values are absolute counter samples.
                entry["median_dpc_counter_delta"] = {name: median(r[name] for r in paired)
                    for name in ("dpc_clock", "dpc_buffer", "dpc_pipe", "dpc_tmem")}
        report.append(entry)
    return {"groups": report, "interior_sequence_gaps": dict(missing)}


def summarize_updates(events, frames, first_stage=None, last_stage=None):
    """Compare kernel observations to the two game sync returns enclosing them."""
    per_stage = defaultdict(list)
    boundary_gaps = set()
    last_event = {}
    for row in events:
        key = (row["boot"], row["stage"])
        previous_event = last_event.get(row["boot"])
        if previous_event is not None and row["seq"] != previous_event["seq"] + 1:
            boundary_gaps.add((row["boot"], previous_event["stage"]))
            boundary_gaps.add(key)
        per_stage[key].append(row)
        last_event[row["boot"]] = row
    previous = {}
    phases = defaultdict(list)
    exclusions = Counter()
    for frame in frames:
        boot, stage = frame["boot"], frame["stage"]
        prior = previous.get(boot)
        previous[boot] = frame
        if ((first_stage is not None and stage < first_stage) or
                (last_stage is not None and stage > last_stage)):
            continue
        if prior is None or prior["stage"] + 1 != stage or prior["seq"] + 1 != frame["seq"]:
            exclusions["missing_previous_sync"] += 1
            continue
        rows = per_stage[boot, stage]
        if not rows or any(not row["irq_count"] for row in rows):
            exclusions["missing_or_unpaired_event"] += 1
            continue
        if (boot, stage) in boundary_gaps:
            exclusions["incomplete_events"] += 1
            continue
        if prior["room"] != frame["room"] or any(row["room"] != frame["room"] or
                row["pause"] != rows[0]["pause"] for row in rows):
            exclusions["transition"] += 1
            continue
        display = [row for row in rows if row["kind"] == 3]
        period = ticks(frame["count"], prior["count"])
        if not display:
            exclusions["missing_display"] += 1
            continue
        last = display[-1]
        offset = (last["irq_count"] - prior["count"]) & 0xffffffff
        if offset > period:
            exclusions["display_outside_syncs"] += 1
            continue
        graphics = [row for row in rows if row["kind"] == 1]
        if not graphics:
            exclusions["missing_graphics"] += 1
            continue
        phases[boot, frame["room"], rows[0]["pause"]].append({
            "retraces": ticks(frame["vi"], prior["vi"]),
            "period_ms": period / 46875,
            "final_dp_kernel_ms": offset / 46875,
            "final_dp_dispatch_ms": ticks(last["count"], last["irq_count"]) / 46875,
            "graphics_ms": sum(ticks(row["irq_count"], row["start"]) for row in graphics) / 46875,
            **{name: sum(row[name] for row in graphics) for name in
               ("dpc_clock", "dpc_buffer", "dpc_pipe", "dpc_tmem")},
        })
    return {"excluded_updates": dict(exclusions), "groups": [
        {"boot": boot, "room": room, "pause": pause, "updates": len(samples),
         "retraces": dict(Counter(s["retraces"] for s in samples)),
         "medians": {key: median(s[key] for s in samples) for key in samples[0] if key != "retraces"}}
        for (boot, room, pause), samples in sorted(phases.items())]}


def read(path, frames=None, first_stage=None, last_stage=None):
    with path.open(newline="", encoding="utf-8") as stream:
        reader = csv.DictReader(stream)
        if reader.fieldnames != TASK_IRQ_COLUMNS:
            raise ValueError("Expected the paired task IRQ capture schema")
        events = [{k: int(v) for k, v in row.items()} for row in reader]
    report = summarize(events)
    if frames is not None:
        with frames.open(newline="", encoding="utf-8") as stream:
            samples = ({k: int(v) for k, v in row.items()} for row in csv.DictReader(stream))
            report["updates"] = summarize_updates(events, samples, first_stage, last_stage)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("events", type=Path)
    parser.add_argument("--frames", type=Path, help="companion frames.csv from the same recording")
    parser.add_argument("--first-stage", type=int)
    parser.add_argument("--last-stage", type=int)
    args = parser.parse_args()
    if (args.first_stage is not None or args.last_stage is not None) and args.frames is None:
        parser.error("--first-stage and --last-stage need --frames")
    if args.first_stage is not None and args.last_stage is not None and args.first_stage > args.last_stage:
        parser.error("--last-stage must be at or after --first-stage")
    print(json.dumps(read(args.events, args.frames, args.first_stage, args.last_stage), indent=2))

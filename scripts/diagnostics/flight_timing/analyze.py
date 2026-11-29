"""Measure observed flight events and compare uniquely matched initial actor states."""
import argparse
import csv
import json
import math
import struct
from difflib import SequenceMatcher
from collections import Counter
from pathlib import Path

from capture import COLUMNS, GROUND_COLUMNS

UNKNOWN = 0x80000000
COUNT_HZ = 46_875_000
EVENTS = ["", "update", "shot", "passes_away", "fall_update", "contact", "remove", "free_request"]


def native_rows(path, *, ground=False):
    profile = "ground" if ground else "flight"
    columns = GROUND_COLUMNS if ground else COLUMNS
    rows = []
    session = False
    clipped = False
    with path.open(encoding="ascii") as stream:
        if not stream.readline().startswith("jfg-gameplay-trace-v1\t"):
            raise ValueError("Unknown native trace")
        for line in stream:
            cells = line.rstrip("\n").split("\t")
            if cells[:1] == ["limit"]:
                clipped = True
                continue
            if len(cells) < 2:
                raise ValueError("Truncated native trace")
            if cells[1] == profile + "-session":
                if session or cells[2:] != ["1"]:
                    raise ValueError("Invalid native session")
                session = True
            if cells[1] == profile + "-v1":
                if not session or len(cells) != 20:
                    raise ValueError("Invalid native event")
                *words, packed, host = [int(value, 16) for value in cells[2:]]
                rows.append(dict(zip(columns, [1, *words, packed >> 8, packed & 255, host], strict=True)))
    if not session:
        raise ValueError(f"No {profile} recording in native trace")
    return rows, {"trace_limit_reached": clipped}


def cart_rows(directory, *, ground=False):
    with (directory / "events.csv").open(encoding="utf-8", newline="") as stream:
        reader = csv.DictReader(stream)
        if reader.fieldnames != (GROUND_COLUMNS if ground else COLUMNS):
            raise ValueError("Unknown cartridge event schema")
        rows = [{k: int(v) if v else None for k, v in row.items()} for row in reader]
    result = directory / "result.json"
    return rows, json.loads((result if result.exists() else directory / "live.json").read_text())


def interval(start, end):
    vi = (end["vi"] - start["vi"]) & 0xffffffff
    result = {"from_seq": start["seq"], "to_seq": end["seq"], "vi": vi,
              "stages": (end["stage"] - start["stage"]) & 0xffffffff}
    if start["host_ns"] is not None:
        ns = end["host_ns"] - start["host_ns"]
        if ns < 0:
            raise ValueError("Host clock went backwards")
        result.update(host_ns=ns, seconds=ns / 1e9)
    elif vi < 4200:
        ticks = (end["count"] - start["count"]) & 0xffffffff
        # The NTSC VI counter bounds the interval well inside one 32-bit Count wrap.
        # Allow jitter across retrace boundaries, reject stalled/inconsistent clocks.
        if abs(ticks / COUNT_HZ - vi / 60) <= max(0.1, vi / 60 * 0.015):
            result.update(count_ticks=ticks, seconds=ticks / COUNT_HZ)
        else:
            result["clock_limit"] = "Count and VI interval disagree"
    else:
        result["clock_limit"] = "32-bit Count wrap count is ambiguous"
    return result


def analyze(rows, metadata):
    tracks, active = [], {}
    gaps = []
    last = None
    group = 0
    group_start = 0
    generation = Counter()
    for row in sorted(rows, key=lambda r: (r["boot"], r["seq"])):
        if row["event"] not in range(1, 8) or row["species"] not in (1, 2):
            raise ValueError("Unknown flight event or species")
        boot = row["boot"]
        new_boot = last is None or last["boot"] != boot
        expected = 1 if new_boot else last["seq"] + 1
        if row["seq"] < expected:
            raise ValueError("Duplicate sequence number")
        if row["seq"] > expected:
            gaps.append({"boot": boot, "first": expected, "last": row["seq"] - 1})
        if (new_boot or row["seq"] != expected or last["room"] != row["room"] or
                (row["vi"] - last["vi"]) & 0xffffffff > 300):
            active.clear()
        if not active:
            group += 1
            group_start = row["stage"]
        key = (boot, row["actor"])
        identity = [row[k] for k in ("room", "species", "asset", "control")]
        previous = active.get(key)
        if previous:
            prior = previous["rows"][-1]
            age = (row["vi"] - prior["vi"]) & 0xffffffff
            old_health, new_health = prior["health"], row["health"]
            revived = (row["event"] == 1 and old_health != UNKNOWN and
                       (old_health == 0 or old_health > 0x7fffffff) and 0 < new_health < 0x80000000)
        if previous is None or previous["identity"] != identity or age > 300 or revived:
            generation[key] += 1
            track = {"boot": boot, "actor": row["actor"], "part": generation[key],
                     "identity": identity, "encounter": group,
                     "first_stage_offset": (row["stage"] - group_start) & 0xffffffff, "rows": []}
            active[key] = track
            tracks.append(track)
        active[key]["rows"].append(row)
        if row["event"] == 7:
            del active[key]
        last = row
    for t in tracks:
        data = t.pop("rows")
        t["events"] = dict(Counter(EVENTS[r["event"]] for r in data))
        t["first_seq"], t["last_seq"] = data[0]["seq"], data[-1]["seq"]
        updates = [r for r in data if r["event"] == 1]
        t["initial_state"] = None
        if updates and data[0]["event"] == 1:
            t["initial_state"] = [updates[0][k] for k in ("room","species","asset","x","y","z","vx","vy","vz","health")]
        t["updates"] = [{"timestep": a["dt"], **interval(a, b)} for a, b in zip(updates, updates[1:])]
        t["motion_prefix"] = [tuple(r[k] for k in ("x", "y", "z", "vx", "vy", "vz")) for r in updates[:512]]
        boundary = next((row["seq"] for row in data if row["event"] in (2, 3, 4, 5, 6, 7)), None)
        t["uninterrupted_updates"] = sum(boundary is None or row["seq"] < boundary for row in updates)
        phases = {}
        first_damage = None
        health_pair = None
        previous_known = None
        for row in data:
            event = EVENTS[row["event"]]
            health = row["health"]
            if health != UNKNOWN:
                signed = health - 2**32 if health >= 2**31 else health
                if previous_known and signed < previous_known[0] and first_damage is None:
                    first_damage = interval(previous_known[1], row)
                if previous_known and previous_known[0] > 0 >= signed and health_pair is None:
                    health_pair = interval(previous_known[1], row)
                previous_known = signed, row
            if event == "shot" and "fall_update" not in phases:
                phases["last_shot_before_fall"] = row
            phases.setdefault(event, row)
        t["first_observed_health_decrease_window"] = first_damage
        t["observed_health_crossing_window"] = health_pair
        t["event_states"] = {
            label: [row[k] for k in ("x","y","z","vx","vy","vz","health")]
            for label, row in phases.items() if label != "update"
        }
        t["timings"] = {}
        for a, b in (("last_shot_before_fall","fall_update"),("fall_update","contact"),
                     ("fall_update","remove"),("fall_update","free_request"),("contact","free_request")):
            if a in phases and b in phases and phases[a]["seq"] < phases[b]["seq"]:
                t["timings"][a+"_to_"+b] = interval(phases[a], phases[b])
    return {"capture": metadata, "row_count": len(rows), "sequence_gaps": gaps, "actors": tracks}


def flight_window(track, steps):
    intervals = track["updates"][:steps]
    points = track["motion_prefix"][:steps+1]
    coords = [struct.unpack(">3f", struct.pack(">3I", *words[:3])) for words in points]
    length = sum(math.dist(u, v) for u, v in zip(coords, coords[1:]))
    if any("seconds" not in row for row in intervals) or not math.isfinite(length):
        return None
    clock = "count_ticks" if "count_ticks" in intervals[0] else "host_ns"
    units = sum(row[clock] for row in intervals)
    if not units:
        return None
    elapsed = units / (COUNT_HZ if clock == "count_ticks" else 1e9)
    return {"from_seq": intervals[0]["from_seq"], "to_seq": intervals[-1]["to_seq"],
            clock: units, "seconds": elapsed, "game_units_traveled": length, "units_per_s": length/elapsed,
            "updates_per_s": steps/elapsed,
            "timesteps": dict(Counter(row["timestep"] for row in intervals))}


def compare(a, b, same_checkpoint=False):
    def complete_prefix(report):
        return (report["actors"] and not report["sequence_gaps"] and
                len({track["boot"] for track in report["actors"]}) == 1 and
                min(track["first_seq"] for track in report["actors"]) == 1)

    anchored = same_checkpoint and complete_prefix(a) and complete_prefix(b)
    def signature(track):
        return tuple(track["identity"][:3])

    # Identify a route by consecutive equal IEEE position AND velocity words.
    # The first samples can differ when one observer attaches after actor creation.
    candidates = []
    for x in a["actors"]:
        for y in b["actors"]:
            if signature(x) != signature(y):
                continue
            xs, ys = x["motion_prefix"], y["motion_prefix"]
            blocks = SequenceMatcher(None, xs, ys, autojunk=False).get_matching_blocks()
            moving = [block for block in blocks if block.size >= 3 and
                      any(xs[i][:3] != xs[i+1][:3] for i in range(block.a, block.a+block.size-1))]
            initial = x["initial_state"] is not None and x["initial_state"] == y["initial_state"]
            if anchored and (not initial or x["encounter"] != y["encounter"] or
                             x["first_stage_offset"] != y["first_stage_offset"]):
                continue
            if moving or initial:
                candidates.append((x, y, max(moving, key=lambda block: block.size) if moving else None))
    left = Counter((x["boot"], x["first_seq"]) for x, _, _ in candidates)
    right = Counter((y["boot"], y["first_seq"]) for _, y, _ in candidates)
    matches = []
    for x, y, block in candidates:
        if left[x["boot"], x["first_seq"]] != 1 or right[y["boot"], y["first_seq"]] != 1:
            continue
        results = {}
        for name in x["timings"].keys() & y["timings"].keys():
            hw, pc = x["timings"][name], y["timings"][name]
            if "seconds" in hw and "seconds" in pc:
                results[name] = {"cart": hw, "native": pc}
                start, end = name.split("_to_")
                if all(x["event_states"][key] == y["event_states"][key] for key in (start, end)):
                    results[name]["native_minus_cart_s"] = pc["seconds"] - hw["seconds"]
                else:
                    results[name]["comparison_limit"] = "position, velocity or health differed at an endpoint"
        motion = None
        if block:
            samples = x["motion_prefix"][block.a:block.a+block.size]
            positions = [struct.unpack(">3f", struct.pack(">3I", *words[:3])) for words in samples]
            distance = sum(math.dist(p, q) for p, q in zip(positions, positions[1:]))
            hw = x["updates"][block.a:block.a+block.size-1]
            pc = y["updates"][block.b:block.b+block.size-1]
            if math.isfinite(distance) and all("count_ticks" in r for r in hw) and all("host_ns" in r for r in pc):
                ticks = sum(r["count_ticks"] for r in hw)
                nanos = sum(r["host_ns"] for r in pc)
                if ticks and nanos:
                    motion = {"matched_updates": block.size, "distance_game_units": distance,
                              "cart_ticks": ticks, "native_host_ns": nanos,
                              "cart_first_seq": hw[0]["from_seq"], "native_first_seq": pc[0]["from_seq"],
                              "cart_units_per_s": distance * COUNT_HZ / ticks,
                              "native_units_per_s": distance * 1e9 / nanos}
        cadence = None
        if x["initial_state"] is not None and x["initial_state"] == y["initial_state"]:
            steps = min(30, x["uninterrupted_updates"]-1, y["uninterrupted_updates"]-1)
            if steps > 0:
                cart_window, native_window = flight_window(x, steps), flight_window(y, steps)
                if cart_window and native_window:
                    cadence = {"update_intervals": steps, "cart": cart_window, "native": native_window,
                               "identical_positions_and_velocities":
                                   x["motion_prefix"][:steps+1] == y["motion_prefix"][:steps+1]}
        matches.append({"cart_first_seq": x["first_seq"], "native_first_seq": y["first_seq"],
                        "matched_by": ("checkpoint, encounter and first-update stage offset" if anchored else
                                       "moving trajectory" if block else "unique identical initial state"),
                        "matched_trajectory": motion, "flight_window_from_initial_state": cadence, "timings": results})
    return matches


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--cart", type=Path)
    cli.add_argument("--native", type=Path)
    cli.add_argument("--same-checkpoint", action="store_true",
                     help="both captures started from the same save and followed the same encounter order")
    cli.add_argument("--output", type=Path)
    args = cli.parse_args()
    if not (args.cart or args.native):
        cli.error("supply --cart and/or --native")
    result = {}
    if args.cart:
        result["cart"] = analyze(*cart_rows(args.cart))
    if args.native:
        result["native"] = analyze(*native_rows(args.native))
    if len(result) == 2:
        result["matches"] = compare(result["cart"], result["native"], args.same_checkpoint)
    payload = json.dumps(result, indent=2)
    if args.output:
        with args.output.open("x", encoding="utf-8") as stream:
            stream.write(payload + "\n")
    else:
        print(payload)

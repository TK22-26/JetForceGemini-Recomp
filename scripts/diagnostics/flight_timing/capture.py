"""Record the issue 48 scratch buffer from a USB-connected SummerCart64."""
import argparse
import contextlib
import csv
import gzip
import json
import struct
import subprocess
import time
from pathlib import Path

MAGIC = 0x4A463438
GROUND_MAGIC = 0x4A464741
WORKLOAD_MAGIC = 0x4A46574C
SCENE_MAGIC = 0x4A465343
TASK_MAGIC = 0x4A46544B
SIZE = 0x2000
CAPACITY = 48
HEADER = struct.Struct(">8I")
ROW = struct.Struct(">19I")
FIELDS = "seq count vi stage event actor control asset health x y z vx vy vz dt".split()
COLUMNS = ["boot", *FIELDS, "room", "species", "host_ns"]


GROUND_COLUMNS = [{"control": "stick_xy", "health": "buttons"}.get(c, c) for c in COLUMNS]


WORKLOAD_COLUMNS = (
    "boot seq count vi stage sync_enter sync_vi sync_queue wait_enter wait_return wait_queue "
    "gfx_ticks audio_ticks handled submitted last_dp gfx_raw_size room anomalies"
).split()


TASK_COLUMNS = (
    "boot seq count vi stage start task kind ucode data raw_size sp_status "
    "dpc_clock dpc_buffer dpc_pipe dpc_tmem flags room anomalies"
).split()


SCENE_COLUMNS = (
    "boot seq count vi stage last_dp gfx_ticks audio_ticks dp_events gfx_submissions "
    "player x y z stick_buttons asset_pause_mode gfx_raw_size room anomalies"
).split()


TASK_IRQ_MAGIC = 0x4A464952
TASK_IRQ_COLUMNS = [*("irq_count" if name == "ucode" else name for name in TASK_COLUMNS), "pause"]


def wire_profile(ground, workload, task_counters, scene=False, task_irqs=False):
    if sum((ground, workload, task_counters, scene, task_irqs)) > 1:
        raise ValueError("Choose one timing profile")
    if task_irqs:
        return TASK_IRQ_MAGIC, TASK_IRQ_COLUMNS
    if scene:
        return SCENE_MAGIC, SCENE_COLUMNS
    if task_counters:
        return TASK_MAGIC, TASK_COLUMNS
    if workload:
        return WORKLOAD_MAGIC, WORKLOAD_COLUMNS
    if ground:
        return GROUND_MAGIC, GROUND_COLUMNS
    return MAGIC, COLUMNS


def decode(raw, *, ground=False, workload=False, task_counters=False, scene=False, task_irqs=False):
    expected_magic, _ = wire_profile(ground, workload, task_counters, scene, task_irqs)
    if len(raw) != SIZE:
        raise ValueError("Short cartridge dump")
    magic, version, tag, published, attempted, dropped, drain, overlay = HEADER.unpack_from(raw, 0x1100)
    frame_magic, frame_tag = struct.unpack_from(">II", raw)
    if (magic, version, frame_magic, frame_tag) != (expected_magic, 1, 0x4A464754, tag) or not tag:
        return None
    if published > attempted or dropped > attempted or ((workload or task_counters or task_irqs or scene) and overlay != 1):
        return None
    rows = []
    for slot in range(CAPACITY):
        row = ROW.unpack_from(raw, 0x1140 + slot * ROW.size)
        seq = row[0]
        event, species = row[4], row[17] & 255
        if task_counters or task_irqs:
            valid_event = row[6] in (1, 2, 3)
        elif workload or scene:
            valid_event = True
        elif ground:
            valid_event = (event, species) in ((1, 3), (3, 4)) and row[17] >> 8 == 118
        else:
            valid_event = event in range(1, 8) and species in (1, 2)
        if (valid_event and seq and seq == row[-1] and row[16] == tag and
                seq % CAPACITY == slot and published - CAPACITY < seq <= published):
            if workload or task_counters or task_irqs or scene:
                values = [tag, *row[:16], row[17] >> 16, row[17] & 0xFFFF]
                if task_irqs:
                    values[16] &= 0xFFFF
                    values.append((row[15] >> 16) & 0xFF)
                rows.append(values)
            else:
                rows.append([tag, *row[:16], row[17] >> 8, row[17] & 255, ""])
    return {"boot": tag, "published": published, "attempted": attempted, "dropped": dropped,
            "max_drain_ticks": drain, "overlay": overlay}, sorted(rows, key=lambda row: row[1])


def frame_rows(raw):
    magic, tag, latest, version = struct.unpack_from(">4I", raw)
    if magic != 0x4A464754 or not tag or version != 1:
        return
    for seq in range(max(1, latest - 63), latest + 1):
        row = struct.unpack_from(">16I", raw, 256 + (seq % 64)*64)
        if row[0] == row[15] == seq and row[10] == tag:
            yield row[:12]


def status(path, value):
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(value, indent=2), encoding="utf-8")
    tmp.replace(path)


def dump(deployer, temp):
    temp.unlink(missing_ok=True)
    result = subprocess.run([str(deployer), "dump", "0x05000000", "0x2000", str(temp)],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=6)
    if result.returncode:
        raise OSError(result.stdout.decode(errors="replace")[-350:])
    raw = temp.read_bytes()
    if len(raw) != SIZE:
        raise ValueError("Short cartridge dump")
    return raw


def record(deployer, output, seconds, *, ground=False, workload=False, task_counters=False, current_boot=False, scene=False, task_irqs=False):
    _, columns = wire_profile(ground, workload, task_counters, scene, task_irqs)
    if seconds <= 0:
        raise ValueError("Capture duration must be positive")
    output.mkdir(parents=True, exist_ok=False)
    temp = output / "scratch.bin"
    baseline = dump(deployer, temp)
    old_magic, old_tag = struct.unpack_from(">II", baseline)
    (output / "before.bin").write_bytes(baseline)
    baseline_published = baseline_dropped = baseline_frame = 0
    if current_boot:
        packet = decode(baseline, ground=ground, workload=workload, task_counters=task_counters, scene=scene, task_irqs=task_irqs)
        if not packet:
            raise ValueError("The current cartridge buffer does not match the selected timing profile")
        baseline_published = packet[0]["published"]
        baseline_dropped = packet[0]["dropped"]
        baseline_frame = struct.unpack_from(">I", baseline, 8)[0]

    def selected_boot(tag):
        if current_boot:
            return tag == old_tag
        return old_magic != 0x4A464754 or tag != old_tag

    end = time.monotonic() + seconds
    boots, seen = {}, {}
    reads = errors = count = 0
    last_report = 0
    last_raw = baseline
    ready = {"armed": True, "baseline_tag": old_tag}
    if current_boot:
        ready["after_published"] = baseline_published
    status(output / "ready.json", ready)
    frame_seen = {old_tag: baseline_frame} if current_boot else {}
    frame_count = 0
    changed_boot = False
    with contextlib.ExitStack() as stack:
        stream = stack.enter_context((output / "events.csv").open("x", newline="", encoding="utf-8"))
        archive = stack.enter_context(gzip.open(output / "snapshots.gz", "xb"))
        if ground or workload or task_counters or task_irqs or scene:
            frames = stack.enter_context((output / "frames.csv").open("x", newline="", encoding="utf-8"))
            frame_writer = csv.writer(frames)
            frame_writer.writerow("seq count vi room mode sync delta stage vi_current vi_origin boot hook_ticks".split())
        writer = csv.writer(stream)
        writer.writerow(columns)
        stream.flush()
        while time.monotonic() < end:
            try:
                raw = dump(deployer, temp)
                reads += 1
                packet = decode(raw, ground=ground, workload=workload, task_counters=task_counters, scene=scene, task_irqs=task_irqs)
                if current_boot and packet and packet[0]["boot"] != old_tag:
                    changed_boot = True
                    break
                if raw != last_raw:
                    archive.write(struct.pack(">Q", time.time_ns()) + raw)
                    last_raw = raw
                if ground or workload or task_counters or task_irqs or scene:
                    for frame in frame_rows(raw):
                        seq, tag = frame[0], frame[10]
                        if selected_boot(tag) and seq > frame_seen.get(tag, 0):
                            frame_writer.writerow(frame)
                            frame_seen[tag] = seq
                            frame_count += 1
                    frames.flush()
                if packet:
                    meta, rows = packet
                    boot = meta["boot"]
                    if selected_boot(boot):
                        boots[boot] = meta
                        captured = seen.setdefault(boot, set())
                        for row in rows:
                            if row[1] > baseline_published and row[1] not in captured:
                                writer.writerow(row)
                                captured.add(row[1])
                                count += 1
                        stream.flush()
            except (OSError, ValueError, subprocess.SubprocessError) as error:
                errors += 1
                status(output / "link.json", {"errors": errors, "last": str(error)})
            if time.monotonic() - last_report >= 1:
                status(output / "live.json", {"reads": reads, "errors": errors, "rows": count, "frames": frame_count, "boots": boots})
                last_report = time.monotonic()
            if (output / "stop").exists():
                break
            time.sleep(0.10)
    for boot, meta in boots.items():
        if current_boot:
            meta["after_published"] = baseline_published
            meta["missing_since_attach"] = meta["published"] - baseline_published - len(seen[boot])
            meta["dropped_since_attach"] = meta["dropped"] - baseline_dropped
        else:
            meta["missing_through_published"] = meta["published"] - len(seen[boot])
        meta["attempts_after_last_publication"] = meta["attempted"] - meta["published"]
    receipt = {"reads": reads, "errors": errors, "rows": count, "frames": frame_count, "boots": boots}
    if current_boot:
        receipt["boot_changed"] = changed_boot
    status(output / "result.json", receipt)
    return 0 if count else 2


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("deployer", type=Path)
    parser.add_argument("new_directory", type=Path)
    parser.add_argument("--seconds", type=int, required=True)
    parser.add_argument("--current-boot", action="store_true",
                        help="capture new records from the selected profile already running on the console")
    profiles = parser.add_mutually_exclusive_group()
    profiles.add_argument("--task-irqs", action="store_true", help="record matched interrupt-service stamps and device counters")
    profiles.add_argument("--task-counters", action="store_true", help="record individual task and RDP counters")
    profiles.add_argument("--workload", action="store_true", help="record matched frame and workload streams")
    profiles.add_argument("--scene", action="store_true", help="record cross-room player and scheduler samples")
    profiles.add_argument("--ground", action="store_true", help="require the Swamp bog ground timing protocol")
    args = parser.parse_args()
    raise SystemExit(record(args.deployer, args.new_directory, args.seconds, ground=args.ground,
                            workload=args.workload, task_counters=args.task_counters,
                            current_boot=args.current_boot, scene=args.scene, task_irqs=args.task_irqs))

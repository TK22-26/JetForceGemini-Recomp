import struct
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parents[2] / "scripts/diagnostics/flight_timing"
sys.path.insert(0, str(SCRIPTS))
import analyze
import capture
import ground_analysis
import rsp_bus_analysis


def event(seq, kind=1, actor=100, tick=0, vi=1, host=None, x=0, health=100):
    return dict(zip(capture.COLUMNS, [11, seq, tick, vi, vi, kind, actor, actor+20, 338, health,
                                      x, 0, 0, 0, 0, 0, 1, 125, 1, host], strict=True))


class FlightTimingTests(unittest.TestCase):
    def test_bus_observations_keep_preempted_segments_separate(self):
        def event(launch, count, kind, irq, lines, misses):
            words = [launch, count, kind, irq, 0x13016, 0x135c80, 320, 512, 1365,
                     0x006c02ec, 0x2501ff, lines, misses, 0, 0, 0]
            return "1 scene-rsp-bus " + " ".join(format(word, "x") for word in words)

        rows = [event(10, 10, 1, 0, 1, 3), event(10, 22, 1, 1, 5, 5),
                event(24, 24, 2, 0, 6, 5), event(24, 30, 2, 1, 7, 8),
                event(36, 36, 1, 0, 7, 9), event(36, 50, 1, 1, 11, 10)]
        report = rsp_bus_analysis.decode(rows)
        self.assertEqual([r["instruction_misses"] for r in report["segments"]], [2, 3, 1])
        self.assertEqual([r["visible_line_starts"] for r in report["segments"]], [4, 1, 4])
        partial = rsp_bus_analysis.decode([rows[0], rows[3], rows[1]])
        self.assertEqual((partial["segments"], partial["unpaired_starts"],
                          partial["unpaired_interrupts"]), ([], 1, 2))
        with self.assertRaises(ValueError):
            rsp_bus_analysis.decode([rows[0], event(10, 22, 1, 1, 0, 2)])

    def test_ring_rejects_a_partial_overwrite_and_wrong_boot(self):
        raw = bytearray(capture.SIZE)
        struct.pack_into(">II", raw, 0, 0x4a464754, 9)
        capture.HEADER.pack_into(raw, 0x1100, capture.MAGIC, 1, 9, 49, 49, 0, 12, 0x80200000)
        row = [49, 123, 14, 4, 1, 10, 20, 338, 90, 0, 0, 0, 0, 0, 0, 3, 9, 125*256+1, 1]
        offset = 0x1140 + capture.ROW.size
        capture.ROW.pack_into(raw, offset, *row)
        self.assertEqual(capture.decode(raw)[1], [])
        row[-1] = 49
        capture.ROW.pack_into(raw, offset, *row)
        self.assertEqual(capture.decode(raw)[1][0][1], 49)
        struct.pack_into(">I", raw, 4, 8)
        self.assertIsNone(capture.decode(raw))

    def test_scene_profile_keeps_goldwood_motion_and_rejects_other_profiles(self):
        raw = bytearray(capture.SIZE)
        struct.pack_into(">II", raw, 0, 0x4a464754, 17)
        capture.HEADER.pack_into(raw, 0x1100, capture.SCENE_MAGIC, 1, 17, 1, 1, 0, 28, 1)
        values = [1, 125, 91, 28, 114, 27, 9, 2, 3, 0x80123400, 0x40100000,
                  0x42f00000, 0xc20c0000, 0x004b8000, 0x001c0010, 48, 17, 92 << 16, 1]
        capture.ROW.pack_into(raw, 0x1140 + capture.ROW.size, *values)
        _, rows = capture.decode(raw, scene=True)
        sample = dict(zip(capture.SCENE_COLUMNS, rows[0], strict=True))
        self.assertEqual((sample["room"], sample["player"], sample["z"], sample["stick_buttons"]),
                         (92, 0x80123400, 0xc20c0000, 0x004b8000))
        self.assertEqual((sample["last_dp"], sample["gfx_submissions"], sample["asset_pause_mode"]),
                         (114, 3, 0x001c0010))
        self.assertIsNone(capture.decode(raw, workload=True))
        self.assertIsNone(capture.decode(raw, ground=True))
        with self.assertRaises(ValueError):
            capture.decode(raw, scene=True, task_counters=True)

    def test_current_boot_records_only_new_sequences_and_counts_misses_since_attach(self):
        from unittest.mock import patch
        import csv
        import json

        def snapshot(tag, published, dropped=0):
            raw = bytearray(capture.SIZE)
            struct.pack_into(">4I", raw, 0, 0x4A464754, tag, published, 1)
            capture.HEADER.pack_into(raw, 0x1100, capture.WORKLOAD_MAGIC, 1, tag,
                                      published, published + dropped, dropped, 0, 1)
            for seq in (published - 1, published):
                row = [seq, *range(1, 16), tag, 118 << 16, seq]
                offset = 0x1140 + seq % capture.CAPACITY * capture.ROW.size
                capture.ROW.pack_into(raw, offset, *row)
                frame = [seq, 3, 2, 118, 16, 2, 2, seq, 0, 0, tag, 24, 0, 0, 0, seq]
                struct.pack_into(">16I", raw, 256 + seq % 64 * 64, *frame)
            return bytes(raw)

        for current_boot, expected in ((True, [(9, 53), (9, 54)]),
                                       (False, [(10, 1), (10, 2)])):
            with self.subTest(current_boot=current_boot), tempfile.TemporaryDirectory() as temp:
                out = Path(temp) / "recording"
                packets = iter([snapshot(9, 50, 6), snapshot(9, 50, 6),
                                snapshot(9, 54, 7), snapshot(10, 2)])
                def next_packet(*args):
                    raw = next(packets)
                    if struct.unpack_from(">I", raw, 4)[0] == 10:
                        (out / "stop").touch()
                    return raw
                with patch.object(capture, "dump", side_effect=next_packet), patch.object(capture.time, "sleep"):
                    self.assertEqual(capture.record(None, out, 5, workload=True, current_boot=current_boot), 0)
                for name in ("events.csv", "frames.csv"):
                    with (out / name).open(newline="") as stream:
                        got = [(int(row["boot"]), int(row["seq"])) for row in csv.DictReader(stream)]
                    self.assertEqual(got, expected)
                receipt = json.loads((out / "result.json").read_text())
                if current_boot:
                    self.assertTrue(receipt["boot_changed"])
                    boot = receipt["boots"]["9"]
                    self.assertEqual((boot["after_published"], boot["missing_since_attach"],
                                      boot["dropped_since_attach"]), (50, 2, 1))
                else:
                    self.assertEqual(receipt["boots"]["10"]["missing_through_published"], 0)

    def test_scheduler_events_preserve_halfword_wrap_and_late_notifications(self):
        import workload_analysis
        previous = dict(count=0xfffffff0, handled=0xffffffff, submitted=0x1234ffff)
        current = dict(count=64, handled=0, submitted=0x12360000, wait_return=20,
                       last_dp=32, gfx_raw_size=346)
        result = workload_analysis.scheduler_events([previous, current])
        self.assertEqual(result["task_counts"], {"rsp_handlers": 1, "dp_handlers": 1,
                                                 "graphics_submissions": 2, "audio_submissions": 1})
        self.assertEqual(result["intervals_with_dp"], 1)
        self.assertAlmostEqual(result["mean_final_dp_handler_to_graphics_wait_return_ms"], -12/46875)
        no_dp = dict(current, handled=0x0000ffff)
        self.assertIsNone(workload_analysis.scheduler_events([previous, no_dp])[
            "mean_previous_sync_to_final_dp_handler_ms"])
        with self.assertRaises(ValueError):
            workload_analysis.scheduler_events([previous, dict(current, last_dp=65)])

    def test_workload_rows_check_both_boot_tags_and_publish_markers(self):
        raw = bytearray(capture.SIZE)
        tag, seq = 17, 49
        struct.pack_into(">4I", raw, 0, 0x4A464754, tag, seq, 1)
        capture.HEADER.pack_into(raw, 0x1100, capture.WORKLOAD_MAGIC, 1, tag, seq, seq, 0, 0, 1)
        row = [seq, *range(1, 16), tag, (118 << 16) | 2, seq]
        offset = 0x1140 + (seq % capture.CAPACITY) * capture.ROW.size
        capture.ROW.pack_into(raw, offset, *row)
        self.assertIsNone(capture.decode(raw))
        self.assertIsNone(capture.decode(raw, ground=True))
        expected = [tag, *row[:16], 118, 2]
        self.assertEqual(capture.decode(raw, workload=True)[1], [expected])
        for index, value in ((0, 48), (16, 18), (18, 48)):
            damaged = row.copy()
            damaged[index] = value
            capture.ROW.pack_into(raw, offset, *damaged)
            self.assertEqual(capture.decode(raw, workload=True)[1], [])
        capture.ROW.pack_into(raw, offset, *row)
        struct.pack_into(">I", raw, 4, tag + 1)
        self.assertIsNone(capture.decode(raw, workload=True))

    def test_workload_partition_accepts_count_wrap_and_rejects_missing_frames(self):
        import workload_analysis
        first = dict(boot=7, room=118, seq=10, stage=32, vi=100, count=0xfffe0000,
                     gfx_ticks=0xffff0000, audio_ticks=0xfffff000, anomalies=1)
        second = dict(first, seq=11, stage=33, vi=104,
                      count=(first["count"] + 3_125_000) & 0xffffffff,
                      wait_enter=1_000_000, wait_return=1_600_000, sync_enter=2_000_000,
                      gfx_ticks=30, audio_ticks=40)
        report = workload_analysis.report([first, second])
        self.assertEqual(report["vi_histogram"], {4: 1})
        self.assertAlmostEqual(report["mean_ms"]["graphics_wait"], 12.8)
        for update in (dict(stage=34), dict(room=119), dict(seq=12), dict(boot=9),
                       dict(wait_return=900_000), dict(anomalies=2), dict(vi=999)):
            with self.subTest(update=update), self.assertRaises(ValueError):
                workload_analysis.report([first, dict(second, **update)])

    def test_task_counter_profile_keeps_hardware_counters_and_rejects_wrong_kind(self):
        raw = bytearray(capture.SIZE)
        tag, seq = 23, 1
        struct.pack_into(">4I", raw, 0, 0x4A464754, tag, seq, 1)
        capture.HEADER.pack_into(raw, 0x1100, capture.TASK_MAGIC, 1, tag, seq, seq, 0, 0, 1)
        entry = [seq, 150, 12, 3, 100, 0x80001000, 1, 8, 32, 1696, 0x380,
                 0xF00008, 240, 241, 2, 0, tag, 118 << 16, seq]
        offset = 0x1140 + capture.ROW.size
        capture.ROW.pack_into(raw, offset, *entry)
        self.assertIsNone(capture.decode(raw, workload=True))
        result = capture.decode(raw, task_counters=True)[1]
        self.assertEqual(len(result), 1)
        row = dict(zip(capture.TASK_COLUMNS, result[0], strict=True))
        self.assertEqual((row["kind"], row["room"], row["dpc_clock"]), (1, 118, 0xF00008))
        entry[6] = 0
        capture.ROW.pack_into(raw, offset, *entry)
        self.assertEqual(capture.decode(raw, task_counters=True)[1], [])
        with self.assertRaises(ValueError):
            capture.decode(raw, workload=True, task_counters=True)

    def test_irq_profile_keeps_pause_flags_and_kernel_service_stamp(self):
        raw = bytearray(capture.SIZE)
        struct.pack_into(">II", raw, 0, 0x4A464754, 9)
        capture.HEADER.pack_into(raw, 0x1100, capture.TASK_IRQ_MAGIC, 1, 9, 1, 1, 0, 0, 1)
        entry = [1, 24, 1, 3, 0xffffffe0, 0x80100000, 1, 12, 8, 32, 0x343,
                 22, 5, 2, 0, (1 << 16) | 2, 9, 118 << 16, 1]
        capture.ROW.pack_into(raw, 0x1140 + capture.ROW.size, *entry)
        self.assertIsNone(capture.decode(raw, task_counters=True))
        row = capture.decode(raw, task_irqs=True)[1][0]
        fields = dict(zip(capture.TASK_IRQ_COLUMNS, row, strict=True))
        self.assertEqual((fields["irq_count"], fields["pause"], fields["flags"]), (12, 1, 2))
        with self.assertRaises(ValueError):
            capture.decode(raw, task_irqs=True, scene=True)

    def test_update_pairs_the_previous_sync_across_count_wrap(self):
        import task_irq_analysis as irq
        frames = [dict(boot=7, room=118, seq=i, stage=i, vi=4*i, count=t)
                  for i, t in [(1, 0xfffffff0), (2, 0x40)]]
        row = dict(boot=7, room=118, seq=60, stage=2, kind=1, start=0xfffffff8,
                   irq_count=0x10, count=0x12, pause=0, dpc_clock=44,
                   dpc_buffer=11, dpc_pipe=20, dpc_tmem=4)
        display = dict(row, seq=61, kind=3, irq_count=0x1e, count=0x20)
        result = irq.summarize_updates([row, display], frames, 2, 2)
        self.assertEqual(result["excluded_updates"], {})
        phase = result["groups"][0]
        self.assertEqual(phase["retraces"], {4: 1})
        self.assertEqual(phase["medians"]["graphics_ms"], 24 / 46875)
        self.assertEqual(phase["medians"]["final_dp_kernel_ms"], 46 / 46875)
        self.assertEqual(phase["medians"]["dpc_tmem"], 4)
        gap = irq.summarize_updates([row, dict(display, seq=62)], frames, 2, 2)
        self.assertEqual(gap["excluded_updates"], {"incomplete_events": 1})
        late = irq.summarize_updates([row, dict(display, irq_count=0x50)], frames, 2, 2)
        self.assertEqual(late["excluded_updates"], {"display_outside_syncs": 1})

    def test_irq_summary_wraps_count_and_excludes_unpaired_events(self):
        import task_irq_analysis
        row = dict.fromkeys(capture.TASK_IRQ_COLUMNS, 0)
        row.update(boot=8, room=118, seq=3, start=0xfffffff0, irq_count=12, count=32, kind=1)
        result = task_irq_analysis.summarize([row, dict(row, seq=5, irq_count=0)])
        group = result["groups"][0]
        self.assertEqual((group["paired"], group["unpaired"]), (1, 1))
        self.assertEqual(result["interior_sequence_gaps"], {8: 1})
        self.assertAlmostEqual(group["median_sdk_start_to_kernel_ms"], 28 / 46875)
        self.assertAlmostEqual(group["median_kernel_to_callback_ms"], 20 / 46875)
        with self.assertRaises(ValueError):
            task_irq_analysis.summarize([row, row])

    def test_ground_profile_requires_matching_room_boot_and_event(self):
        raw = bytearray(capture.SIZE)
        struct.pack_into(">4I", raw, 0, 0x4A464754, 9, 1, 1)
        capture.HEADER.pack_into(raw, 0x1100, capture.GROUND_MAGIC, 1, 9, 1, 1, 0, 0, 0)
        row = [1, 100, 1, 1, 3, 8, 0, 12, 0, 0, 0, 0, 0, 0, 0, 2, 9, 118*256+4, 1]
        offset = 0x1140 + capture.ROW.size
        capture.ROW.pack_into(raw, offset, *row)
        self.assertIsNone(capture.decode(raw))
        self.assertEqual(len(capture.decode(raw, ground=True)[1]), 1)
        for index, wrong in ((4, 1), (17, 125*256+4), (16, 8), (18, 2)):
            damaged = row.copy()
            damaged[index] = wrong
            capture.ROW.pack_into(raw, offset, *damaged)
            self.assertEqual(capture.decode(raw, ground=True)[1], [])
        frame = [1, 99, 1, 118, 16, 2, 0, 1, 0, 0, 9, 34, 0, 0, 0, 1]
        struct.pack_into(">16I", raw, 320, *frame)
        self.assertEqual(list(capture.frame_rows(raw)), [tuple(frame[:12])])
        struct.pack_into(">I", raw, 320+15*4, 2)
        self.assertEqual(list(capture.frame_rows(raw)), [])

    def test_ground_windows_use_wall_clock_and_split_missing_or_changed_input(self):
        rows = []
        for i in (1, 2, 3, 4, 6, 7, 8):
            row = event(i, kind=3, host=i*50_000_000,
                        x=struct.unpack(">I", struct.pack(">f", float(i)))[0], vi=2*i)
            row.update(species=4, room=118, stick_xy=0 if i <= 3 else 75, buttons=0)
            rows.append(row)
        measured = ground_analysis.report(rows, limit=2)
        self.assertEqual(measured["gaps"], [[11,5,5]])
        neutral = measured["actors"][0]["first_windows"]["neutral"]
        self.assertEqual(neutral["updates_per_s"], 20)
        self.assertEqual(neutral["horizontal_units_per_s"], 20)
        self.assertNotIn("forward", measured["actors"][0]["first_windows"])
        self.assertEqual(measured["actors"][1]["first_windows"]["forward"]["first_seq"], 6)

    def test_gap_or_free_splits_an_actor_slot(self):
        rows = [event(1, 4), event(3, 5), event(4, 7), event(5, 4)]
        report = analyze.analyze(rows, {})
        self.assertEqual(len(report["actors"]), 3)
        self.assertEqual(report["sequence_gaps"], [{"boot":11, "first":2, "last":2}])
        self.assertTrue(all("fall_update_to_contact" not in a["timings"] for a in report["actors"]))
        with self.assertRaises(ValueError):
            analyze.analyze([event(1), event(1)], {})

    def test_reused_health_or_stale_slot_splits_a_track_while_other_enemies_are_active(self):
        rows = [event(1, actor=1, health=0), event(2, actor=2, vi=150),
                event(3, actor=2, vi=300), event(4, actor=1, vi=350)]
        self.assertEqual(len(analyze.analyze(rows, {})["actors"]), 3)
        self.assertEqual(len(analyze.analyze([event(1, health=0), event(2)], {})["actors"]), 2)

    def test_count_wrap_and_lethal_health_window(self):
        start = event(1, 2, tick=0xffffffff-40)
        end = event(2, 4, tick=40, health=0)
        contact = event(3, 5, tick=100, health=0)
        actor = analyze.analyze([start, end, contact], {})["actors"][0]
        self.assertEqual(actor["observed_health_crossing_window"]["count_ticks"], 81)
        self.assertEqual(actor["timings"]["fall_update_to_contact"]["count_ticks"], 60)
        self.assertNotIn("fall_update_to_free_request", actor["timings"])
        self.assertIn("clock_limit", analyze.interval(start, event(2, vi=5300)))

    def test_matched_motion_uses_host_time_and_refuses_ambiguous_tracks(self):
        xyz = [0, 0x3f800000, 0x40000000]
        cart = [event(i+1, actor=100, tick=i*781250, vi=i+1, x=word) for i, word in enumerate(xyz)]
        native = [event(i+1, actor=500, tick=777, vi=i+1, x=word, host=i*10_000_000) for i, word in enumerate(xyz)]
        a, b = analyze.analyze(cart, {}), analyze.analyze(native, {})
        item = analyze.compare(a, b)[0]
        self.assertEqual(item["matched_trajectory"]["cart_units_per_s"], 60)
        self.assertEqual(item["matched_trajectory"]["native_units_per_s"], 100)
        self.assertEqual(item["flight_window_from_initial_state"]["cart"]["count_ticks"], 1562500)
        b["actors"].append(b["actors"][0].copy())
        self.assertEqual(analyze.compare(a, b), [])

    def test_shared_spawn_points_require_a_verified_checkpoint_and_unique_stage(self):
        xyz = [0, 0x3f800000, 0x40000000]
        def report(native=False, same_stage=False):
            rows = []
            for seq, (actor, step) in enumerate([(1,0),(1,1),(2,0),(1,2),(2,1),(2,2)], 1):
                row = event(seq, actor=actor + 10*int(native), x=xyz[step],
                            host=seq*10000 if native else None)
                row["stage"] = 1 if same_stage else seq
                rows.append(row)
            return analyze.analyze(rows, {})
        self.assertFalse(analyze.compare(report(), report(True)))
        self.assertEqual(len(analyze.compare(report(), report(True), same_checkpoint=True)), 2)
        self.assertFalse(analyze.compare(report(same_stage=True), report(True, True), same_checkpoint=True))

    def test_native_truncated_or_wrong_session(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "trace"
            path.write_text("jfg-gameplay-trace-v1\ttime_us\tevent\tvalues_hex\n1\tflight-v1\t2\n")
            with self.assertRaises(ValueError):
                analyze.native_rows(path)
            path.write_text("jfg-gameplay-trace-v1\ttime_us\tevent\tvalues_hex\n1\tflight-session\t1\nlimit\tbyte-limit\n")
            self.assertTrue(analyze.native_rows(path)[1]["trace_limit_reached"])


if __name__ == "__main__":
    unittest.main()

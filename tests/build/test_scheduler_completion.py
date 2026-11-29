"""Run original and repaired scheduler instructions for an owner-generated revision."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

from scripts.build.prepare_scheduler_completion import build_variant, handler_source


@unittest.skipUnless(os.environ.get("JFG_TEST_GENERATED_ROOT"), "requires an owner-generated game")
class SchedulerCompletionTest(unittest.TestCase):
    def test_interrupt_orders(self):
        root = Path(os.environ["JFG_TEST_GENERATED_ROOT"])
        path, entry, query, schedule = handler_source(root)
        fixed = build_variant(path, entry, query, schedule)
        original = path.read_text()
        complete = int(re.findall(r"LOOKUP_FUNC\(0x([0-9a-f]+)\)", original, re.I)[1], 16)
        lookup = (root / "support/lookup_table.c").read_text()
        section = path.stem.split("_")[1]
        binding = re.search(rf"\{{{int(section)}u, UINT32_C\(0x([0-9a-f]+)\), {path.stem[:-7]}, 0u\}}", lookup, re.I)
        section_va = entry - int(binding[1], 16)

        def resident(address):
            symbol, = re.findall(rf"\{{{int(section)}u, UINT32_C\(0x{address-section_va:08x}\), (fn_\d+_\d+), 0u\}}", lookup, re.I)
            return (path.parent / (symbol + "_recomp.c")).read_text()

        dp = resident(entry + 0x12c)
        completion = resident(complete)
        send, = set(re.findall(r"LOOKUP_FUNC\(0x([0-9a-f]+)\)", completion, re.I))
        names = ("fixture_sp", "fixture_dp", "fixture_task_complete")
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            (work / "original.c").write_text("\n".join(
                re.sub(r"RECOMP_FUNC void fn_\d+_\d+_recomp\(", "RECOMP_FUNC void " + name + "(", body, count=1)
                for name, body in zip(names, (original, dp, completion))))
            (work / "fixed.c").write_text(fixed)
            (work / "funcs.h").write_text(
                "#define jfg_phase9_execution_probe_predecoded(...) ((void)0)\n"
                "#define jfg_native_timing_span_begin(...) 0\n"
                "#define jfg_native_timing_span_ram(...) 0\n"
                "#define jfg_native_timing_span_commit(...) ((void)0)\n")
            (work / "scheduler_fixture_bindings.h").write_text(
                f"#define MAIN_SECTION_INDEX {int(section)}\n#define MAIN_SECTION_BASE {section_va}u\n"
                f"#define YIELD_QUERY {query}u\n#define SC_SCHEDULE {schedule}u\n"
                f"#define TASK_COMPLETE {complete}u\n#define SEND_MESSAGE 0x{send}u\n"
                + "".join(f"void {name}(uint8_t*, recomp_context*);\n" for name in (*names, "jfg_fixed_rsp_handler")))
            fixture = Path(__file__).resolve().parents[1] / "boot/scheduler_completion_fixture.c"
            if shutil.which("cl"):
                cmd = ["cl", "/nologo", "/std:c11", "/O2", "/I.", "/I" + str(root / "include"),
                       "original.c", "fixed.c", str(fixture), "/Fe:fixture.exe"]
            else:
                cmd = [os.environ.get("CC", "cc"), "-std=c11", "-O2", "-I.", "-I" + str(root / "include"),
                       "original.c", "fixed.c", str(fixture), "-o", "fixture.exe"]
            subprocess.run(cmd, cwd=work, check=True)
            subprocess.run([str(work / "fixture.exe")], cwd=work, check=True)


if __name__ == "__main__":
    unittest.main()

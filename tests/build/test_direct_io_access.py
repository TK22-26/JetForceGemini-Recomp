import json
import tempfile
import unittest
from pathlib import Path

from scripts import prepare_direct_io_access as io


def routine(name, base, first=0x80001000):
    return ('#include <stdint.h>\n#include "recomp.h"\n#include "funcs.h"\n'
            f'RECOMP_FUNC void {name}(uint8_t* rdram, recomp_context* ctx) {{\n'
            f'    // 0x{first:08X}: lui         $t6, 0x{base:04X}\n'
            '    jfg_phase9_execution_probe_predecoded(1U, 2U, 3U, ctx);\n'
            f'    ctx->r14 = U64(S32(U32(0X{base:04X}) << 16));\n'
            f'    // 0x{first + 4:08X}: lw          $t7, 0x10($t6)\n'
            '    ctx->r15 = U64(MEM_W(ctx->r14, 0X10));\n'
            f'    // 0x{first + 8:08X}: sb          $t7, 0x0($sp)\n'
            '    MEM_B(0X0, ctx->r29) = (int8_t)(ctx->r15);\n'
            '}\n')


class DirectIoAccessTests(unittest.TestCase):
    def corpus(self, root, main_index=1):
        sections = [{'id': 'entry', 'kind': 'entry', 'source_index': 0},
                    {'id': 'main', 'kind': 'main', 'source_index': main_index},
                    {'id': 'overlay:1', 'kind': 'overlay', 'source_index': 2}]
        (root / 'game-descriptor.json').write_text(json.dumps({'model': {'sections': sections}}))
        baseline = root / 'baseline'
        baseline.mkdir()
        return baseline

    def test_device_routines_selected_renamed_and_dispatched(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            baseline = self.corpus(root)
            (baseline / 'fn_001_0007_recomp.c').write_text(routine('fn_001_0007_recomp', 0xA440, 0x80075030))
            (baseline / 'fn_001_0008_recomp.c').write_text(routine('fn_001_0008_recomp', 0x8010))  # RAM only
            (baseline / 'fn_002_0001_recomp.c').write_text(routine('fn_002_0001_recomp', 0xA460))  # overlay
            output = root / 'out.inc'
            rows = io.generate(root, output)
            self.assertEqual([(row['name'], row['target'], row['accesses']) for row in rows],
                             [('fn_001_0007_recomp', 0x80075030, 2)])
            text = output.read_text()
            self.assertIn('static void io_fn_001_0007_recomp(uint8_t* rdram, recomp_context* ctx) {', text)
            self.assertNotIn('#include "recomp.h"', text)
            self.assertIn('case 0x80075030U: io_fn_001_0007_recomp(ram,cpu);return true;', text)
            # The body is otherwise unchanged: probes and accesses keep their text.
            self.assertIn('jfg_phase9_execution_probe_predecoded(1U, 2U, 3U, ctx);', text)
            self.assertIn('ctx->r15 = U64(MEM_W(ctx->r14, 0X10));', text)
            self.assertNotIn('fn_001_0008', text)
            self.assertNotIn('fn_002_0001', text)

    def test_entry_must_be_the_lowest_instruction(self):
        source = routine('fn_001_0001_recomp', 0xA430, 0x80001010).replace('// 0x80001014:', '// 0x80001000:')
        with self.assertRaisesRegex(ValueError, 'first instruction'):
            io.variant(source, 'fn_001_0001_recomp')

    def test_wide_forms_counted_and_left_plain(self):
        source = routine('fn_001_0002_recomp', 0xA430).replace(
            '}\n', '    SD(ctx->r1, U64(S64(0X20)), ctx->r26);\n}\n')
        body, entry, accesses, plain = io.variant(source, 'fn_001_0002_recomp')
        self.assertEqual((entry, accesses, plain), (0x80001000, 2, 1))
        self.assertIn('SD(ctx->r1, U64(S64(0X20)), ctx->r26);', body)

    def test_no_device_routine_is_an_error(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            baseline = self.corpus(root)
            (baseline / 'fn_001_0001_recomp.c').write_text(routine('fn_001_0001_recomp', 0x8010))
            with self.assertRaisesRegex(ValueError, 'No device-register routines'):
                io.generate(root, root / 'out.inc')


if __name__ == '__main__':
    unittest.main()

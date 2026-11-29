import unittest
from scripts.native_timing_spans import rewrite_source


def counted_loop():
    entry = 0x80010000
    rows = [
        (0x8c430000, 0x1000, "ctx->r3 = U64(MEM_W(ctx->r2, 0X0));"),
        (0xac430000, 0x2000, "MEM_W(0X0, ctx->r2) = (int32_t)(ctx->r3);"),
        (0x24420004, 0, "ctx->r2 = U64(ADD32(ctx->r2, 4));"),
        (0x14a0fffc, 0x400, "if (ctx->r5 != 0) {"),
        (0x24a5ffff, 0, "ctx->r5 = U64(ADD32(ctx->r5, -1));"),
    ]
    text = "void copy(void) {\nL_80010000:\n"
    for index, (word, metadata, statement) in enumerate(rows):
        pc = entry + 4 * index
        text += (f"    // 0x{pc:08X}: synthetic\n"
                 f"    jfg_phase9_execution_probe_predecoded(0x{metadata:08x}U, "
                 f"0x{pc:08x}U, 0x{word:08x}U, ctx);\n    {statement}\n")
    return text + "        goto L_80010000;\n    }\n}\n"


class CachedIntegerLoops(unittest.TestCase):
    def test_untimed_leaf_keeps_original_loop_exactly_once(self):
        import hashlib
        from scripts.prepare_native_collision import Source, extract

        raw = counted_loop().replace("void copy(void)", "RECOMP_FUNC void copy(void)")
        generated, stats = rewrite_source(raw)
        def extract_leaf(text, spans):
            source = Source("leaf", "synthetic.c", "copy", hashlib.sha256(text.encode()).hexdigest(), spans)
            return extract(text, source)

        actual = extract_leaf(generated, stats["spans"]).splitlines()
        expected = extract_leaf(raw, 0).splitlines()
        self.assertEqual([line for line in actual if line.strip()], [line for line in expected if line.strip()])
        bad = generated.replace("            goto L_80010000;", "            goto L_80010004;", 1)
        with self.assertRaisesRegex(ValueError, "Mismatched counted-loop entry"):
            extract_leaf(bad, stats["spans"])

    def test_stream_keeps_original_hook_sequence_on_fallback(self):
        source = counted_loop()
        optimized, counts = rewrite_source(source)
        self.assertEqual(counts["cached_loops"], 1)
        self.assertIn("jfg_phase9_cached_integer_loop(0x80010000U, 5U", optimized)
        self.assertIn("0x00000004U, 0x00000014U", optimized)
        self.assertEqual(optimized.count("jfg_phase9_execution_probe_predecoded("), 5)
        with self.assertRaises(ValueError):
            rewrite_source(optimized)

    def test_only_proven_control_and_memory_effects_are_grouped(self):
        changes = [
            ("0x14a0fffcU", "0x14a0fffdU"),
            ("0x00000400U", "0x00000600U"),
            ("MEM_W(ctx->r2, 0X0)", "MEM_W(ctx->r2, 0X4)"),
            ("0x24420004U", "0x24420008U"),
            ("    // 0x80010004:", "L_80010004:\n    // 0x80010004:"),
            ("    // 0x80010008:", "    observe(ctx);\n    // 0x80010008:"),
            ("ctx->r5 != 0", "ctx->r5 != ctx->r3"),
            ("ctx->r2 = U64(ADD32", "ctx->r5 = U64(ADD32"),
        ]
        for old, new in changes:
            with self.subTest(change=old):
                source = counted_loop()
                self.assertIn(old, source)
                self.assertEqual(rewrite_source(source.replace(old, new))[1]["cached_loops"], 0)

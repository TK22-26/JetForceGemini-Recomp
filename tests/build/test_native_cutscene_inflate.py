import hashlib
import unittest

from scripts.build.prepare_native_collision import Source
from scripts.build.prepare_native_cutscene_inflate import bounded_body


class CutsceneDecoderExtractionTests(unittest.TestCase):
    def extract(self, contents, calls=None, expected=()):
        source = "RECOMP_FUNC void unit(uint8_t* rdram, recomp_context* ctx) {\n" + contents + "\n}\n"
        spec = Source("synthetic", "unit.c", "unit", hashlib.sha256(source.encode()).hexdigest(), 0)
        return bounded_body(source, spec, calls or {}, expected)

    def test_reads_stores_and_loop_targets_are_bounded(self):
        body = self.extract("L_80000000:\n    MEM_B(0, ctx->r4) = (int8_t)(MEM_BU(1, ctx->r5));\n"
                            "    if (ctx->r2) goto L_80000000;")
        self.assertIn("L_80000000:\n    memory.step();", body)
        self.assertIn("memory.write<int8_t>(0, ctx->r4, (int8_t)(memory.read<uint8_t>(1, ctx->r5)));", body)

    def test_unqualified_effects_and_recipe_drift_are_rejected(self):
        for effect in ("    do_unknown(rdram, ctx);", "    ctx->r2 = rdram[0];",
                       "    while (ctx->r2) { ctx->r2--; }", "    ctx->status_reg = 0;"):
            with self.subTest(effect=effect), self.assertRaises(ValueError):
                self.extract(effect)
        with self.assertRaisesRegex(ValueError, "call graph"):
            self.extract("    return;", expected=("neighbor",))

    def test_only_the_qualified_callee_is_forwarded(self):
        part = self.extract("    LOOKUP_FUNC(0x80000100)(rdram, ctx);",
                            {0x80000100: "neighbor_core"}, ("neighbor",))
        self.assertIn("neighbor_core(memory, ctx);", part)


if __name__ == "__main__":
    unittest.main()

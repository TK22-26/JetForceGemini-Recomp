import hashlib
import struct
import unittest

from scripts.build.prepare_native_cutscene_pool import PROLOGUE, variant


class CutscenePoolTests(unittest.TestCase):
    entry = 0x80000500
    words = (0x3C18800F, 0x2718F000, 0x24020001, 0x0C000804)

    def source(self, words=None):
        probes = [
            f"    jfg_phase9_execution_probe_predecoded(0x00000000U, 0x{self.entry + 4 * i:08x}U, 0x{word:08x}U, ctx);"
            for i, word in enumerate(words or self.words)
        ]
        return "\n".join(("RECOMP_FUNC void fixture(uint8_t* rdram, recomp_context* ctx) {", PROLOGUE,
                          *probes[:2], "L_80000508:", *probes[2:], "    MEM_W(0, ctx->r4) = 0;", "}"))

    def generate(self, source):
        digest = hashlib.sha256(struct.pack(">4I", 0x3C180000, 0x27180000, self.words[2], 0x0C000000)).hexdigest()
        return variant("fit", self.entry, 8, digest, "fixture", source)

    def test_hook_preserves_the_original_instructions_and_mutation(self):
        addr, body = self.generate(self.source())
        self.assertEqual(addr, 0x800EF000)
        self.assertEqual(body.count("jfg_cutscene_pool_search("), 1)
        self.assertEqual(body.count("jfg_phase9_execution_probe_predecoded("), 4)
        self.assertLess(body.index("if (first_pool_slot)"), body.index("0x80000508U"))
        self.assertIn("MEM_W(0, ctx->r4) = 0;", body)

    def test_only_qualified_relocations_are_accepted(self):
        relocated = (0x3C188020, 0x2718F120, self.words[2], 0x0C001234)
        self.assertEqual(self.generate(self.source(relocated))[0], 0x801FF120)
        with self.assertRaisesRegex(ValueError, "ABI"):
            self.generate(self.source((self.words[0], self.words[1], self.words[2] ^ 1, self.words[3])))

    def test_missing_or_ambiguous_loop_entry_fails_the_build(self):
        for label in ["", "L_80000508:\nL_80000508:"]:
            with self.subTest(label=label), self.assertRaisesRegex(ValueError, "Ambiguous"):
                self.generate(self.source().replace("L_80000508:", label))

#include "display_work.h"
#include <stddef.h>

static unsigned field(uint64_t word, unsigned shift, unsigned mask) {
  return (unsigned)(word >> shift) & mask;
}
static int signed_field(uint64_t word, unsigned bits) {
  unsigned v = (unsigned)word & ((1U << bits) - 1);
  const unsigned sign = 1U << (bits - 1);
  return (int)(v ^ sign) - (int)sign;
}
static uint32_t maximum(uint32_t a, uint32_t b) { return a > b ? a : b; }

// The original RGBA16/32 LoadBlock controls accept the first eight 64-bit
// beats at one beat per clock. Longer transfers are limited by RDRAM.
// The command-service interval is measured separately from TMEM busy.
static uint32_t load_block_clocks(unsigned beats) {
  if (!beats) return 0;
  const uint32_t first = beats < 8 ? beats : 8;
  return 35 + first + ((beats - first) * 342 + 50) / 100;
}

struct spans { uint32_t pixels, burst_pixels, count, wide_transfers;
  int64_t bank_cost; };

/* RDP edge coordinates are signed 11.16. Edges advance four times per
   scanline. Keep the device precision when forming the quarter-line slope. */
static int edge_at(int origin, int step, int quarter_lines) {
  return signed_field((uint64_t)((int64_t)(origin & ~1) + (int64_t)step * quarter_lines), 28);
}

static int clip_x(int x, int left, int right) {
  return x < left ? left : x > right ? right : x;
}

static void add_span(struct spans *result, unsigned first, unsigned last, unsigned pixels_per_transfer,
                     uint32_t base_pixel, const struct JfgDisplayWork *work,
                     unsigned accesses, const struct JfgRdramPressure *pressure) {
  result->count++;
  const unsigned transfers = last / pixels_per_transfer - first / pixels_per_transfer + 1;
  result->wide_transfers += transfers;
  if (pressure->banked && accesses) {
    const unsigned address = work->color + (base_pixel + first) * work->color_bits / 8;
    result->bank_cost += accesses * jfg_rdram_bank_cost(pressure, address, transfers);
  }
  result->pixels += last - first + 1;
  result->burst_pixels += 8 * (last / 8 - first / 8 + 1);
}

#include "raster_depth.h"

static struct spans coverage(const struct JfgDisplayWork *w, unsigned op, unsigned words,
    struct JfgRasterTarget *target, struct raster_beats *beats, const struct JfgRdramPressure *pressure) {
  const struct depth_plane z = depth_plane(w, op, words);
  struct spans result = {0};
  const uint64_t a = w->packet[0];
  const unsigned mode = field(w->mode, 52, 3);
  // Fill writes a 64-bit word and copy visits four texels per clock.
  // A new scanline begins a new transfer, including a partial final word.
  const unsigned pixels_per_transfer = mode == 3 && w->color_bits ? 64 / w->color_bits : 4;
  const unsigned color_accesses = mode >= 2 ? 1 : (unsigned)((w->mode & 64) != 0) + !target;
  const int rectangle = op == 0x24 || op == 0x25 || op == 0x36;
  const int xl = rectangle ? (int)field(a, 44, 4095) << 14 : signed_field(w->packet[1] >> 32, 28);
  const int xh = rectangle ? (int)field(a, 12, 4095) << 14 : signed_field(w->packet[2] >> 32, 28);
  const int xm = rectangle ? xl : signed_field(w->packet[3] >> 32, 28);
  const int yh = rectangle ? (int)field(a, 0, 4095) : signed_field(a, 14);
  int yl = rectangle ? (int)field(a, 32, 4095) : signed_field(a >> 32, 14);
  if (rectangle && field(w->mode, 52, 3) >= 2) yl |= 3;
  const int ym = rectangle ? yl : signed_field(a >> 16, 14);
  const int top = yh > w->scissor[1] ? yh : w->scissor[1];
  const int bottom = yl < w->scissor[3] ? yl : w->scissor[3];
  const int left = (int)w->scissor[0] << 14;
  const int right = (int)w->scissor[2] << 14;
  if (top >= bottom || left >= right) return result;
  const int forward = rectangle || field(a, 55, 1);
  const int sm = rectangle ? 0 : (signed_field(w->packet[3], 30) >> 2) & ~1;
  const int sh = rectangle ? 0 : (signed_field(w->packet[2], 30) >> 2) & ~1;
  const int sl = rectangle ? 0 : (signed_field(w->packet[1], 30) >> 2) & ~1;
  if (rectangle) {
    if (xh > xl || xl < left || xh >= right) return result;
    unsigned first = (unsigned)clip_x(xh, left, right) >> 16;
    unsigned last = (unsigned)clip_x(xl, left, right) >> 16;
    for (int y = top >> 2; y <= (bottom - 1) >> 2; ++y) {
      if (w->field_enable && (y & 1) != w->field_odd) continue;
      if (target) {
        int lo[4], hi[4];
        for (int i = 0; i < 4; ++i) {
          lo[i] = eighth_pixel(clip_x(xh, left, right));
          hi[i] = y * 4 + i < top || y * 4 + i >= bottom ? lo[i] : eighth_pixel(clip_x(xl, left, right));
        }
        measure_depth_span(w, target, &z, beats, pressure, y, first, last, lo, hi, xh, 0, yh, 1);
      }
      add_span(&result, first, last, pixels_per_transfer, w->width * y, w, color_accesses, pressure);
    }
    return result;
  }
  // The major and upper minor edges start at the integer scanline
  // containing yh. The lower minor edge starts only if the walk reaches ym.
  const int origin = yh & ~3;
  for (int y = top >> 2; y <= (bottom - 1) >> 2; ++y) {
    if (w->field_enable && (y & 1) != w->field_odd) continue;
    int first = 4096, last = -1;
    int sample_left[4] = {0}, sample_right[4] = {0};
    int outside_left = 1, outside_right = 1;
    for (int quarter = 0; quarter < 4; ++quarter) {
      const int sub = y * 4 + quarter;
      const int major = edge_at(xh, sh, sub - origin);
      const int minor = ym < origin || sub < ym ? edge_at(xm, sm, sub - origin) : edge_at(xl, sl, sub - ym);
      const int lo = forward ? major : minor;
      const int hi = forward ? minor : major;
      // Horizontal rejection is shared by all four samples in a scanline.
      outside_left &= lo < left && hi < left;
      outside_right &= lo >= right && hi >= right;
      if (sub < top || sub >= bottom || (lo >> 14) > (hi >> 14)) continue;
      if (target) {
        sample_left[quarter] = eighth_pixel(clip_x(lo, left, right));
        sample_right[quarter] = eighth_pixel(clip_x(hi, left, right));
      }
      const int x0 = clip_x(lo, left, right) >> 16;
      const int x1 = clip_x(hi, left, right) >> 16;
      if (x0 < first) first = x0;
      if (x1 > last) last = x1;
    }
    if (!outside_left && !outside_right && last >= first) {
      if (target) measure_depth_span(w, target, &z, beats, pressure, y, first, last, sample_left, sample_right,
                                     xh, sh, yh, forward);
      add_span(&result, (unsigned)first, (unsigned)last, pixels_per_transfer, w->width * y, w, color_accesses, pressure);
    }
  }
  return result;
}

// Isolated rectangle sweeps measured scanline setup, covered pixels and
// eight-pixel memory groups. Coefficients are thousandths of an RCP clock.
// Indices are cycle type, Z compare/update plus image read, and color/Z bank.
struct span_cost { uint16_t row, pixel, group; };
static const struct span_cost span_costs[2][8][2] = {
  {
    {{11557, 1089, 0}, {11557, 1089, 0}},
    {{18410, 956, 2256}, {18410, 956, 2256}},
    {{17717, 970, 2028}, {17717, 970, 2028}},
    {{24761, 834, 4347}, {24761, 834, 4347}},
    {{29883, 2154, 0}, {29883, 2154, 0}},
    {{33246, 1877, 2936}, {33246, 1877, 2936}},
    {{33589, 1849, 3236}, {33589, 1849, 3236}},
    {{38802, 1419, 7786}, {38802, 1419, 7786}},
  },
  {
    {{6405, 1416, 4917}, {6405, 1416, 4917}},
    {{8337, 1456, 4911}, {8337, 1456, 4911}},
    {{8551, 1461, 4910}, {8551, 1461, 4910}},
    {{16417, 1627, 4888}, {16417, 1627, 4888}},
    {{35445, 2061, 0}, {35445, 2061, 0}},
    {{36287, 1983, 1712}, {34263, 1887, 2092}},
    {{36676, 1947, 2503}, {33716, 1807, 3058}},
    {{38258, 1802, 5718}, {31496, 1480, 6985}},
  },
};

static unsigned command_clocks(unsigned op, unsigned words, int xbus) {
  // Matched 120-command hardware sweeps. Triangle inputs are zero-area.
  if (op == 0x27) return 50; // SyncPipe
  if (op == 0x26) return 25; // SyncLoad
  if (op >= 8 && op <= 15) {
    if (words == 4) return 23;
    if (words == 12) return xbus ? 24 : 32;
    if (words == 20) return xbus ? 50 : 67;
    if (words == 22) return xbus ? 53 : 76;
  }
  return words;
}
uint32_t jfg_display_issue_bus(struct JfgDisplayWork *w, unsigned words, uint32_t now,
    struct JfgRasterTarget *target, int xbus, struct JfgRdramPressure pressure) {
  const uint64_t a = w->packet[0];
  const unsigned op = field(a, 56, 63);
  uint32_t reads = 0, writes = 0;
  int64_t bank_cost = 0;
  uint32_t cycles = target ? command_clocks(op, words, xbus) : words;
  if (op == 0x2d) {
    w->scissor[0] = (uint16_t)field(a, 44, 4095);
    w->scissor[1] = (uint16_t)field(a, 32, 4095);
    w->scissor[2] = (uint16_t)field(a, 12, 4095);
    w->scissor[3] = (uint16_t)field(a, 0, 4095);
    w->field_enable = field(a, 25, 1);
    w->field_odd = field(a, 24, 1);
  } else if (op == 0x2f) w->mode = a;
  else if (op == 0x3d) {
    w->texture_bits = 4U << field(a, 51, 3);
    w->texture_width = field(a, 32, 1023) + 1;
    w->texture_address = field(a, 0, 0xffffff);
  }
  else if (op == 0x2e) w->primitive_z = (uint32_t)a;
  else if (op == 0x37) w->fill_color = (uint32_t)a;
  else if (op == 0x3e) w->depth = field(a, 0, 0xffffff);
  else if (op == 0x3f) {
    w->color = field(a, 0, 0xffffff);
    w->width = field(a, 32, 1023) + 1;
    w->color_bits = 4U << field(a, 51, 3);
  }
  else if (op == 0x33 || op == 0x34 || op == 0x30) {
    const unsigned s0 = field(a, 44, 4095), s1 = field(a, 12, 4095);
    const unsigned t0 = field(a, 32, 4095), t1 = field(a, 0, 4095);
    uint32_t size = 0, rows = 1;
    if (op == 0x33 && s1 >= s0) size = (s1 - s0 + 1) * w->texture_bits;
    if (op != 0x33 && s1 >= s0 && t1 >= t0) {
      size = ((s1 >> 2) - (s0 >> 2) + 1) * (op == 0x30 ? 16 : w->texture_bits);
      rows = (t1 >> 2) - (t0 >> 2) + 1;
    }
    const unsigned beats = (size + 63) / 64 * rows;
    w->tex_bytes += beats * 8;
    reads = beats;
    if (pressure.banked) {
      unsigned texel = (t0 >> 2) * w->texture_width + (s0 >> 2);
      const unsigned row_beats = (size + 63) / 64;
      for (unsigned row = 0; row < rows; ++row, texel += w->texture_width)
        bank_cost += jfg_rdram_bank_cost(&pressure, w->texture_address + texel * w->texture_bits / 8, row_beats);
    }
    if (op == 0x33 && (w->texture_bits == 16 || w->texture_bits == 32) && beats) {
      cycles = load_block_clocks(beats);
      if (pressure.texture_override) pressure.read = pressure.texture_read;
      if (pressure.separate_clients) bank_cost = bank_cost * 28 / 55;
    } else
      cycles += beats;
  } else if ((op >= 8 && op <= 15) || op == 0x24 || op == 0x25 || op == 0x36) {
    struct raster_beats beats = {0};
    // Alpha-tested coverage and interpenetrating Z need combiner results.
    // Use the existing span estimate for draws outside the qualified modes.
    const int supported = target && w->color_bits == 16 && !(w->mode & 0x1003) &&
                          field(w->mode, 10, 3) != 1;
    const struct spans s = coverage(w, op, words, supported ? target : NULL, &beats, &pressure);
    bank_cost = s.bank_cost + beats.bank_cost;
    w->depth_write_beats += beats.depth;
    w->color_write_beats += beats.color;
    w->depth_read_beats += beats.depth_reads;
    const unsigned mode = field(w->mode, 52, 3);
    if (mode >= 2) {
      writes = s.wide_transfers;
      if (mode == 3 && pressure.separate_clients) {
        pressure.write = pressure.fill_write;
        bank_cost = bank_cost * 36 / 55;
      }
    } else {
      reads = beats.depth_reads + ((w->mode & 64) ? s.wide_transfers : 0);
      writes = supported ? beats.color + beats.depth : s.wide_transfers;
    }
    if (mode < 2) bank_cost += (int64_t)pressure.raster_write * writes;
    w->pixels += s.pixels;
    w->spans += s.count;
    if (mode == 3 && supported) {
      // A 320x240 RGBA16 clear issued 19,200 writes in 52,359 busy clocks.
      cycles += (s.wide_transfers * 2727U + 500) / 1000;
    } else if (mode >= 2) cycles += s.wide_transfers;
    else if (supported) {
      const unsigned flags = field(w->mode, 4, 7);
      const unsigned separate_bank = ((w->color ^ w->depth) >> 20) != 0;
      const struct span_cost *rate = &span_costs[mode][flags][separate_bank];
      // Coefficients for residual traffic were fitted on filtered streams.
      // The complete Swamp and Character lists were reserved for validation.
      uint64_t cost = (uint64_t)s.count * rate->row + (uint64_t)s.pixels * rate->pixel +
                      (uint64_t)(s.burst_pixels / 8) * rate->group;
      cost += (uint64_t)beats.depth * 11410 + (uint64_t)beats.depth_reads * 1820;
      if (!(flags & 1)) cost += (uint64_t)beats.color * 2970;
      cycles += (uint32_t)((cost + 500) / 1000);
    }
    else {
      // Measured RGBA16 full-span costs in thousandths of one RCP clock.
      // Rows are one/two-cycle, columns are Z compare, update and image read.
      // These upper rates bound the original benchmark fixtures. Short spans
      // transfer whole bursts; the ALU still visits only covered pixels.
      static const unsigned rates[2][8] = {
        {1065, 2598, 2443, 4019, 2345, 3432, 3543, 5228},
        {2070, 2457, 2500, 4076, 2297, 3195, 3610, 5296}
      };
      const unsigned ideal = (mode + 1) * 1000;
      const unsigned rate = maximum(ideal, rates[mode][field(w->mode, 4, 7)]);
      const uint64_t cost = (uint64_t)s.pixels * ideal + (uint64_t)s.burst_pixels * (rate - ideal);
      cycles += (uint32_t)((cost + 999) / 1000);
    }
    if (field(w->mode, 55, 1)) cycles += 40; // G_PM_1PRIMITIVE drains the pipeline
  }
  // Preserve sub-clock costs across packets and across SP yields.
  cycles += w->command_fetch_milliclocks / 1000;
  w->command_fetch_milliclocks %= 1000;
  const uint32_t accepted = maximum(now, w->ready);
  if (pressure.read || pressure.write || pressure.banked || pressure.raster_write)
    cycles = jfg_rdram_service(cycles, reads, writes, &pressure, bank_cost);
  w->ready = accepted + cycles;
  if (op == 0x29) w->sync = w->ready;
  return accepted;
}

uint32_t jfg_display_issue_memory(struct JfgDisplayWork *w, unsigned words, uint32_t now,
                                  struct JfgRasterTarget *target, int xbus) {
  const struct JfgRdramPressure calibration = {0};
  return jfg_display_issue_bus(w, words, now, target, xbus, calibration);
}

uint32_t jfg_display_issue(struct JfgDisplayWork *work, unsigned words, uint32_t now) {
  return jfg_display_issue_memory(work, words, now, NULL, 0);
}

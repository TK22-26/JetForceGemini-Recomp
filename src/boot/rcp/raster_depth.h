#pragma once
#include "raster_memory.h"
#include <string.h>
#include <intrin.h>

// RDP depths use an 11-bit mantissa and an exponent. The two low bits
// of the delta exponent travel on the hidden RDRAM bits alongside Z.
static unsigned depth_log2(unsigned value) {
  unsigned long bit;
  return _BitScanReverse(&bit, value) ? (unsigned)bit : 0;
}
static unsigned depth_unpacked(unsigned packed) {
  const unsigned exponent = packed >> 13;
  const unsigned shift = exponent < 6 ? 6 - exponent : 0;
  return 0x40000 - (0x40000 >> exponent) + (((packed >> 2) & 2047) << shift);
}
static unsigned depth_packed(unsigned z) {
  const unsigned remaining = (z ^ 0x3ffffU) | 0x7ffU;
  const unsigned exponent = 17U - depth_log2(remaining);
  const unsigned shift = exponent < 6 ? 6 - exponent : 0;
  return exponent << 13 | ((z >> shift) & 2047) << 2;
}
static unsigned depth_delta(int dx, int dy) {
  const unsigned x = ((dx < 0 ? ~dx : dx) >> 16) & 0x7fff;
  const unsigned y = ((dy < 0 ? ~dy : dy) >> 16) & 0x7fff;
  const unsigned sum = x + y;
  if (sum >= 0x4000) return 0x8000;
  if (sum <= 1) return sum ? 3 : 1;
  return 2U << depth_log2(sum);
}
static int eighth_pixel(int fixed) {
  return ((fixed >> 13) & ~1) | ((fixed & 0x3ffe) != 0);
}
struct raster_cursor {
  struct JfgRasterCell *cells;
  unsigned index;
};
static struct JfgRasterCell *raster_cell(struct JfgRasterTarget *target,
    struct raster_cursor *cursor, unsigned address) {
  const unsigned index = address / JFG_RASTER_PAGE_CELLS;
  if (!cursor->cells || index != cursor->index) {
    cursor->cells = jfg_raster_write_page(target, address);
    cursor->index = index;
  }
  return cursor->cells ? &cursor->cells[address % JFG_RASTER_PAGE_CELLS] : NULL;
}
// The guest launch image consists of native-endian 32-bit words. Shadow
// full depth and fill writes, and just the coverage bit of a color write.
// A changed CPU input at the same address supersedes the older device value.
static unsigned raster_input(const struct JfgRasterTarget *target, unsigned address) {
  uint16_t halfword;
  memcpy(&halfword, target->snapshot + ((address ^ 1U) * 2), 2);
  return halfword;
}
static unsigned raster_value(const struct JfgRasterCell *cell, unsigned input) {
  if (!cell->valid || cell->source != input) return input;
  return cell->valid == 2 ? cell->value : ((input & ~1U) | (cell->value & 1));
}
static unsigned raster_hidden(const struct JfgRasterCell *cell, unsigned input) {
  return cell->valid && cell->source == input ? cell->hidden : 0;
}
static void raster_store(struct JfgRasterCell *cell, unsigned input, unsigned value,
                         unsigned hidden, int full) {
  if (full) cell->valid = 2;
  else if (cell->valid != 2 || cell->source != input) cell->valid = 1;
  cell->source = (uint16_t)input;
  cell->value = (uint16_t)value;
  cell->hidden = (uint8_t)hidden;
}
struct depth_plane {
  int32_t dx, dy, de;
  unsigned origin, delta, delta_exponent;
};
static struct depth_plane depth_plane(const struct JfgDisplayWork *w, unsigned op, unsigned words) {
  struct depth_plane z = {0};
  if (w->mode & 4) {
    z.origin = w->primitive_z & 0x7fff0000;
    z.delta = w->primitive_z & 0xffff;
  } else {
    if (op >= 8 && op <= 15 && (op & 1)) {
      z.origin = (uint32_t)(w->packet[words-2] >> 32);
      z.dx = (int32_t)w->packet[words-2];
      z.de = (int32_t)(w->packet[words-1] >> 32);
      z.dy = (int32_t)w->packet[words-1];
    }
    z.delta = depth_delta(z.dx, z.dy);
  }
  z.delta_exponent = depth_log2(z.delta);
  return z;
}
static int depth_pass(unsigned mode, unsigned packed, unsigned hidden, int z,
                      unsigned delta, int overflow, int *blend) {
  const unsigned old = depth_unpacked(packed), exponent = packed >> 13;
  unsigned memory_delta = 1U << (((packed & 3) << 2) | hidden);
  const int coplanar = exponent < 3 && memory_delta == 32768;
  if (exponent < 3) memory_delta = coplanar ? 65535 : maximum(memory_delta * 2, 16U >> exponent);
  const int tolerance = 8 << depth_log2(delta | memory_delta);
  const int near = coplanar || z - tolerance <= (int)old;
  const int far = coplanar || z + tolerance >= (int)old;
  *blend |= !overflow && (mode & 8) && far;
  switch ((mode >> 10) & 3) {
    case 2: return z < (int)old || old == 0x3ffff;
    case 3: return far && near && old != 0x3ffff;
    default: return old == 0x3ffff || (overflow ? z < (int)old : near);
  }
}
static unsigned stored_coverage(unsigned mode, unsigned coverage, unsigned previous, int blend) {
  switch ((mode >> 8) & 3) {
    case 0: return blend ? (coverage + previous > 7 ? 7 : coverage + previous) : coverage - 1;
    case 1: return (coverage + previous) & 7;
    case 2: return 7;
    default: return previous;
  }
}
struct sample_coverage { unsigned count, x, y, first; };
static struct sample_coverage sample_mask(int x, const int left[4], const int right[4]) {
  // Each SIMD lane is one subpixel row. Test its two sample positions
  // independently, then select the first occupied sample in raster order.
  static const unsigned char counts[16] = {0,1,1,2,1,2,2,3,1,2,2,3,2,3,3,4};
  const __m128i lo = _mm_loadu_si128((const __m128i*)left);
  const __m128i hi = _mm_loadu_si128((const __m128i*)right);
  const __m128i first = _mm_add_epi32(_mm_set1_epi32(x * 8), _mm_setr_epi32(0,2,0,2));
  const __m128i second = _mm_add_epi32(first, _mm_set1_epi32(4));
  const unsigned a = (unsigned)_mm_movemask_ps(_mm_castsi128_ps(
      _mm_andnot_si128(_mm_cmpgt_epi32(lo, first), _mm_cmpgt_epi32(hi, first))));
  const unsigned b = (unsigned)_mm_movemask_ps(_mm_castsi128_ps(
      _mm_andnot_si128(_mm_cmpgt_epi32(lo, second), _mm_cmpgt_epi32(hi, second))));
  struct sample_coverage result = {0};
  unsigned long row;
  if (_BitScanForward(&row, a | b)) {
    result.count = counts[a] + counts[b];
    result.y = row;
    result.x = (row & 1U) + ((a & (1U << row)) ? 0U : 2U);
    result.first = a & 1U;
  }
  return result;
}
struct raster_beats { unsigned depth, depth_reads, color; int64_t bank_cost; };
static void measure_depth_span(const struct JfgDisplayWork *w, struct JfgRasterTarget *target,
    const struct depth_plane *plane, struct raster_beats *beats, const struct JfgRdramPressure *pressure, int y, int first, int last,
    const int left[4], const int right[4], int xh, int sh, int yh, int forward) {
  if (!target || !w->width || w->color_bits != 16 || target->failed) return;
  const unsigned mode = (unsigned)w->mode, cycle = (unsigned)(w->mode >> 52) & 3;
  const unsigned color = (w->color >> 1) + w->width * y, depth = (w->depth >> 1) + w->width * y;
  if (color + last >= target->size / 2 || depth + last >= target->size / 2 || cycle == 2) return;
  struct raster_cursor color_page = {0}, depth_page = {0};
  if (cycle == 3) {
    // A fill overwrites the entire visible and hidden halfword. Acquire
    // each writable page once while preserving that pixel's launch source.
    const unsigned end = color + last + 1;
    for (unsigned begin = color + first; begin < end; ) {
      const unsigned offset = begin % JFG_RASTER_PAGE_CELLS;
      const unsigned room = JFG_RASTER_PAGE_CELLS - offset;
      const unsigned count = end - begin < room ? end - begin : room;
      struct JfgRasterCell *page = jfg_raster_write_page(target, begin);
      if (!page) return;
      for (unsigned i = 0; i < count; ++i) {
        const unsigned address = begin + i;
        const unsigned value = (address & 1U) ? w->fill_color & 65535U : w->fill_color >> 16;
        raster_store(page + offset + i, raster_input(target, address), value, (value & 1U) ? 3U : 0U, 1);
      }
      begin += count;
    }
    return;
  }
  const int compare = (mode & 16) != 0, update = (mode & 32) != 0;
  const int late = !((sh < 0) ^ !!forward);
  const int major = edge_at(xh, sh, y * 4 + (late ? 3 : 0) - (yh & ~3));
  const unsigned edge_z = plane->origin + (unsigned)(y - (yh >> 2)) * (unsigned)plane->de;
  const int de = plane->de & ~511, dy = plane->dy & ~511;
  const int offset = late ? (de - (de >> 2)) - (dy - (dy >> 2)) : 0;
  const unsigned row_z = ((edge_z & ~511U) + (unsigned)offset -
      (((unsigned)major >> 8) & 255) * ((unsigned)(plane->dx >> 8) & ~1U)) & ~1023U;
  int full_left = left[0], full_right = right[0];
  for (int i = 1; i < 4; ++i) {
    if (left[i] > full_left) full_left = left[i];
    if (right[i] < full_right) full_right = right[i];
  }
  unsigned last_color = ~0U, last_depth = ~0U;
  if (compare) {
    const unsigned reads = (depth + last) / 4 - (depth + first) / 4 + 1;
    beats->depth_reads += reads;
    if (pressure->banked) beats->bank_cost += jfg_rdram_bank_cost(pressure, (depth + first) * 2, reads);
  }
  for (int x = first; x <= last; ++x) {
    struct sample_coverage coverage = {8, 0, 0, 1};
    if (x * 8 < full_left || x * 8 + 6 >= full_right) coverage = sample_mask(x, left, right);
    if (!((mode & 8) ? coverage.count : coverage.first)) continue;
    const unsigned color_address = color + x, depth_address = depth + x;
    struct JfgRasterCell *cc = raster_cell(target, &color_page, color_address);
    if (!cc) return;
    const unsigned ci = raster_input(target, color_address), prior = raster_value(cc, ci);
    const unsigned memory_coverage = (mode & 64) ? (((prior & 1) << 2) | raster_hidden(cc, ci)) : 7;
    const int overflow = (memory_coverage + coverage.count) & 8;
    const unsigned interpolated = (row_z + (unsigned)(x - (major >> 16)) * (unsigned)plane->dx) >> 10;
    int z = (int)(interpolated >> 3);
    if (coverage.count < 8) z = (int)((interpolated << 2) + coverage.x * (plane->dx >> 10)
                                                          + coverage.y * (plane->dy >> 10)) >> 5;
    if ((z & 0x60000) == 0x40000) z = 0x3ffff;
    else if ((z & 0x60000) == 0x60000) z = 0;
    else z &= 0x3ffff;
    int blend = (mode & 0x4000) != 0;
    struct JfgRasterCell *zc = NULL;
    unsigned zi = 0;
    if (compare || update) {
      zc = raster_cell(target, &depth_page, depth_address);
      if (!zc) return;
      zi = raster_input(target, depth_address);
      if (compare && !depth_pass(mode, raster_value(zc, zi), raster_hidden(zc, zi),
                                 z, plane->delta, overflow, &blend)) continue;
    }
    if (!compare) blend |= !overflow && (mode & 8);
    const unsigned cv = stored_coverage(mode, coverage.count, memory_coverage, blend);
    raster_store(cc, ci, (prior & ~1U) | (cv >> 2), cv & 3, 0);
    if (color_address / 4 != last_color) { last_color = color_address / 4; ++beats->color;
      if (pressure->banked) beats->bank_cost += pressure->bank[(color_address >> 19) & 7]; }
    if (update) {
      raster_store(zc, zi, depth_packed(z) | (plane->delta_exponent >> 2), plane->delta_exponent & 3, 1);
      if (depth_address / 4 != last_depth) { last_depth = depth_address / 4; ++beats->depth;
        if (pressure->banked) beats->bank_cost += pressure->bank[(depth_address >> 19) & 7]; }
    }
  }
}

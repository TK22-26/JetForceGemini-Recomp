#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
struct JfgRasterMemory;
struct JfgRasterMemory *jfg_raster_fork(const struct JfgRasterMemory *source);
void jfg_raster_release(struct JfgRasterMemory *memory);
size_t jfg_raster_bytes(const struct JfgRasterMemory *memory);
// Pages this memory created or copied on write since it was forked from its
// ancestors (inherited by forks). The difference between two readings is the
// storage a fork taken at the first reading retains exclusively, at most.
uint64_t jfg_raster_versions(const struct JfgRasterMemory *memory);
size_t jfg_raster_version_bytes(uint64_t versions);

enum { JFG_RASTER_PAGE_CELLS = 2048 };
struct JfgRasterCell {
  uint16_t source, value;
  uint8_t valid, hidden;
};
struct JfgRasterTarget {
  struct JfgRasterMemory *memory;
  const uint8_t *snapshot;
  size_t size;
  int failed;
};
// The page is exclusive to this measurement. A row can cross a page boundary.
struct JfgRasterCell *jfg_raster_write_page(struct JfgRasterTarget *target, uint32_t halfword);
// Diagnostic serialization (RSP task replay/parity harness): visit every
// present page in index order, or rebuild an exclusive memory page by page.
typedef int (*JfgRasterPageVisitor)(void *user, unsigned page, const struct JfgRasterCell *cells);
int jfg_raster_visit(const struct JfgRasterMemory *memory, JfgRasterPageVisitor visit, void *user);
int jfg_raster_import_page(struct JfgRasterMemory *memory, unsigned page, const struct JfgRasterCell *cells);
#ifdef __cplusplus
}
#endif

#include "raster_memory.h"
#include <stdlib.h>
#include <string.h>
#include <windows.h>

// A task or yield checkpoint owns its directory. Most forks leave whole
// regions untouched, especially audio tasks between two graphics segments.
// Share page tables until a writer reaches that particular region.
enum { pages_per_group = 32, group_count = 2048 / pages_per_group };
struct raster_page {
  volatile LONG owners;
  struct JfgRasterCell cells[JFG_RASTER_PAGE_CELLS];
};
struct page_group {
  volatile LONG owners;
  struct raster_page *pages[pages_per_group];
};
struct JfgRasterMemory {
  unsigned used_pages, used_groups;
  struct page_group *groups[group_count];
  uint64_t versions;
};

struct JfgRasterMemory *jfg_raster_fork(const struct JfgRasterMemory *source) {
  struct JfgRasterMemory *memory = calloc(1, sizeof(*memory));
  if (memory && source) {
    *memory = *source;
    for (unsigned i = 0; i < group_count; ++i)
      if (memory->groups[i]) InterlockedIncrement(&memory->groups[i]->owners);
  }
  return memory;
}
static void drop_page(struct raster_page *page) {
  if (!InterlockedDecrement(&page->owners)) free(page);
}
static void drop_group(struct page_group *group) {
  if (InterlockedDecrement(&group->owners)) return;
  for (unsigned i = 0; i < pages_per_group; ++i)
    if (group->pages[i]) drop_page(group->pages[i]);
  free(group);
}
void jfg_raster_release(struct JfgRasterMemory *memory) {
  if (!memory) return;
  for (unsigned i = 0; i < group_count; ++i)
    if (memory->groups[i]) drop_group(memory->groups[i]);
  free(memory);
}
uint64_t jfg_raster_versions(const struct JfgRasterMemory *memory) {
  return memory ? memory->versions : 0;
}
size_t jfg_raster_version_bytes(uint64_t versions) {
  return (size_t)versions * (sizeof(struct raster_page) + sizeof(struct page_group) / pages_per_group);
}
size_t jfg_raster_bytes(const struct JfgRasterMemory *memory) {
  return memory ? sizeof(*memory) + memory->used_groups * sizeof(struct page_group)
      + memory->used_pages * sizeof(struct raster_page) : 0;
}
static struct page_group *writable_group(struct JfgRasterMemory *memory, unsigned index) {
  struct page_group *group = memory->groups[index];
  if (!group) {
    group = calloc(1, sizeof(*group));
    if (!group) return NULL;
    group->owners = 1;
    memory->groups[index] = group;
    ++memory->used_groups;
  } else if (ReadAcquire(&group->owners) != 1) {
    struct page_group *copy = malloc(sizeof(*copy));
    if (!copy) return NULL;
    copy->owners = 1;
    memcpy(copy->pages, group->pages, sizeof(copy->pages));
    for (unsigned i = 0; i < pages_per_group; ++i)
      if (copy->pages[i]) InterlockedIncrement(&copy->pages[i]->owners);
    memory->groups[index] = copy;
    drop_group(group);
    group = copy;
  }
  return group;
}
struct JfgRasterCell *jfg_raster_write_page(struct JfgRasterTarget *target, uint32_t halfword) {
  const unsigned index = halfword / JFG_RASTER_PAGE_CELLS;
  if (index >= 2048 || halfword >= target->size / 2) return NULL;
  struct JfgRasterMemory *memory = target->memory;
  struct page_group *group = writable_group(memory, index / pages_per_group);
  if (!group) { target->failed = 1; return NULL; }
  struct raster_page **slot = &group->pages[index % pages_per_group];
  struct raster_page *page = *slot;
  if (!page) {
    page = calloc(1, sizeof(*page));
    if (!page) { target->failed = 1; return NULL; }
    page->owners = 1;
    *slot = page;
    ++memory->used_pages;
    ++memory->versions;
  } else if (ReadAcquire(&page->owners) != 1) {
    struct raster_page *copy = malloc(sizeof(*copy));
    if (!copy) { target->failed = 1; return NULL; }
    memcpy(copy->cells, page->cells, sizeof(copy->cells));
    copy->owners = 1;
    *slot = copy;
    drop_page(page);
    page = copy;
    ++memory->versions;
  }
  return page->cells;
}
int jfg_raster_visit(const struct JfgRasterMemory *memory, JfgRasterPageVisitor visit, void *user) {
  if (!memory) return 1;
  for (unsigned g = 0; g < group_count; ++g) {
    const struct page_group *group = memory->groups[g];
    if (!group) continue;
    for (unsigned i = 0; i < pages_per_group; ++i)
      if (group->pages[i] && !visit(user, g * pages_per_group + i, group->pages[i]->cells)) return 0;
  }
  return 1;
}
int jfg_raster_import_page(struct JfgRasterMemory *memory, unsigned page, const struct JfgRasterCell *cells) {
  if (!memory || page >= 2048) return 0;
  struct JfgRasterTarget target = {memory, NULL, 0x800000, 0};
  struct JfgRasterCell *destination = jfg_raster_write_page(&target, page * JFG_RASTER_PAGE_CELLS);
  if (!destination) return 0;
  memcpy(destination, cells, sizeof(struct JfgRasterCell) * JFG_RASTER_PAGE_CELLS);
  return 1;
}

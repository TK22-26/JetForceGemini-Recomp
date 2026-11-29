// Additional Modern shoulder camera probes run against a private snapshot.
// The game's first scenery query still executes normally on the guest clock.
#include "recomp.h"
#include "funcs.h"
#include <setjmp.h>
#include <fenv.h>
#include <stddef.h>
#include <stdlib.h>

typedef struct {
    jmp_buf unavailable;
    size_t bytes;
    int overlay_loaded;
} CameraProbe;

static size_t camera_offset(CameraProbe* probe, uint64_t address, size_t width) {
    const uint64_t offset = address - UINT64_C(0xffffffff80000000);
    if (offset >= probe->bytes || width > probe->bytes - offset || (offset & (width - 1)))
        longjmp(probe->unavailable, 1);
    return (size_t)offset;
}

// Retain the recompiler's native-word byte lanes, restricting every access
// (including guest stack temporaries) to the supplied snapshot.
#undef MEM_W
#undef MEM_H
#undef MEM_HU
#undef MEM_B
#undef MEM_BU
#define CAMERA_MEMORY(type, lane, offset, reg) \
    (*(type*)(rdram + (camera_offset(probe, (uint64_t)(reg) + (offset), sizeof(type)) ^ (lane))))
#define MEM_W(offset, reg)  CAMERA_MEMORY(int32_t,  0, offset, reg)
#define MEM_H(offset, reg)  CAMERA_MEMORY(int16_t,  2, offset, reg)
#define MEM_HU(offset, reg) CAMERA_MEMORY(uint16_t, 2, offset, reg)
#define MEM_B(offset, reg)  CAMERA_MEMORY(int8_t,   3, offset, reg)
#define MEM_BU(offset, reg) CAMERA_MEMORY(uint8_t,  3, offset, reg)

#include JFG_CAMERA_PROBE_BODY

int jfg_camera_probe(uint8_t* rdram, size_t size, recomp_context* cpu, int overlay_loaded) {
    CameraProbe probe;
    fenv_t previous;
    if (feholdexcept(&previous) != 0) return 0;
    probe.bytes = size;
    probe.overlay_loaded = overlay_loaded;
    int available;
    if (setjmp(probe.unavailable) == 0) {
        CAMERA_COLLISION_ROOT(&probe, rdram, cpu);
        available = 1;
    } else available = 0;
    if (fesetenv(&previous) != 0) abort();
    return available;
}

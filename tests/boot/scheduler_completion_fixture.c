/* Uses the configured game's generated SP, DP and completion routines.
 * The fixture controls interrupt order and the SDK yield result. */
#include "recomp.h"
#include "scheduler_fixture_bindings.h"
#include <stdio.h>
#include <string.h>

enum { scheduler = 0x1000, task = 0x2000, queue = 0x3000, message = 0x3010 };
static int32_t bases[MAIN_SECTION_INDEX + 1] = { [MAIN_SECTION_INDEX] = (int32_t)MAIN_SECTION_BASE };
int32_t* section_addresses = bases;
int jfg_phase9_cached_timing_span(unsigned kind, unsigned pc, unsigned end, unsigned flags,
        unsigned count, const uint64_t* words, const unsigned char* actions, unsigned length, void* context) {
    return 0;
}
static uint8_t memory[0x8000];
static int yielded, sends, repairs, queries;
static uint32_t guest(unsigned offset) { return 0x80000000u + offset; }
static void store(unsigned offset, uint32_t value) { memcpy(memory + offset, &value, 4); }
static uint32_t load(unsigned offset) { uint32_t value; memcpy(&value, memory + offset, 4); return value; }

static void yield_query(uint8_t* ram, recomp_context* c) { ++queries; c->r2 = yielded; }
static void schedule(uint8_t* ram, recomp_context* c) { c->r2 = c->r7; }
static void send_message(uint8_t* ram, recomp_context* c) {
    if ((uint32_t)c->r4 != guest(queue) || (uint32_t)c->r5 != guest(message) || c->r6 != 1) abort();
    ++sends;
    c->r2 = 0;
}
void jfg_note_late_graphics_yield(unsigned address) {
    if (address != guest(task)) abort();
    ++repairs;
}
recomp_func_t* get_function(int32_t address) {
    switch ((uint32_t)address) {
    case YIELD_QUERY: return yield_query;
    case SC_SCHEDULE: return schedule;
    case SEND_MESSAGE: return send_message;
    case TASK_COMPLETE: return fixture_task_complete;
    default: abort();
    }
}
static void interrupt(recomp_func_t* handler) {
    recomp_context c = {0};
    c.r4 = U64(S32(guest(scheduler)));
    c.r29 = U64(S32(guest(0x7000)));
    handler(memory, &c);
    if ((uint32_t)c.r29 != guest(0x7000)) abort();
}

static void check(int fixed, int dp_first, int request, int actually_yielded, int last, int early_frame) {
    memset(memory, 0, sizeof(memory));
    sends = repairs = queries = 0;
    yielded = actually_yielded;
    store(scheduler + 0x2f4, guest(task));
    store(scheduler + 0x2f8, guest(task));
    store(scheduler + 0x300, early_frame ? 1 : 4);
    store(task + 4, 3 | (request ? 0x10 : 0));
    store(task + 8, 3 | (last ? 0x20 : 0));
    store(task + 0x50, guest(queue));
    store(task + 0x54, guest(message));
    if (dp_first) interrupt(fixture_dp);
    interrupt(fixed ? jfg_fixed_rsp_handler : fixture_sp);
    if (!dp_first) interrupt(fixture_dp);
    const int race = dp_first && request && !actually_yielded;
    const int complete = !actually_yielded && (fixed || !race);
    const int deferred = complete && last && early_frame;
    if (queries != request || repairs != (fixed && race) || sends != (complete && !deferred)
            || load(scheduler + 0x2f4) || load(scheduler + 0x2f8)
            || load(scheduler + 0x2fc) != (deferred ? guest(task) : 0)
            || load(scheduler + 0x2e8) != (actually_yielded ? guest(task) : 0)
            || (load(task + 4) & 3) != (actually_yielded ? 2u : 0u)) {
        fprintf(stderr, "fixed=%d DP-first=%d request=%d yielded=%d last=%d early=%d, sends=%d repairs=%d\n",
            fixed, dp_first, request, actually_yielded, last, early_frame, sends, repairs);
        abort();
    }
}
int main(void) {
    int count = 0;
    for (int fixed = 0; fixed <= 1; ++fixed)
        for (int dp_first = 0; dp_first <= 1; ++dp_first)
            for (int request = 0; request <= 1; ++request)
                for (int result = 0; result <= request; ++result)
                    for (int last = 0; last <= 1; ++last)
                        for (int early = 0; early <= 1; ++early) {
                            check(fixed, dp_first, request, result, last, early);
                            ++count;
                        }
    printf("%d scheduler completion cases passed\n", count);
    return 0;
}

/* Private NTSC-U SummerCart observer. Raw integer words only on the game thread. */
typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef signed short s16;
#define W(a) (*(volatile u32 *)(unsigned long)(a))
#define H(a) (*(volatile u16 *)(unsigned long)(a))
#define B(a) (*(volatile u8 *)(unsigned long)(a))
#define CART 0xbffe1100u
#define RING (CART + 64u)
#define TAG 0xa0680504u
#define VI 0x8010598cu
#define STAGE 0xa068050cu
#define ROW_WORDS 19
#define CAPACITY 48
#define QUEUED 128
#if defined(JFG_SCENE_TIMING)
#define MAGIC 0x4a465343u /* JFSC */
#elif defined(JFG_TASK_IRQS)
#define MAGIC 0x4a464952u /* JFIR */
#elif defined(JFG_TASK_COUNTERS)
#define MAGIC 0x4a46544bu /* JFTK */
#elif defined(JFG_WORKLOAD_TIMING)
#define MAGIC 0x4a46574cu /* JFWL */
#elif defined(JFG_GROUND_TIMING)
#define MAGIC 0x4a464741u /* JFGA */
#else
#define MAGIC 0x4a463438u
#endif
#define NONE 0x80000000u
enum Event { FRAME, UPDATE, SHOT, PASSES_AWAY, FALL, CONTACT, REMOVE, FREE_REQUEST, EVENT_COUNT };
extern char frame_resume[], update_entry[], shot_entry[], passes_away_entry[], fall_entry[],
    contact_entry[], remove_entry[], free_entry[];
struct Site {
    u32 offset, first, second, mask;
    char *entry;
};
/* Only one displaced word has a loader relocation (the high half at fall entry). */
static const struct Site sites[] = {{0x10600, 0x27bdfe98, 0xafbf0034, ~0u, update_entry},
                                    {0x10548, 0x848e004a, 0x8c820068, ~0u, shot_entry},
                                    {0x0c038, 0x27bdffe8, 0xafbf0014, ~0u, passes_away_entry},
                                    {0x04f88, 0x27bdffd8, 0x3c0e0000, 0xffff0000u, fall_entry},
                                    {0x11f78, 0x444cf800, 0x8e500000, ~0u, contact_entry},
                                    {0x09a14, 0x27bdffa0, 0xafb00018, ~0u, remove_entry},
                                    {0, 0x27bdffe8, 0xafbf0014, ~0u, free_entry}};
struct Row {
    u32 word[ROW_WORDS];
};
static struct Row queue[QUEUED];
static u32 head, tail, sequence, published, dropped, installed, max_drain_ticks;
static u32 trampolines[EVENT_COUNT][8] __attribute__((aligned(32)));
static u32 addr(const void *p) { return (u32)(unsigned long)p; }
static int valid(u32 p, u32 size) {
    return !(p & 3) && p >= 0x80000000u && p <= 0x80400000u - size;
}
static u32 count(void) {
    u32 n;
    __asm__ volatile("mfc0 %0,$9" : "=r"(n));
    return n;
}
static u32 jump(u32 pc) { return 0x08000000u | ((pc >> 2) & 0x03ffffffu); }
static void code_sync(u32 pc) {
    __asm__ volatile("sync\n\tcache 0x10,0(%0)\n\tsync" ::"r"(pc) : "memory");
}
static void patch(u32 event, u32 pc, const struct Site *site) {
    u32 dest = addr(trampolines[event]), dst = dest | 0x20000000u;
    u32 source = pc | 0x20000000u, back = pc + 8, first = W(source), second = W(source + 4);
    int framed = event != SHOT && event != CONTACT;
    W(dst) = framed ? 0 : first;
    W(dst + 4) = jump(back);
    W(dst + 8) = second;
    code_sync(dest);
    W(source + 4) = framed ? first : 0;
    W(source) = jump(addr(site->entry));
    code_sync(pc);
    /* An entry can cross an I-cache line. */
    code_sync(pc + 4);
}
#if !defined(JFG_GROUND_TIMING) && !defined(JFG_WORKLOAD_TIMING)
static void install(void) {
    u32 table = W(0x800feaa0u);
    if (!valid(table, 128))
        return;
    u32 row = table + 3 * 32, base = W(row);
    if (!valid(base, 0x17a10) || W(row + 4) != 0x01ed54e0u || W(row + 8) != 0x17a10)
        return;
    if (installed == base && W((base + sites[0].offset) | 0x20000000u) == jump(addr(update_entry)))
        return;
    for (u32 event = UPDATE; event < EVENT_COUNT; ++event) {
        const struct Site *s = &sites[event - 1];
        u32 pc = event == FREE_REQUEST ? 0x800079b8u : base + s->offset;
        u32 p = pc | 0x20000000u;
        if (event == FREE_REQUEST && W(p) == jump(addr(free_entry)))
            continue;
        if (W(p) != s->first || (W(p + 4) & s->mask) != s->second)
            return;
    }
    for (u32 event = UPDATE; event < EVENT_COUNT; ++event) {
        const struct Site *s = &sites[event - 1];
        u32 pc = event == FREE_REQUEST ? 0x800079b8u : base + s->offset;
        if (W(pc | 0x20000000u) != jump(addr(s->entry)))
            patch(event, pc, s);
    }
    installed = base;
}
#endif
static void put(u32 address, u32 value) {
    W(address) = value;
    while (W(0xa4600010u) & 3u) {
    }
}
static void flush(void) {
    if (W(0xa4600010u) & 3u)
        return;
    u32 start = count(), tag = W(TAG);
    if (W(CART) != MAGIC || W(CART + 8) != tag) {
        put(CART, 0);
        put(CART + 4, 1);
        put(CART + 8, tag);
        put(CART + 12, 0);
        put(CART + 16, 0);
        put(CART + 20, 0);
        put(CART + 24, 0);
        put(CART + 28, 0);
        put(CART, MAGIC);
    }
    for (u32 limit = 0; tail != head && limit < 12; ++limit, ++tail) {
        struct Row *r = &queue[tail & (QUEUED - 1)];
        u32 seq = r->word[0], slot = RING + (seq % CAPACITY) * ROW_WORDS * 4;
        put(slot + (ROW_WORDS - 1) * 4, 0);
        for (u32 j = 0; j < ROW_WORDS - 1; ++j)
            put(slot + j * 4, r->word[j]);
        put(slot + (ROW_WORDS - 1) * 4, seq);
        published = seq;
    }
    put(CART + 12, published);
    put(CART + 16, sequence);
    put(CART + 20, dropped);
    put(CART + 28, installed);
    u32 spent = count() - start;
    if (spent > max_drain_ticks) {
        max_drain_ticks = spent;
        put(CART + 24, spent);
    }
}
#if defined(JFG_WORKLOAD_TIMING)
#include "workload_cart.inc"
#elif defined(JFG_GROUND_TIMING)
#include "ground_cart.inc"
#else
static u32 species(u32 actor) {
    if (!valid(actor, 0xa4) || H(actor + 0x48) != 24)
        return 0;
    u32 header = W(actor + 0x40);
    if (!valid(header, 20))
        return 0;
    if (W(header + 4) == 0x44726167u && W(header + 8) == 0x47616c61u &&
        W(header + 12) == 0x7869616eu && !B(header + 16))
        return 1;
    if (W(header + 4) == 0x47616c61u && W(header + 8) == 0x7869616eu && B(header + 12) == '5' &&
        !B(header + 13))
        return 2;
    return 0;
}
/* timestamp and s2 are captured in the assembly bridge before the C call. */
u32 flight_hook(u32 event, u32 actor, u32 arg, u32 ra, u32 timestamp, u32 s2) {
    if (event == FRAME) {
        install();
        flush();
        return addr(frame_resume);
    }
    u32 back = addr(trampolines[event]);
    if (event == FALL) {
        if (ra != installed + 0x11de4 || actor != 12 || !valid(s2, 4))
            return back;
        actor = W(s2);
    } else if (event == CONTACT) {
        if (!valid(s2, 4))
            return back;
        actor = W(s2);
    }
    u32 type = species(actor);
    if (!type || (event == FREE_REQUEST && B(actor + 0xa0)))
        return back;
    u32 seq = ++sequence;
    if (head - tail == QUEUED) {
        ++dropped;
        return back;
    }
    struct Row *r = &queue[head++ & (QUEUED - 1)];
    u32 properties = W(actor + 0x4c);
    r->word[0] = seq;
    r->word[1] = timestamp;
    r->word[2] = W(VI);
    r->word[3] = W(STAGE);
    r->word[4] = event;
    r->word[5] = actor;
    r->word[6] = W(actor + 0x68);
    r->word[7] = H(actor + 0x4a);
    r->word[8] = valid(properties, 8) ? (u32)(int)(s16)H(properties + 6) : NONE;
    for (u32 i = 0; i < 3; ++i) {
        r->word[9 + i] = W(actor + 0xc + 4 * i);
        r->word[12 + i] = W(actor + 0x1c + 4 * i);
    }
    r->word[15] = event == UPDATE ? arg : NONE;
    r->word[16] = W(TAG);
    r->word[17] = (W(0x800fb114u) << 8) | type;
    return back;
}
#endif

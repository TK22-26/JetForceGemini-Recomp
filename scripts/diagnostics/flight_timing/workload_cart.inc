/* US revision. Count ticks measure OS callback boundaries. */
enum {
    SYNC_ENTER = UPDATE,
    SP_START = PASSES_AWAY,
    SP_HANDLE = FALL,
    DP_HANDLE = REMOVE,
    WAIT_ENTER = FREE_REQUEST
};
static const struct Site probe_sites[EVENT_COUNT] = {
    [SYNC_ENTER] = {0x80054fc4, 0x27bdffd0, 0x80620000, ~0u, update_entry},
    [SP_START] = {0x800991bc, 0x27bdffe8, 0xafbf0014, ~0u, passes_away_entry},
    [SP_HANDLE] = {0x800507f8, 0x27bdffc8, 0xafbf001c, ~0u, fall_entry},
    [DP_HANDLE] = {0x80050924, 0x27bdffd8, 0xafbf0014, ~0u, remove_entry},
    [WAIT_ENTER] = {0x8004dcb0, 0x27bdffd8, 0x3c0e800a, ~0u, free_entry},
};
extern char wait_return_entry[];
volatile u32 wait_return_count;
#ifdef JFG_TASK_COUNTERS
static u32 active, start_stamp, task_type, task_flags, anomalies;
static u32 counters[4];
#ifdef JFG_TASK_IRQS
extern char irq_sp_entry[], irq_dp_entry[];
volatile u32 task_irq[4];
static u32 consumed_irq[2];
static int kernel_sites_match(void) {
    const u32 call = 0x0c000000u | (0x800755b0u >> 2 & 0x03ffffffu);
    return W(0xa007535c) == call && W(0xa0075360) == 0x24040020u &&
           W(0xa0075468) == call && W(0xa007546c) == 0x24040048u &&
           W(0xa00755b0) == 0x3c0a8010u && W(0xa00755bc) == 0x8d490000u;
}
static void install_kernel_stamps(void) {
    W(0xa007535c) = jump(addr(irq_sp_entry)) | 0x04000000u;
    W(0xa0075468) = jump(addr(irq_dp_entry)) | 0x04000000u;
    code_sync(0x8007535c);
    code_sync(0x80075468);
}
#endif
static void sample_task(u32 event, u32 task, u32 stamp) {
    ++sequence;
    if (head - tail == QUEUED) {
        ++dropped;
        return;
    }
    volatile u32 *row = queue[head++ & (QUEUED - 1)].word;
    row[0] = sequence;
    row[1] = stamp;
    row[2] = W(VI);
    row[3] = W(STAGE);
    row[4] = event == 1 ? start_stamp : stamp;
    row[5] = task;
    row[6] = event == 1 ? task_type : 3u;
#ifdef JFG_TASK_IRQS
    const u32 source = event - 1u;
    const u32 generation = task_irq[2u * source + 1u];
    row[7] = generation == consumed_irq[source] + 1u ? task_irq[2u * source] : 0;
    consumed_irq[source] = generation;
#else
    row[7] = valid(task, 64) ? W(task + 16) : 0;
#endif
    row[8] = valid(task, 64) ? W(task + 48) : 0;
    row[9] = valid(task, 64) ? W(task + 52) : 0;
    row[10] = W(0xa4040010u);
    for (u32 i = 0; i < 4; ++i) {
        u32 end = W(0xa4100010u + i * 4);
        row[11 + i] = event == 1 ? (end - counters[i]) & 0xffffffu : end & 0xffffffu;
    }
    row[15] = event == 1 ? task_flags : W(0xa410000cu);
#ifdef JFG_TASK_IRQS
    row[15] = (row[15] & 0xffffu) | ((u32)B(0x800fd7bdu) << 16);
#endif
    row[16] = W(TAG);
    row[17] = (W(0x800fb114u) << 16) | (anomalies & 65535u);
}
#else
static u32 sync_enter, sync_vi, sync_queue, wait_enter, wait_queue;
static u32 start_at, start_task, start_type, graphics_ticks, audio_ticks, rsp_events, dp_events,
    anomalies;
static u32 graphics_submissions, audio_submissions, last_dp_count, last_size;
#endif
static void install_workload(void) {
    if (installed)
        return;
    for (u32 i = 1; i < EVENT_COUNT; ++i) {
        const struct Site *s = &probe_sites[i];
        if (!s->entry)
            continue;
        u32 k = s->offset | 0x20000000u;
        if (W(k) != s->first || W(k + 4) != s->second)
            return;
    }
    /* Preserve the two original epilogue instructions in the return probe. */
    if (W(0xa004dd74) != 0x8fbf0014u || W(0xa004dd78) != 0x27bd0028u)
        return;
#ifdef JFG_TASK_IRQS
    if (!kernel_sites_match())
        return;
    install_kernel_stamps();
#endif
    W(0xa004dd78) = 0;
    W(0xa004dd74) = jump(addr(wait_return_entry));
    code_sync(0x8004dd74);
    code_sync(0x8004dd78);
    for (u32 i = 1; i < EVENT_COUNT; ++i)
        if (probe_sites[i].entry)
            patch(i, probe_sites[i].offset, &probe_sites[i]);
    installed = 1;
}
#ifdef JFG_TASK_COUNTERS
u32 flight_hook(u32 event, u32 arg, u32 arg1, u32 ra, u32 stamp, u32 s2) {
    (void)arg1;
    (void)ra;
    (void)s2;
    if (event == FRAME) {
        install_workload();
        flush();
        return addr(frame_resume);
    }
    if (event == SP_START) {
        if (active)
            ++anomalies;
        if (valid(arg, 64)) {
            active = arg;
            start_stamp = stamp;
            task_type = W(arg);
            task_flags = W(arg + 4);
            for (u32 i = 0; i < 4; ++i)
                counters[i] = W(0xa4100010u + i * 4) & 0xffffffu;
        } else
            ++anomalies;
    } else if (event == SP_HANDLE) {
        u32 current = valid(arg, 0x300) ? W(arg + 0x2f4) : 0;
        if (current && active == current + 0x10)
            sample_task(1, active, stamp);
        else
            ++anomalies;
        active = 0;
    } else if (event == DP_HANDLE) {
        u32 current = valid(arg, 0x300) ? W(arg + 0x2f8) : 0;
        sample_task(2, current ? current + 0x10 : 0, stamp);
    }
    return addr(trampolines[event]);
}
#else
u32 flight_hook(u32 event, u32 arg, u32 arg1, u32 ra, u32 stamp, u32 s2) {
    (void)arg1;
    (void)ra;
    (void)s2;
    if (event == FRAME) {
        install_workload();
        if (sync_enter && head - tail < QUEUED) {
#ifdef JFG_SCENE_TIMING
            volatile u32 *row = queue[head++ & (QUEUED - 1)].word;
#else
            u32 *row = queue[head++ & (QUEUED - 1)].word;
#endif
            row[0] = ++sequence;
            row[1] = stamp;
            row[2] = W(VI);
            row[3] = W(STAGE);
#ifdef JFG_SCENE_TIMING
            const u32 list = W(0x800f2d0cu);
            u32 player = W(0x800f2d10u) && valid(list, 4) ? W(list) : 0;
            if (!valid(player, 0xa4))
                player = 0;
            row[4] = last_dp_count;
            row[5] = graphics_ticks;
            row[6] = audio_ticks;
            row[7] = dp_events;
            row[8] = graphics_submissions;
            row[9] = player;
            row[10] = player ? W(player + 0xc) : 0;
            row[11] = player ? W(player + 0x10) : 0;
            row[12] = player ? W(player + 0x14) : 0;
            row[13] = ((u32)B(0x800fb0c2u) << 24) | ((u32)B(0x800fb0c3u) << 16) |
                      (W(0x800f6da0u) & 0xffffu);
            row[14] = (player ? (u32)H(player + 0x4a) << 16 : 0) |
                      ((u32)B(0x800fd7bdu) << 8) | B(0x800a51b0u);
            row[15] = last_size;
#else
            row[4] = sync_enter;
            row[5] = sync_vi;
            row[6] = sync_queue;
            row[7] = wait_enter;
            row[8] = wait_return_count;
            row[9] = wait_queue;
            row[10] = graphics_ticks;
            row[11] = audio_ticks;
            row[12] = (rsp_events << 16) | (dp_events & 65535);
            row[13] = (graphics_submissions << 16) | (audio_submissions & 65535);
            row[14] = last_dp_count;
            row[15] = last_size;
#endif
            row[16] = W(TAG);
            row[17] = (W(0x800fb114u) << 16) | (anomalies & 65535);
        }
        flush();
        return addr(frame_resume);
    }
    /* Both OSMesgQueue objects are embedded in the US game data section. */
    if (event == SYNC_ENTER) {
        sync_enter = stamp;
        sync_vi = W(VI);
        sync_queue = W(0x800feb88u);
    } else if (event == WAIT_ENTER) {
        wait_enter = stamp;
        wait_queue = (W(0x800a35e4u) ? 0x80000000u : 0) | (W(0x800fe4c0u) & 65535u);
    } else if (event == SP_START) {
        if (start_task)
            ++anomalies;
        if (valid(arg, 64)) {
            start_task = arg;
            start_type = W(arg);
            start_at = stamp;
            if (start_type == 1) {
                ++graphics_submissions;
                last_size = W(arg + 0x34);
            } else if (start_type == 2)
                ++audio_submissions;
            else
                ++anomalies;
        } else
            ++anomalies;
    } else if (event == SP_HANDLE) {
        ++rsp_events;
        /* Match the interrupted OS task to the segment start, including resumptions. */
        u32 task = valid(arg, 0x300) ? W(arg + 0x2f4) : 0;
        if (task && start_task == task + 0x10) {
            if (start_type == 1)
                graphics_ticks += stamp - start_at;
            else if (start_type == 2)
                audio_ticks += stamp - start_at;
        } else
            ++anomalies;
        start_task = 0;
    } else if (event == DP_HANDLE) {
        ++dp_events;
        last_dp_count = stamp;
    }
    return addr(trampolines[event]);
}
#endif

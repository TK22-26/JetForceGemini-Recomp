/* US Swamp bog control entries. Both original functions receive (actor, timestep).
 * The assembler saves the full register set after their original stack adjustment. */
enum { ANT_ENTRY = UPDATE, PLAYER_ENTRY = PASSES_AWAY };
#define ROOM 0x800fb114u
#define PLAYER_LIST 0x800f2d0cu
#define PLAYER_COUNT 0x800f2d10u
#define STICK_X 0x800fb0c2u
#define BUTTONS 0x800f6da0u

static const struct Site player_site = {0, 0x27bdff70, 0xafbf002c, ~0u, passes_away_entry};

static void install_site(u32 event, u32 pc, const struct Site *site) {
    u32 source = pc | 0x20000000u;
    if (W(source) == site->first && W(source + 4) == site->second)
        patch(event, pc, site);
}

static void install_ground(void) {
    if (W(ROOM) != 118)
        return;
    install_site(PLAYER_ENTRY, 0x80032a48u, &player_site);
    u32 table = W(0x800feaa0u);
    if (!valid(table, 128))
        return;
    u32 row = table + 3 * 32, base = W(row);
    if (!valid(base, 0x17a10) || W(row + 4) != 0x01ed54e0u || W(row + 8) != 0x17a10)
        return;
    install_site(ANT_ENTRY, base + sites[0].offset, &sites[0]);
    if (W((base + sites[0].offset) | 0x20000000u) == jump(addr(update_entry)))
        installed = base;
}

static int is_ant(u32 actor) {
    u32 header = W(actor + 0x40);
    return valid(header, 16) && W(header + 4) == 0x5a6f6d62u &&
           W(header + 8) == 0x6965416eu && B(header + 12) == 't' && !B(header + 13);
}

u32 flight_hook(u32 event, u32 actor, u32 arg, u32 ra, u32 timestamp, u32 s2) {
    (void)ra;
    (void)s2;
    if (event == FRAME) {
        install_ground();
        flush();
        return addr(frame_resume);
    }
    u32 back = addr(trampolines[event]);
    if (W(ROOM) != 118 || !valid(actor, 0xa4))
        return back;
    if (event == ANT_ENTRY) {
        if (!is_ant(actor))
            return back;
    } else {
        u32 list = W(PLAYER_LIST);
        if (event != PLAYER_ENTRY || !W(PLAYER_COUNT) || !valid(list, 4) || W(list) != actor)
            return back;
    }
    u32 seq = ++sequence;
    if (head - tail == QUEUED) {
        ++dropped;
        return back;
    }
    struct Row *r = &queue[head++ & (QUEUED - 1)];
    r->word[0] = seq;
    r->word[1] = timestamp;
    r->word[2] = W(VI);
    r->word[3] = W(STAGE);
    r->word[4] = event;
    r->word[5] = actor;
    r->word[6] = ((u32)B(STICK_X) << 8) | B(STICK_X + 1);
    r->word[7] = H(actor + 0x4a);
    r->word[8] = W(BUTTONS);
    for (u32 i = 0; i < 3; ++i) {
        r->word[9 + i] = W(actor + 0xc + 4*i);
        r->word[12 + i] = W(actor + 0x1c + 4*i);
    }
    r->word[15] = arg;
    r->word[16] = W(TAG);
    r->word[17] = (118u << 8) | (event == ANT_ENTRY ? 3u : 4u);
    return back;
}

/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* Boom-y: a beginner's cat-sound page, shown at startup. Included by screen.c so it
 * shares the panel's drawing, MIDI and key bookkeeping; the stock pages are unchanged.
 * Every key plays one of eight cats from the sample bank on track 8. PLAY, REC and
 * knobs K1-K4 under the screen make and shape a loop. The screen always says what
 * to press next. HOME opens the full synth; holding HOME there comes back here.
 * Colors (B_* in screen.c) match a beige FM1 with black keys. Nothing moves except
 * loop feedback. */
enum { BOOMY_HELP_PAGES = 3, BOOMY_HOLD_MS = 800, BOOMY_PITCH_RANGE = 12,
       BOOMY_MIN_BPM = 60, BOOMY_MAX_BPM = 180 };
/* Needy, upset and soft cats, as in the web app: amber, rose and blue. */
static const uint16_t boomy_family[3] = {0xe506, 0xd30f, 0x4cd7};
static const uint8_t boomy_cat_family[SAMPLE_DRUM_PADS] = {0, 0, 0, 1, 1, 1, 2, 2};
static unsigned boomy_ready, boomy_help; /* boomy_on is declared in screen.c. */
static uint32_t boomy_long, boomy_since[2], boomy_home_since; /* since: REC, PLAY */
static unsigned boomy_home_used;
static uint8_t boomy_key_pad[27];
/* Values gathered once per frame, before the LCD bands are painted. */
static struct {
    struct groove_view view;
    int pitch;
    unsigned bars, pads, count, loop_steps;
    const char *names[SAMPLE_DRUM_PADS];
} bf;

static void boomy_init(void)
{
    /* Bottom-row keys play cats 1-8 left to right, then repeat. A top-row key
     * plays the cat on the bottom-row key just below and to its left. */
    unsigned bottom = 0;
    for (unsigned key = 0; key < 27; ++key) {
        if (bottom < 16 && white_keys[bottom] == key) ++bottom;
        boomy_key_pad[key] = (uint8_t)((bottom - 1U) % SAMPLE_DRUM_PADS);
    }
    boomy_on = 1;
    boomy_home_used = 1;
}
static void boomy_say(const char *message, uint32_t now)
{
    notice = message;
    notice_until = now + 3000U;
}
static int boomy_pitch_now(void)
{
    uint8_t values[GROOVE_TONE_PARAMS];
    /* Copy returns the parameter count, or <0 when the track has none. */
    if (groove_source_type(BOOMY_TRACK) != GROOVE_SAMPLE ||
        groove_tone_copy(BOOMY_TRACK, 0, values) <= SAMPLE_DRUM_TUNE) return 0;
    return (int)values[SAMPLE_DRUM_TUNE] - 24;
}
/* Once the last project has loaded at startup, keep it if it is a cat song;
 * otherwise reopen the saved cat song, or start a new one. Flash may be busy;
 * then this simply runs again on the next poll. */
static void boomy_setup(uint32_t now)
{
    if (boomy_ready || !groove_project_restored()) return;
    char name[13];
    groove_project_name(name);
    if (groove_source_type(BOOMY_TRACK) != GROOVE_SAMPLE || !groove_boomy_song(name)) {
        if (!release_keys()) return;
        int r = groove_project_info(BOOMY_SLOT, name);
        if (r == FM1_FLASH_BUSY) return;
        unsigned saved = !r && groove_boomy_song(name);
        if (saved) {
            r = groove_project_load_slot(BOOMY_SLOT);
            if (r == FM1_FLASH_BUSY) return;
        }
        if (!saved || r) r = groove_boomy_load();
        writing = 0;
        groove_edit_record(0, BOOMY_TRACK, 0);
        boomy_say(r ? "COULDN'T OPEN THE CATS - TRY HOME" : saved ? "WELCOME BACK! YOUR SONG IS HERE" : NULL, now);
    }
    boomy_ready = 1;
}
/* Switch between Boom-y (on) and the full synth (off). */
static void boomy_switch(unsigned on, uint32_t now)
{
    release_keys();
    blocked_keys |= previous_keys;
    boomy_on = on; boomy_ready = boomy_help = 0;
    boomy_long = 0;
    boomy_home_used = 1; /* This HOME press must not count as a hold to come back. */
    track = BOOMY_TRACK; cursor = drum = 0; step_follow = 1;
    page = music_page = OVERVIEW;
    glo_down = glo_used = rec_down = edit_down = edit_long = seq_down = arp_down = arp_long = 0;
    if (!on) {
        selected_note = groove_pad_count(track) ? groove_pad_note(track, 0) : 60;
        boomy_say("FULL SYNTH - HOLD HOME FOR THE CATS", now);
    }
    cache->shown_page = ~0U;
}
/* On the stock pages, a long HOME press with nothing else touched opens Boom-y. */
static unsigned boomy_home_hold(const struct fm1_controls *c, uint32_t now)
{
    uint32_t pressed = c->buttons & ~previous_buttons;
    if (pressed & BUTTON(HOME)) { boomy_home_since = now; boomy_home_used = 0; }
    if (!(c->buttons & BUTTON(HOME))) { boomy_home_used = 1; return 0; }
    if ((c->buttons & ~BUTTON(HOME)) || (c->keys & ~previous_keys) || encoder_active(c->encoders))
        boomy_home_used = 1;
    if (boomy_home_used || now - boomy_home_since < 1000U) return 0;
    boomy_home_used = 1;
    return 1;
}
static void boomy_frame(void)
{
    groove_get_view(BOOMY_TRACK, 0, &bf.view);
    bf.pitch = boomy_pitch_now();
    bf.loop_steps = groove_sequence_length(BOOMY_TRACK);
    bf.bars = bf.loop_steps / 16U;
    bf.count = (groove_sequence_count_in() + 3U) / 4U;
    if (bf.count > 4) bf.count = 4;
    bf.pads = 0;
    for (unsigned key = 0; key < 27; ++key)
        if (key_note[key] != 0xff) bf.pads |= 1U << boomy_key_pad[key];
    if (bf.view.playing && groove_source_type(BOOMY_TRACK) == GROOVE_SAMPLE) {
        struct groove_view cell = {0};
        groove_get_view(BOOMY_TRACK, bf.view.play_step, &cell);
        if (cell.step.velocity) bf.pads |= cell.step.drums & 0xffU;
    }
    for (unsigned pad = 0; pad < SAMPLE_DRUM_PADS; ++pad) {
        const char *name = groove_source_type(BOOMY_TRACK) == GROOVE_SAMPLE ? groove_pad_name(BOOMY_TRACK, pad) : NULL;
        bf.names[pad] = name && *name ? name : "...";
    }
}
static void boomy_center(unsigned y, const char *s, unsigned scale, uint16_t color, uint16_t background)
{
    unsigned w = (unsigned)strlen(s) * 6U * scale;
    text(w < 240 ? (240 - w) / 2 : 0, y, s, scale, color, background);
}
static void boomy_status(void)
{
    const struct groove_view *v = &bf.view;
    unsigned step = v->playing ? v->play_step : 0;
    uint32_t sig = 1U | (v->playing << 1) | (writing << 2) | (bf.count << 3) | (boomy_ready << 6) |
                   (step << 8) | (bf.loop_steps << 16);
    if (cache->header_cache == sig) return;
    uint32_t old = cache->header_cache;
    cache->header_cache = sig;
    if ((old ^ sig) & 0xffU || old == ~0U) {
        paint_fill(0, 0, 240, 27, B_PAPER);
        text(8, 4, "BOOM-Y", 3, B_INK, B_PAPER);
        uint16_t chip = writing ? B_REC : v->playing ? B_GO : B_CARD;
        char counting[] = "GET READY 4";
        counting[10] = (char)('0' + bf.count);
        const char *label = !boomy_ready ? "WAKING UP" : writing && bf.count ? counting
                            : writing ? "RECORDING" : v->playing ? "PLAYING" : "STOPPED";
        paint_fill(130, 4, 104, 20, chip);
        unsigned w = (unsigned)strlen(label) * 6U;
        text(130 + (104 - w) / 2, 11, label, 1, chip == B_CARD ? B_INK : B_PAPER, chip);
    }
    /* Where the loop is: a thin bar that fills once per pass. */
    unsigned width = v->playing && bf.loop_steps ? (step + 1U) * 224U / bf.loop_steps : 0;
    paint_fill(8, 28, 224, 3, B_CARD);
    if (width) paint_fill(8, 28, width, 3, writing ? B_REC : B_INK);
}
/* Eight black keys with the cats' numbers, and the cats' names below. A cat
 * lights up in its family color while it sounds. */
static void boomy_pads(void)
{
    if (paint_rendering && (paint_top >= 136 || paint_top + PAINT_ROWS <= 34)) return;
    for (unsigned i = 0; i < SAMPLE_DRUM_PADS; ++i) {
        unsigned lit = (bf.pads >> i) & 1U;
        uint32_t sig = signature(lit | boomy_help << 1, bf.names[i], (unsigned)strlen(bf.names[i]));
        if (cache->row_cache[i] == sig) continue;
        cache->row_cache[i] = sig;
        uint16_t color = boomy_family[boomy_cat_family[i]], face = lit ? color : B_KEY;
        uint16_t ink = lit ? B_INK : B_PAPER, back = lit ? color : B_PAPER;
        char digit[2] = {(char)('1' + i), 0};
        unsigned x = 6 + i * 29;
        paint_fill(x, 36, 25, 42, face);
        text(x + 7, 44, digit, 2, ink, face);
        paint_fill(x, 72, 25, 6, lit ? B_INK : color);
        if (boomy_help) continue; /* The help card covers the names. */
        x = i < 4 ? 6 : 122;
        unsigned y = 86 + (i % 4) * 13;
        paint_fill(x, y - 2, 112, 11, back);
        text(x + 2, y, digit, 1, lit ? B_INK : color, back);
        text(x + 14, y, bf.names[i], 1, B_INK, back);
    }
}
static const char *const boomy_help_text[BOOMY_HELP_PAGES][7] = {
    {"PLAY CATS", "EVERY KEY PLAYS A CAT.", "BOTTOM KEYS: CATS 1 TO 8, TWICE.",
     "A TOP KEY PLAYS THE CAT JUST", "BELOW AND LEFT OF IT.", "K1 PITCH: CATS SING HIGH OR LOW", "K4 VOLUME: LOUD OR SOFT"},
    {"MAKE A LOOP", "1 PRESS REC. HEAR 4 CLICKS.", "2 PLAY CATS. THEY REPEAT.",
     "3 PRESS REC AGAIN TO STOP.", "  REC AGAIN ADDS MORE CATS.", "HOLD REC: UNDO THE LAST TAKE", "HOLD PLAY: ERASE THE LOOP"},
    {"MORE", "K2 SPEED  K3 LOOP LENGTH", "SAVE: KEEP YOUR SONG FOR",
     "  NEXT TIME YOU TURN IT ON.", "HOME: THE FULL FM SYNTH.", "HOLD HOME THERE TO COME", "  BACK TO THE CATS."}};
static void boomy_middle(void)
{
    if (paint_rendering && (paint_top >= 193 || paint_top + PAINT_ROWS <= 82)) return;
    const struct groove_view *v = &bf.view;
    unsigned mode = boomy_help + 1U;
    if (cache->middle_cache != mode) {
        cache->middle_cache = mode;
        cache->hint_cache = ~0U;
        memset(cache->row_cache, 0xff, sizeof cache->row_cache);
        paint_fill(0, 82, 240, 111, boomy_help ? B_CARD : B_PAPER);
        if (boomy_help) {
            const char *const *lines = boomy_help_text[boomy_help - 1];
            char where[] = "1/3";
            where[0] = (char)('0' + boomy_help);
            text(8, 86, lines[0], 2, B_INK, B_CARD);
            text(214, 90, where, 1, B_DIM, B_CARD);
            for (unsigned i = 1; i < 7; ++i) text(8, 94 + i * 14, lines[i], 1, B_INK, B_CARD);
        }
    }
    if (boomy_help) return;
    const char *one, *two, *three;
    if (!boomy_ready) { one = "ONE MOMENT..."; two = three = ""; }
    else if (writing && bf.count) { one = "LISTEN TO THE"; two = "4 CLICKS..."; three = "THEN PLAY CATS ON THE BEAT"; }
    else if (writing) { one = "RECORDING!"; two = "PLAY SOME CATS"; three = "REC: DONE    HOLD REC: UNDO IT"; }
    else if (v->playing) { one = "PRESS REC TO"; two = "RECORD CATS"; three = "PLAY: STOP    HOLD PLAY: ERASE"; }
    else if (v->active_steps) { one = "PRESS PLAY TO"; two = "HEAR YOUR SONG"; three = "REC: ADD MORE CATS    GLO: HELP"; }
    else { one = "PRESS ANY KEY"; two = "TO HEAR A CAT!"; three = "REC: MAKE A LOOP    GLO: HELP"; }
    /* The first line alone tells the states apart. */
    uint32_t sig = signature(7, one, (unsigned)strlen(one));
    if (cache->hint_cache == sig) return;
    cache->hint_cache = sig;
    paint_fill(0, 138, 240, 54, B_PAPER);
    boomy_center(142, one, 2, B_INK, B_PAPER);
    boomy_center(160, two, 2, B_INK, B_PAPER);
    boomy_center(181, three, 1, B_DIM, B_PAPER);
}
static void boomy_footer(void)
{
    char value[12];
    value[0] = '+';
    decimal(value + (bf.pitch > 0), bf.pitch, 1);
    knob(0, "K1 PITCH", value, boomy_family[0]);
    if (bf.view.clock_mode) strcpy(value, "EXT");
    else decimal(value, bf.view.tempo, 1);
    knob(1, "K2 SPEED", value, boomy_family[1]);
    decimal(value, (int)bf.bars, 1);
    knob(2, "K3 BARS", value, boomy_family[2]);
    decimal(value, bf.view.volume, 1);
    knob(3, "K4 VOLUME", value, B_INK);
    if (paint_rendering && paint_top + PAINT_ROWS <= 229) return;
    if (notice && (int32_t)(frame_time - notice_until) >= 0) notice = NULL;
    const char *line = notice ? notice : boomy_help ? "GLO: NEXT PAGE    HOME: CLOSE HELP"
                                       : "HOME: FULL SYNTH    SAVE: KEEP SONG";
    uint32_t sig = signature(notice != NULL, line, (unsigned)strlen(line));
    if (cache->seq_cache == sig) return;
    cache->seq_cache = sig;
    uint16_t ink = notice ? B_PAPER : B_DIM, back = notice ? B_INK : B_PAPER;
    paint_fill(0, 229, 240, 11, back);
    boomy_center(231, line, 1, ink, back);
}
static void boomy_draw(void)
{
    boomy_status();
    boomy_middle(); /* First: a new mode clears the pads' cache. */
    boomy_pads();
    boomy_footer();
}
/* Panel input while Boom-y is showing. Taps act on release so a hold can mean
 * something else; nothing here can reach the stock editors. */
static int boomy_control(const struct fm1_controls *c, uint32_t now)
{
    uint32_t pressed = c->buttons & ~previous_buttons, released = previous_buttons & ~c->buttons;
    previous_buttons = c->buttons;
    previous_keys = c->keys;
    blocked_keys &= c->keys;
    if (pressed || encoder_active(c->encoders)) { if (notice != master_notice) notice = NULL; }
    if (retry_reset) {
        blocked_keys = c->keys;
        if (!post(0xff, 0, 0, 1)) return 0;
        retry_reset = 0;
        memset(key_note, 0xff, sizeof key_note); project_keys = 0;
    }
    boomy_setup(now);
    track = BOOMY_TRACK;
    struct groove_view v = {0};
    groove_get_view(BOOMY_TRACK, 0, &v);
    uint32_t start = 0;
    boomy_long &= ~pressed;
    if (pressed & BUTTON(REC)) boomy_since[0] = now;
    if (pressed & BUTTON(PLAY)) boomy_since[1] = now;
    /* Long presses: REC undoes the last take, PLAY erases the loop. */
    static const char *const held[2][2] = {{"UNDONE - HOLD REC AGAIN TO REDO", "NOTHING TO UNDO YET"},
                                           {"LOOP ERASED - HOLD REC TO UNDO", "COULDN'T ERASE - TRY AGAIN"}};
    for (unsigned i = 0; i < 2; ++i) {
        uint32_t b = i ? BUTTON(PLAY) : BUTTON(REC);
        if (!(c->buttons & b) || (boomy_long & b) || now - boomy_since[i] < BOOMY_HOLD_MS) continue;
        boomy_long |= b;
        writing = 0;
        groove_edit_record(0, BOOMY_TRACK, v.play_step);
        int r = !boomy_ready ? -1 : i ? groove_edit_clear(BOOMY_TRACK, 0, 2) : groove_edit_undo();
        boomy_say(held[i][r != 0], now);
    }
    if (boomy_ready && (released & BUTTON(REC)) && !(boomy_long & BUTTON(REC))) {
        writing ^= 1U;
        if (writing && !v.playing) start = 0xfa; /* Start from the top, after a one-bar count-in. */
    }
    if (boomy_ready && (released & BUTTON(PLAY)) && !(boomy_long & BUTTON(PLAY))) {
        if (v.playing) { start = 0xfc; writing = 0; }
        else start = 0xfa;
    }
    if (pressed & BUTTON(GLO)) boomy_help = (boomy_help + 1U) % (BOOMY_HELP_PAGES + 1U);
    if (pressed & BUTTON(HOME)) {
        if (boomy_help) boomy_help = 0;
        else { boomy_switch(0, now); return 1; }
    }
    if ((pressed & BUTTON(SAVE)) && boomy_ready) {
        boomy_say(groove_project_save_slot(BOOMY_SLOT) ? "COULDN'T SAVE - PRESS SAVE AGAIN"
                                                       : "SAVED! IT'LL BE HERE NEXT TIME", now);
    }
    if (boomy_ready && groove_source_type(BOOMY_TRACK) == GROOVE_SAMPLE) {
        int turn = c->encoders[2];
        if (turn) {
            int pitch = boomy_pitch_now(), next = clamp(pitch + turn, -BOOMY_PITCH_RANGE, BOOMY_PITCH_RANGE);
            for (unsigned pad = 0; pad < SAMPLE_DRUM_PADS && next != pitch; ++pad)
                groove_tone_edit(BOOMY_TRACK, pad, SAMPLE_DRUM_TUNE, next - pitch);
        }
        if (c->encoders[3]) {
            if (groove_clock_mode() == GROOVE_CLOCK_MIDI) {
                boomy_say("SPEED FOLLOWS MIDI CLOCK", now);
            } else {
                int bpm = v.tempo, next = clamp(bpm + c->encoders[3], BOOMY_MIN_BPM, BOOMY_MAX_BPM);
                if (next != bpm) groove_tempo_edit(next - bpm);
            }
        }
        if (c->encoders[4]) {
            static const uint8_t lengths[3] = {16, 32, 64};
            unsigned at = groove_sequence_length(BOOMY_TRACK) <= 16 ? 0 : groove_sequence_length(BOOMY_TRACK) <= 32 ? 1 : 2;
            at = (unsigned)clamp((int)at + (c->encoders[4] > 0 ? 1 : -1), 0, 2);
            groove_sequence_length_set(BOOMY_TRACK, lengths[at]);
        }
        if (c->encoders[5]) groove_control_edit(BOOMY_TRACK, 0, c->encoders[5], 0);
    }
    groove_edit_record(writing, BOOMY_TRACK, v.play_step);
    if (start && !post((uint8_t)start, 0, 0, 1)) return 0;
    uint32_t keys = boomy_ready ? c->keys & ~blocked_keys : 0;
    unsigned channel = groove_midi_input_channel(BOOMY_TRACK);
    for (unsigned key = 0; key < 27; ++key) {
        unsigned note = groove_pad_note(BOOMY_TRACK, boomy_key_pad[key]);
        if (key_note[key] != 0xff && (!(keys & (1U << key)) || key_track[key] != BOOMY_TRACK)) {
            if (!post((uint8_t)(0x80 + groove_midi_input_channel(key_track[key])), key_note[key], 0, 3)) return 0;
            key_note[key] = 0xff;
        }
        if ((keys & (1U << key)) && key_note[key] == 0xff && note < 128) {
            if (!post((uint8_t)(0x90 + channel), (uint8_t)note, 100, 3)) return 0;
            key_note[key] = (uint8_t)note;
            key_track[key] = BOOMY_TRACK;
        }
    }
    return 1;
}

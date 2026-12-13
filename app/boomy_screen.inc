/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* Boom-y: a beginner's cat-sound page, shown at startup. Included by screen.c so it
 * shares the panel's drawing, MIDI and key bookkeeping; the stock pages are unchanged.
 * Every key plays one of eight cats from the sample bank on track 8. PLAY, REC and
 * knobs K1-K4 under the screen make and shape a loop. The screen always says what
 * to press next. HOME opens the full synth; holding HOME there comes back here.
 * Colors match a beige FM1 with black keys. Nothing moves except loop feedback. */
enum {
    B_PAPER = 0xeef8, /* #e8dcc4, the case */
    B_CARD = 0xde56,  /* #d9cbb0 */
    B_INK = 0x2924,   /* #2b2622 */
    B_KEY = 0x18e3,   /* #1e1c1a, the keys */
    B_DIM = 0x8bee,   /* #8a7f70 */
    B_REC = 0xca25,   /* #c8452e */
    B_GO = 0x4c69     /* #4f8f4a */
};
enum { BOOMY_HELP_PAGES = 4, BOOMY_HOLD_MS = 800, BOOMY_PITCH_RANGE = 12,
       BOOMY_MIN_BPM = 60, BOOMY_MAX_BPM = 180 };
/* Needy, upset and soft cats, as in the web app: amber, rose and blue. */
static const uint16_t boomy_family[3] = {0xe506, 0xd30f, 0x4cd7};
static const uint8_t boomy_cat_family[SAMPLE_DRUM_PADS] = {0, 0, 0, 1, 1, 1, 2, 2};
static unsigned boomy_ready, boomy_help; /* boomy_on is declared in screen.c. */
static uint32_t boomy_down, boomy_long, boomy_since[14], boomy_home_since;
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
    for (unsigned i = 0; i < 16; ++i) boomy_key_pad[white_keys[i]] = (uint8_t)(i % SAMPLE_DRUM_PADS);
    for (unsigned key = 1; key < 27; ++key) {
        unsigned natural = 0;
        for (unsigned i = 0; i < 16; ++i) natural |= white_keys[i] == key;
        if (!natural) boomy_key_pad[key] = boomy_key_pad[key - 1];
    }
    boomy_on = 1;
    boomy_ready = boomy_help = 0;
    boomy_down = boomy_long = 0;
    boomy_home_since = 0;
    boomy_home_used = 1;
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
        notice = r ? "COULDN'T OPEN THE CATS - TRY HOME" : saved ? "WELCOME BACK! YOUR SONG IS HERE" : NULL;
        notice_until = now + 3000U;
    }
    boomy_ready = 1;
}
static void boomy_enter(uint32_t now)
{
    (void)now;
    release_keys();
    blocked_keys |= previous_keys;
    boomy_on = 1; boomy_ready = boomy_help = 0;
    boomy_down = boomy_long = 0;
    track = BOOMY_TRACK; cursor = 0; step_follow = 1;
    page = music_page = OVERVIEW;
    glo_down = glo_used = rec_down = edit_down = edit_long = seq_down = arp_down = arp_long = 0;
    cache->shown_page = ~0U;
}
static void boomy_leave(uint32_t now)
{
    release_keys();
    blocked_keys |= previous_keys;
    boomy_on = boomy_help = 0;
    boomy_home_used = 1; /* This HOME press must not count as a hold to come back. */
    track = BOOMY_TRACK; selected_note = groove_pad_count(track) ? groove_pad_note(track, 0) : 60;
    drum = 0; page = music_page = OVERVIEW;
    notice = "FULL SYNTH - HOLD HOME FOR THE CATS";
    notice_until = now + 4000U;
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
static void boomy_keys(void)
{
    if (paint_rendering && (paint_top >= 80 || paint_top + PAINT_ROWS <= 34)) return;
    for (unsigned i = 0; i < SAMPLE_DRUM_PADS; ++i) {
        unsigned lit = (bf.pads >> i) & 1U;
        if (cache->tile_cache[i] == lit) continue;
        cache->tile_cache[i] = lit;
        unsigned x = 6 + i * 29;
        uint16_t color = boomy_family[boomy_cat_family[i]], face = lit ? color : B_KEY;
        paint_fill(x, 36, 25, 42, face);
        char digit[2] = {(char)('1' + i), 0};
        text(x + 7, 44, digit, 2, lit ? B_INK : B_PAPER, face);
        paint_fill(x, 72, 25, 6, lit ? B_INK : color);
    }
}
static void boomy_names(void)
{
    if (paint_rendering && (paint_top >= 136 || paint_top + PAINT_ROWS <= 84)) return;
    for (unsigned i = 0; i < SAMPLE_DRUM_PADS; ++i) {
        unsigned lit = (bf.pads >> i) & 1U;
        uint32_t sig = signature(lit, bf.names[i], (unsigned)strlen(bf.names[i]));
        if (cache->row_cache[i] == sig) continue;
        cache->row_cache[i] = sig;
        unsigned x = i < 4 ? 6 : 122, y = 86 + (i % 4) * 13;
        uint16_t color = boomy_family[boomy_cat_family[i]], back = lit ? color : B_PAPER;
        paint_fill(x, y - 2, 112, 11, back);
        char digit[2] = {(char)('1' + i), 0};
        text(x + 2, y, digit, 1, lit ? B_INK : color, back);
        text(x + 14, y, bf.names[i], 1, B_INK, back);
    }
}
static const char *const boomy_help_text[BOOMY_HELP_PAGES][8] = {
    {"PLAY CATS", "EVERY KEY IS A CAT!", "THE BOTTOM KEYS PLAY CATS 1 TO 8,",
     "LIKE THE PICTURE ABOVE, THEN REPEAT.", "EACH TOP KEY PLAYS THE CAT ON THE",
     "BOTTOM KEY JUST LEFT OF IT.", "THE MASTER KNOB MAKES IT ALL", "LOUDER OR SOFTER."},
    {"MAKE A LOOP", "1 PRESS REC. LISTEN TO 4 CLICKS.", "2 PLAY CATS. THEY REPEAT EACH",
     "  TIME THE LOOP COMES AROUND.", "3 PRESS REC AGAIN TO STOP.",
     "  RECORD AGAIN TO ADD MORE CATS.", "HOLD REC: UNDO THE LAST TAKE", "HOLD PLAY: ERASE THE WHOLE LOOP"},
    {"KNOBS K1-K4", "TURN THE KNOBS UNDER THE SCREEN:", "K1 PITCH  CATS SING HIGHER OR",
     "          LOWER (AND SHORTER)", "K2 SPEED  HOW FAST THE LOOP GOES",
     "K3 BARS   LOOP IS 1, 2 OR 4 BARS", "K4 VOLUME HOW LOUD THE CATS ARE", ""},
    {"SAVE AND MORE", "SAVE: KEEP YOUR SONG. IT COMES", "BACK WHEN YOU TURN THE SYNTH ON.",
     "HOME: THE FULL FM SYNTH, WITH", "ALL ITS SOUNDS AND TOOLS.",
     "HOLD HOME THERE TO COME BACK", "TO THE CATS.", ""}};
static void boomy_middle(void)
{
    if (paint_rendering && (paint_top >= 193 || paint_top + PAINT_ROWS <= 82)) return;
    const struct groove_view *v = &bf.view;
    unsigned mode = boomy_help ? 100U + boomy_help : 1U;
    if (cache->middle_cache != mode) {
        cache->middle_cache = mode;
        cache->hint_cache = ~0U;
        memset(cache->row_cache, 0xff, sizeof cache->row_cache);
        paint_fill(0, 82, 240, 111, boomy_help ? B_CARD : B_PAPER);
        if (boomy_help) {
            const char *const *lines = boomy_help_text[boomy_help - 1];
            char where[] = "1/4";
            where[0] = (char)('0' + boomy_help);
            text(8, 86, lines[0], 2, B_INK, B_CARD);
            text(214, 90, where, 1, B_DIM, B_CARD);
            for (unsigned i = 1; i < 8; ++i) text(8, 91 + i * 13, lines[i], 1, B_INK, B_CARD);
        }
    }
    if (boomy_help) return;
    boomy_names();
    const char *one, *two, *three;
    if (!boomy_ready) { one = "ONE MOMENT..."; two = ""; three = ""; }
    else if (writing && bf.count) { one = "LISTEN TO THE"; two = "4 CLICKS..."; three = "THEN PLAY CATS ON THE BEAT"; }
    else if (writing) { one = "RECORDING!"; two = "PLAY SOME CATS"; three = "REC: DONE    HOLD REC: UNDO IT"; }
    else if (v->playing) { one = "PRESS REC TO"; two = "RECORD CATS"; three = "PLAY: STOP    HOLD PLAY: ERASE"; }
    else if (v->active_steps) { one = "PRESS PLAY TO"; two = "HEAR YOUR SONG"; three = "REC: ADD MORE CATS    GLO: HELP"; }
    else { one = "PRESS ANY KEY"; two = "TO HEAR A CAT!"; three = "REC: MAKE A LOOP    GLO: HELP"; }
    uint32_t sig = signature(signature(signature(7, one, (unsigned)strlen(one)), two, (unsigned)strlen(two)),
                             three, (unsigned)strlen(three));
    if (cache->hint_cache == sig) return;
    cache->hint_cache = sig;
    paint_fill(0, 138, 240, 54, B_PAPER);
    boomy_center(142, one, 2, B_INK, B_PAPER);
    boomy_center(160, two, 2, B_INK, B_PAPER);
    boomy_center(181, three, 1, B_DIM, B_PAPER);
}
static void boomy_knob(unsigned col, const char *label, const char *value, uint16_t color)
{
#ifdef FM1_HOST_TEST
    if (col < 4) {
        memset(web_knobs[col], 0, sizeof web_knobs[col]);
        memcpy(web_knobs[col][0], label, strlen(label) < 15 ? strlen(label) : 15);
        memcpy(web_knobs[col][1], value, strlen(value) < 15 ? strlen(value) : 15);
    }
#endif
    if (paint_rendering && (paint_top >= 227 || paint_top + PAINT_ROWS <= 195)) return;
    uint32_t sig = signature(signature(color, label, (unsigned)strlen(label)), value, (unsigned)strlen(value));
    if (cache->foot_cache[col] == sig) return;
    cache->foot_cache[col] = sig;
    unsigned x = 6 + 59 * col;
    paint_fill(x, 195, 54, 32, B_PAPER);
    paint_fill(x, 195, 54, 3, color);
    text(x, 201, label, 1, B_INK, B_PAPER);
    text(x, 213, value, strlen(value) <= 4 ? 2 : 1, B_INK, B_PAPER);
}
static void boomy_footer(void)
{
    char value[12];
    if (bf.pitch > 0) { value[0] = '+'; decimal(value + 1, bf.pitch, 1); }
    else decimal(value, bf.pitch, 1);
    boomy_knob(0, "K1 PITCH", value, boomy_family[0]);
    if (bf.view.clock_mode) strcpy(value, "EXT");
    else decimal(value, bf.view.tempo, 1);
    boomy_knob(1, "K2 SPEED", value, boomy_family[1]);
    decimal(value, (int)bf.bars, 1);
    boomy_knob(2, "K3 BARS", value, boomy_family[2]);
    decimal(value, bf.view.volume, 1);
    boomy_knob(3, "K4 VOLUME", value, B_INK);
    if (paint_rendering && paint_top + PAINT_ROWS <= 229) return;
    if (notice && (int32_t)(frame_time - notice_until) >= 0) notice = NULL;
    const char *line = notice ? notice : boomy_help ? "GLO: NEXT PAGE    HOME: CLOSE HELP"
                                       : "HOME: FULL SYNTH    SAVE: KEEP SONG";
    uint32_t sig = signature(notice != NULL, line, (unsigned)strlen(line));
    if (cache->seq_cache == sig) return;
    cache->seq_cache = sig;
    paint_fill(0, 229, 240, 11, notice ? B_INK : B_PAPER);
    boomy_center(231, line, 1, notice ? B_PAPER : B_DIM, notice ? B_INK : B_PAPER);
}
static void boomy_draw(void)
{
    boomy_status();
    boomy_keys();
    boomy_middle();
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
    for (unsigned b = 0; b < 14; ++b)
        if (pressed & BUTTON(b)) { boomy_down |= BUTTON(b); boomy_long &= ~BUTTON(b); boomy_since[b] = now; }
    boomy_down &= c->buttons | released;
    /* Long presses: REC undoes the last take, PLAY erases the loop. */
    if ((c->buttons & BUTTON(REC)) && !(boomy_long & BUTTON(REC)) && now - boomy_since[REC] >= BOOMY_HOLD_MS) {
        boomy_long |= BUTTON(REC);
        writing = 0;
        groove_edit_record(0, BOOMY_TRACK, v.play_step);
        int r = boomy_ready ? groove_edit_undo() : -1;
        notice = r ? "NOTHING TO UNDO YET" : "UNDONE - HOLD REC AGAIN TO REDO";
        notice_until = now + 3000U;
    }
    if ((c->buttons & BUTTON(PLAY)) && !(boomy_long & BUTTON(PLAY)) && now - boomy_since[PLAY] >= BOOMY_HOLD_MS) {
        boomy_long |= BUTTON(PLAY);
        writing = 0;
        groove_edit_record(0, BOOMY_TRACK, v.play_step);
        int r = boomy_ready ? groove_edit_clear(BOOMY_TRACK, 0, 2) : -1;
        notice = r ? "COULDN'T ERASE - TRY AGAIN" : "LOOP ERASED - HOLD REC TO UNDO";
        notice_until = now + 3000U;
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
        else { boomy_leave(now); return 1; }
    }
    if ((pressed & BUTTON(SAVE)) && boomy_ready) {
        int r = groove_project_save_slot(BOOMY_SLOT);
        notice = r ? "COULDN'T SAVE - PRESS SAVE AGAIN" : "SAVED! IT'LL BE HERE NEXT TIME";
        notice_until = now + 3000U;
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
                notice = "SPEED FOLLOWS MIDI CLOCK"; notice_until = now + 2000U;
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

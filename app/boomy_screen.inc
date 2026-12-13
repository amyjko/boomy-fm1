/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* Boom-y: a beginner's cat-sound page, shown at startup. Included by screen.c so it
 * shares the panel's drawing, MIDI and key bookkeeping; the stock pages are unchanged.
 * The bottom row's left eight keys play the eight cats from the sample bank, its
 * right eight play them as kittens (an octave up), and the top row's first eight
 * play them as big cats (an octave down); the last three top keys are silent and
 * dark. Each layer is its own sampler track (BOOMY_LAYERS), so loops keep pitch. PLAY, REC and
 * knobs K1-K4 under the screen make and shape a loop. The screen always says what
 * to press next. HOME opens the full synth's home page; HOME there comes back
 * here, so HOME, HOME always returns to the cats from anywhere.
 * It looks like the Boom-y web app: paper, ink, a crayon per cat and outlined boxes
 * (B_* and boomy_cat_color in screen.c). Text is sentence case; button names stay in
 * capitals, as printed on the panel. All text is drawn twice the font's size, to be
 * easy to read, so every line is short (19 letters at most). Nothing moves except
 * loop feedback. */
enum { BOOMY_HELP_PAGES = 5, BOOMY_HOLD_MS = 800, BOOMY_PITCH_RANGE = 12,
       BOOMY_MIN_BPM = 60, BOOMY_MAX_BPM = 180 };
static unsigned boomy_ready, boomy_help, boomy_last; /* boomy_on is declared in screen.c. */
static uint32_t boomy_long, boomy_since[2], boomy_home_since; /* since: REC, PLAY */
static unsigned boomy_home_used;
/* Per key: pad | layer << 3, or 0xff for a silent key. */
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
    /* Bottom row: cats 1-8, then kittens 1-8. Top row: big cats 1-8, then silent. */
    unsigned bottom = 0, top = 0;
    boomy_key_lit = 0;
    for (unsigned key = 0; key < 27; ++key) {
        unsigned b = bottom < 16 && white_keys[bottom] == key;
        unsigned n = b ? bottom++ : top++;
        unsigned layer = b ? n / SAMPLE_DRUM_PADS : n < SAMPLE_DRUM_PADS ? 2U : 3U;
        boomy_key_pad[key] = layer < BOOMY_LAYERS ? (uint8_t)(n % SAMPLE_DRUM_PADS | layer << 3) : 0xff;
        if (layer < BOOMY_LAYERS) boomy_key_lit |= 1U << key;
    }
    boomy_on = 1;
    boomy_home_used = 1;
}
static void boomy_say(const char *message, uint32_t now)
{
    notice = message;
    notice_until = now + 3000U;
}
/* The current project is a cat song with all three cat layers. */
static unsigned boomy_is_song(void)
{
    char name[13];
    groove_project_name(name);
    for (unsigned layer = 0; layer < BOOMY_LAYERS; ++layer)
        if (groove_source_type(BOOMY_TRACK - layer) != GROOVE_SAMPLE) return 0;
    return groove_boomy_song(name);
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
    if (!boomy_is_song()) {
        char name[13];
        if (!release_keys()) return;
        int r = groove_project_info(BOOMY_SLOT, name);
        if (r == FM1_FLASH_BUSY) return;
        unsigned saved = !r && groove_boomy_song(name);
        if (saved) {
            r = groove_project_load_slot(BOOMY_SLOT);
            if (r == FM1_FLASH_BUSY) return;
        }
        /* A cat song saved before kittens and big cats is started fresh. */
        if (!saved || r || !boomy_is_song()) r = groove_boomy_load(), saved = 0;
        writing = 0;
        groove_edit_record(0, BOOMY_TRACK, 0);
        boomy_say(r ? "Couldn't open the|cats. Try HOME." : saved ? "Welcome back!|Your song is here." : NULL, now);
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
        notice = "FULL SYNTH - HOME: BACK TO CATS"; notice_until = now + 6000U;
    }
    cache->shown_page = ~0U;
}
/* On the full synth's home page, a HOME tap with nothing else touched comes
 * back to Boom-y. Holding HOME there for a second opens the preset browser,
 * which a tap opened in the stock firmware. Elsewhere HOME works as stock. */
static unsigned boomy_home_back(const struct fm1_controls *c, uint32_t now)
{
    uint32_t pressed = c->buttons & ~previous_buttons;
    if (pressed & BUTTON(HOME)) {
        boomy_home_since = now;
        boomy_home_used = page != OVERVIEW || (c->buttons & ~BUTTON(HOME));
    }
    if (boomy_home_used) return 0;
    if (!(c->buttons & BUTTON(HOME))) { boomy_home_used = 1; return 1; }
    if ((c->buttons & ~BUTTON(HOME)) || (c->keys & ~previous_keys) || encoder_active(c->encoders) ||
        page != OVERVIEW)
        boomy_home_used = 1;
    else if (now - boomy_home_since >= 1000U) {
        boomy_home_used = 1;
        preset_refresh(); project_result = 0; page = PRESET_BROWSER;
    }
    return 0;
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
        if (key_note[key] != 0xff && boomy_key_pad[key] != 0xff) bf.pads |= 1U << (boomy_key_pad[key] & 7U);
    for (unsigned layer = 0; bf.view.playing && layer < BOOMY_LAYERS; ++layer) {
        struct groove_view cell = {0};
        if (groove_source_type(BOOMY_TRACK - layer) != GROOVE_SAMPLE) continue;
        groove_get_view(BOOMY_TRACK - layer, bf.view.play_step % groove_sequence_length(BOOMY_TRACK - layer), &cell);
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
/* Lines separated by '|', each centered, twice the font's size, 20 pixels apart. */
static void boomy_lines(unsigned y, const char *lines, uint16_t back)
{
    char line[20];
    while (*lines) {
        unsigned n = 0;
        while (*lines && *lines != '|' && n < sizeof line - 1) line[n++] = *lines++;
        line[n] = 0;
        if (*lines == '|') ++lines;
        boomy_center(y, line, 2, B_INK, back);
        y += 20;
    }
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
        boomy_title(6, 5, 2);
        uint16_t chip = !boomy_ready || (writing && bf.count) ? B_SHELF
                      : writing ? B_REC : v->playing ? B_GO : B_WHITE;
        char counting[] = "Get ready 4";
        counting[10] = (char)('0' + bf.count);
        const char *label = !boomy_ready ? "Waking up" : writing && bf.count ? counting
                            : writing ? "Recording" : v->playing ? "Playing" : "Stopped";
        boomy_box(84, 1, 152, 24, chip);
        unsigned w = (unsigned)strlen(label) * 12U;
        text(84 + (152 - w) / 2, 6, label, 2, B_INK, chip);
    }
    /* Where the loop is: a thin bar that fills once per pass. */
    unsigned width = v->playing && bf.loop_steps ? (step + 1U) * 228U / bf.loop_steps : 0;
    paint_fill(6, 28, 228, 3, PANEL);
    if (width) paint_fill(6, 28, width, 3, writing ? B_REC : B_INK);
}
/* Eight crayon keys with the cats' numbers. A cat's key turns ink while it sounds. */
static void boomy_pads(void)
{
    if (paint_rendering && (paint_top >= 76 || paint_top + PAINT_ROWS <= 34)) return;
    for (unsigned i = 0; i < SAMPLE_DRUM_PADS; ++i) {
        unsigned lit = (bf.pads >> i) & 1U;
        if (cache->row_cache[i] == lit) continue;
        cache->row_cache[i] = lit;
        uint16_t color = boomy_cat_color[i], face = lit ? B_INK : color;
        char digit[2] = {(char)('1' + i), 0};
        unsigned x = 6 + i * 29;
        boomy_box(x, 35, 25, 40, face);
        text(x + 7, 48, digit, 2, lit ? color : B_INK, face);
    }
}
static const char *const boomy_help_text[BOOMY_HELP_PAGES] = {
    "Play cats|Bottom left: cats|Bottom right:|kittens (high)|Top: big cats",
    "Make a loop|Press REC, then|wait for 4 clicks.|Play cats. Press|REC again to stop.",
    "Oops?|Hold REC:|undo the last take.|Hold PLAY:|erase the loop.",
    "Knobs|Pitch: high/low|Speed: fast/slow|Bars: loop size|Vol: loud/soft",
    "Save and more|SAVE: keep song.|HOME: full synth.|HOME again:|back to cats."};
static void boomy_middle(void)
{
    if (paint_rendering && (paint_top >= 193 || paint_top + PAINT_ROWS <= 78)) return;
    const struct groove_view *v = &bf.view;
    if (notice && (int32_t)(frame_time - notice_until) >= 0) notice = NULL;
    const char *lines;
    if (boomy_help) lines = strchr(boomy_help_text[boomy_help - 1], '|') + 1;
    else if (notice) lines = notice;
    else if (!boomy_ready) lines = "One moment...";
    else if (writing && bf.count) lines = "Listen to|the 4 clicks,|then play cats|on the beat.";
    else if (writing) lines = "Recording!|Play some cats.|REC: stop|Hold REC: undo";
    else if (v->playing) lines = "Press REC to|add cats.|PLAY: stop|Hold PLAY: erase";
    else if (v->active_steps) lines = "Press PLAY to|hear your song.|REC: add cats|GLO: help";
    else lines = "Press any key|to hear a cat!|REC: make a loop|GLO: help";
    uint32_t sig = signature(boomy_help * 16U + boomy_last, lines, (unsigned)strlen(lines));
    if (cache->middle_cache == sig) return;
    cache->middle_cache = sig;
    if (boomy_help) {
        const char *title = boomy_help_text[boomy_help - 1];
        char heading[16] = {0};
        memcpy(heading, title, (size_t)(strchr(title, '|') - title));
        char where[] = "1/5";
        where[0] = (char)('0' + boomy_help);
        paint_fill(0, 78, 240, 115, B_PAPER);
        boomy_box(2, 78, 236, 115, B_WHITE);
        text(12, 86, heading, 2, B_INK, B_WHITE);
        text(190, 86, where, 2, B_DIM, B_WHITE);
        boomy_lines(110, lines, B_WHITE);
        return;
    }
    paint_fill(0, 78, 240, 115, B_PAPER);
    /* The cat you played last, by name, in its crayon. */
    if (boomy_last) {
        static const char *const layers[BOOMY_LAYERS] = {"", "Kitten ", "Big "};
        unsigned pad = (boomy_last - 1U) & 7U;
        char name[24];
        strcpy(name, layers[(boomy_last - 1U) >> 3]);
        strncat(name, bf.names[pad], 15);
        unsigned w = 22U + (unsigned)strlen(name) * 12U, x = w < 240 ? (240 - w) / 2 : 0;
        boomy_box(x, 81, 16, 16, boomy_cat_color[pad]);
        text(x + 22, 82, name, 2, B_INK, B_PAPER);
    }
    boomy_lines(108, lines, B_PAPER);
}
static void boomy_footer(void)
{
    if (boomy_help) {
        if (paint_rendering && paint_top + PAINT_ROWS <= 195) return;
        if (cache->seq_cache == 1U) return;
        cache->seq_cache = 1U;
        memset(cache->foot_cache, 0xff, sizeof cache->foot_cache);
        paint_fill(0, 195, 240, 45, B_PAPER);
        boomy_lines(198, "GLO: next page|HOME: close help", B_PAPER);
        return;
    }
    if (cache->seq_cache == 1U) { cache->seq_cache = 0; paint_fill(0, 195, 240, 45, B_PAPER); }
    char value[12];
    value[0] = '+';
    decimal(value + (bf.pitch > 0), bf.pitch, 1);
    knob(0, "Pitch", value, boomy_cat_color[0]);
    if (bf.view.clock_mode) strcpy(value, "Ext");
    else decimal(value, bf.view.tempo, 1);
    knob(1, "Speed", value, boomy_cat_color[3]);
    decimal(value, (int)bf.bars, 1);
    knob(2, "Bars", value, boomy_cat_color[6]);
    decimal(value, bf.view.volume, 1);
    knob(3, "Vol", value, B_INK);
}
static void boomy_draw(void)
{
    boomy_status();
    boomy_pads();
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
    boomy_long &= ~pressed;
    if (pressed & BUTTON(REC)) boomy_since[0] = now;
    if (pressed & BUTTON(PLAY)) boomy_since[1] = now;
    /* Long presses: REC undoes the last take, PLAY erases the loop. */
    static const char *const held[2][2] = {{"Undone!|Hold REC again|to redo.", "Nothing to|undo yet."},
                                           {"Loop erased!|Hold REC|to undo.", "Couldn't erase.|Try again."}};
    for (unsigned i = 0; i < 2; ++i) {
        uint32_t b = i ? BUTTON(PLAY) : BUTTON(REC);
        if (!(c->buttons & b) || (boomy_long & b) || now - boomy_since[i] < BOOMY_HOLD_MS) continue;
        boomy_long |= b;
        writing = 0;
        groove_edit_record(0, BOOMY_TRACK, v.play_step);
        int r = !boomy_ready ? -1 : i ? 0 : groove_edit_undo();
        /* Erase clears all three cat layers under one undo snapshot (each
         * groove_edit_clear would take its own, so undo would restore only one). */
        if (boomy_ready && i) {
            struct groove_step empty[64];
            memset(empty, 0, sizeof empty);
            groove_edit_checkpoint(0x90000U + BOOMY_TRACK * 64U);
            for (unsigned layer = 0; layer < BOOMY_LAYERS; ++layer)
                groove_sequence_replace(BOOMY_TRACK - layer, 0, empty, 64);
        }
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
        boomy_say(groove_project_save_slot(BOOMY_SLOT) ? "Couldn't save.|Press SAVE again."
                                                       : "Saved! It'll be|here next time.", now);
    }
    if (boomy_ready && groove_source_type(BOOMY_TRACK) == GROOVE_SAMPLE) {
        int turn = c->encoders[2];
        if (turn) {
            int pitch = boomy_pitch_now(), next = clamp(pitch + turn, -BOOMY_PITCH_RANGE, BOOMY_PITCH_RANGE);
            for (unsigned n = 0; n < SAMPLE_DRUM_PADS * BOOMY_LAYERS && next != pitch; ++n)
                groove_tone_edit(BOOMY_TRACK - n / SAMPLE_DRUM_PADS, n % SAMPLE_DRUM_PADS, SAMPLE_DRUM_TUNE, next - pitch);
        }
        if (c->encoders[3]) {
            if (groove_clock_mode() == GROOVE_CLOCK_MIDI) {
                boomy_say("Speed follows|MIDI clock.", now);
            } else {
                int bpm = v.tempo, next = clamp(bpm + c->encoders[3], BOOMY_MIN_BPM, BOOMY_MAX_BPM);
                if (next != bpm) groove_tempo_edit(next - bpm);
            }
        }
        if (c->encoders[4]) {
            static const uint8_t lengths[3] = {16, 32, 64};
            unsigned at = groove_sequence_length(BOOMY_TRACK) <= 16 ? 0 : groove_sequence_length(BOOMY_TRACK) <= 32 ? 1 : 2;
            at = (unsigned)clamp((int)at + (c->encoders[4] > 0 ? 1 : -1), 0, 2);
            for (unsigned layer = 0; layer < BOOMY_LAYERS; ++layer)
                groove_sequence_length_set(BOOMY_TRACK - layer, lengths[at]);
        }
        for (unsigned layer = 0; c->encoders[5] && layer < BOOMY_LAYERS; ++layer)
            groove_control_edit(BOOMY_TRACK - layer, 0, c->encoders[5], 0);
    }
    groove_edit_record(writing, BOOMY_TRACK, v.play_step);
    if (start && !post((uint8_t)start, 0, 0, 1)) return 0;
    uint32_t keys = boomy_ready ? c->keys & ~blocked_keys : 0;
    for (unsigned key = 0; key < 27; ++key) {
        unsigned pad = boomy_key_pad[key], cat = BOOMY_TRACK - (pad >> 3 & 3U);
        unsigned note = pad == 0xff ? 255 : groove_pad_note(cat, pad & 7U);
        if (key_note[key] != 0xff && (!(keys & (1U << key)) || key_track[key] != cat)) {
            if (!post((uint8_t)(0x80 + groove_midi_input_channel(key_track[key])), key_note[key], 0, 3)) return 0;
            key_note[key] = 0xff;
        }
        if ((keys & (1U << key)) && key_note[key] == 0xff && note < 128) {
            if (!post((uint8_t)(0x90 + groove_midi_input_channel(cat)), (uint8_t)note, 100, 3)) return 0;
            boomy_last = pad + 1U;
            key_note[key] = (uint8_t)note;
            key_track[key] = (uint8_t)cat;
        }
    }
    return 1;
}

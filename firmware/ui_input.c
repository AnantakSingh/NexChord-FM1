/* NexChord FM1: keys, buttons, encoders and lights.
 *
 *   white keys 1-7   the seven chords of the key        black keys above them   change the chord's colour
 *   white keys 8-16  strings tuned to the chord         black keys above them   drums
 *
 * Holding FX, SEL, SEQ, REC or SAVE turns the white keys into that button's menu, shown on the screen.
 * SPDX-License-Identifier: MIT */

static const uint8_t PADS[6] = {0, 1, 3, 4, 2, 5};             /* kick snare hat open clap tom */
static const uint16_t PUNCH[10] = {1, 2, 3, 4, P_DIVE, P_RISE, P_CRUSH, P_ECHO, P_WASH, P_TAPE};
static const char *const MENU_FX[10] = {"Stutter 1/4", "Stutter 1/8", "Stutter 1/16", "Stutter 1/32", "Sink", "Rise", "Crush", "Echo", "Wash", "Tape stop"};
static const char *const MENU_SEL[8] = {"Sounds", "Chords", "Groove", "Beat", "Melody", "Space", "Twist it", "Empty song"};
static const char *const MENU_SEQ[8] = {"Verse", "Chorus", "Break", "Intro", "Whole song", "Copy part", "Paste part", "Empty part"};
static const char *const MENU_REC[4] = {"Clear chords", "Clear melody", "Clear beat", "Clear all"};
static uint8_t menu_n(void) { return menu == B_FX ? 10 : menu == B_SEL || menu == B_SEQ ? 8 : menu == B_REC ? 4 : menu == B_SAVE ? 16 : 0; }

static void song_order(int on) { song_mode = (uint8_t)on; eng_song_mode = song_mode; popup(on ? "Whole song" : "One part", on ? "Intro to last chorus" : "Loops until you change it"); re_strip = 1; }
static void menu_key(uint32_t w, int down)
{
    static const uint8_t RW[6] = {R_SOUND, R_CHORDS, R_GROOVE, R_BEAT, R_HOOK, R_SPACE};
    section_t *s = &S.s[est.playing ? est.si & 3u : S.sec & 3u];
    uint32_t i, k;
    menu_used = 1; re_scene = 1;
    if (menu == B_FX) {
        if (w < 10u) { uint32_t b = PUNCH[w]; if (b < 8u) punch_bits = (punch_bits & ~7u) | (down ? b : 0u); else if (down) punch_bits |= b; else punch_bits &= ~b; cmd(C_PUNCH, 0, 0, 0, (int32_t)punch_bits); }
        return;
    }
    if (!down) return;
    if (menu == B_SEL) {
        if (w < 6u) { do_roll(RW[w]); popup("New", MENU_SEL[w]); }
        else if (w == 6u) { uint32_t did; char t[28]; remember(); S.sec = est.playing ? est.si & 3u : S.sec; did = twist(&S); give_song(1); put(t, did & R_CHORDS ? "chord " : ""); if (did & R_BEAT) cat(t, "beat "); if (did & R_HOOK) cat(t, "melody "); if (did & R_SOUND) cat(t, "sound "); if (did & R_GROOVE) cat(t, "groove"); popup("Twisted", t); }
        else if (w == 7u) { wipe(); popup("Empty song", "Play, or press REC"); }
    } else if (menu == B_SEQ) {
        if (w < 4u) { if (song_mode) song_order(0); ask_section(w, 1); cursor = 0; popup(SECN[w], est.playing ? "From the next bar" : ""); re_strip = 1; }
        else if (w == 4u) song_order(!song_mode);
        else if (w == 5u) { clip = *s; clip_sec = (uint8_t)(s - S.s); popup("Copied", SECN[clip_sec]); }
        else if (w == 6u) { if (clip_sec == 255) popup("Nothing copied", ""); else { remember(); *s = clip; touch_song(CH_SEC); re_strip = 1; popup("Pasted", SECN[clip_sec]); } }
        else if (w == 7u) { remember(); s->nch = s->nhook = 0; bzero_(s->beat); touch_song(CH_SEC); re_strip = 1; popup("Part emptied", ""); }
    } else if (menu == B_REC && w < 4u) {
        remember();
        if (w == 0u || w == 3u) s->nch = 0;
        if (w == 1u || w == 3u) s->nhook = 0;
        if (w == 2u || w == 3u) for (i = 0; i < 8u; i++) for (k = 0; k < 8u; k++) s->beat[i][k] = 0;
        touch_song(CH_SEC); re_strip = 1; popup("Cleared", w == 0u ? "Chords" : w == 1u ? "Melody" : w == 2u ? "Beat" : "This part");
    } else if (menu == B_SAVE && w < 16u) {
        int r = save_slot(w);
        char t[28]; put(t, "Slot "); num(t, (int32_t)w + 1);
        popup(r == 0 ? "Saved" : "Couldn't save", t);
    }
}
static uint32_t vel_of(uint32_t k) { uint32_t v = touch_vel(k); if (set.touch == 0u) return 100; if (set.touch == 1u) return 58u + v * 69u / 127u; return v < 12u ? 12u : v; }

static void key_down(uint32_t k)
{
    uint32_t w = key_white[k], v = vel_of(k);
    keyat[k] = plat_ms(); rs += plat_ms() * 2654435761u + k; if (!rs) rs = 1;   /* when you play is where the luck comes from */
    if (menu >= 0) {
        if (w < 16u) { if (w < menu_n()) { role[k] = RO_MENU; menu_key(w, 1); } }
        else if (menu == B_SEQ && w < 21u) { uint32_t p = w - 16u; S.mute ^= (uint8_t)(1u << p); touch_song(CH_MIX); menu_used = 1; popup(PARTN[p], S.mute >> p & 1u ? "Muted" : "On"); re_cards = 1; role[k] = RO_MENU; }
        return;
    }
    if (page == PG_BEAT) {
        section_t *s = cur_sec();
        if (w < 16u) { uint32_t o = bget(s->beat, beat_row, w); bset(s->beat, beat_row, w, o ? 0u : v > 112u ? 3u : v < 66u ? 1u : 2u); role[k] = RO_STEP; if (!o && !est.playing) cmd(C_HIT, beat_row, v, 0, 0); beat_i = 255; touch_song(CH_SEC); re_scene = re_cards = 1; }
        else if (w < 24u) { beat_row = (uint8_t)(w - 16u); cmd(C_HIT, beat_row, v, 0, 0); role[k] = RO_STEP; re_scene = 1; }
        return;
    }
    if (page == PG_SAVE && w < 16u) { role[k] = RO_MENU; load_slot(w); return; }
    if (w < 7u) { role[k] = RO_CHORD; chord_down(k, v); }
    else if (w < 16u) { role[k] = RO_LEAD; lead_down(k, w - 7u, v); }
    else if (w < 21u) { role[k] = RO_COLOUR; colmask |= (uint8_t)(1u << (w - 16u)); if (chord_key >= 0) { if (recording && est.playing) { commit_chord(); chord_from = rec_pos(); } mine = with_colour(diatonic(S.key, S.scale, key_white[(uint8_t)chord_key], 3)); sound_chord(1); } re_scene = 1; }
    else { role[k] = RO_DRUM; drum_pad(PADS[w - 21u], v); }
}
static void key_up(uint32_t k)
{
    uint32_t w = key_white[k], r = role[k];
    role[k] = RO_NONE;
    if (r == RO_CHORD) chord_up(k);
    else if (r == RO_LEAD) lead_up(k);
    else if (r == RO_COLOUR) { colmask &= (uint8_t)~(1u << (w - 16u)); re_scene = 1; }
    else if (r == RO_MENU && w < 10u && punch_bits) { int8_t m = menu; menu = B_FX; menu_key(w, 0); menu = m; }
}
static void goto_page(uint32_t p) { page = (uint8_t)p; re_scene = re_cards = re_strip = re_top = 1; pop.until = 0; }
static void set_part(uint32_t p) { part = (uint8_t)p; re_cards = re_scene = re_top = 1; }
static void rec_tap(void)
{
    recording = !recording; rec_fresh = 0; re_top = 1;
    if (recording) { remember(); if (!est.playing) { start(1); popup("Recording", "after four clicks"); } else popup("Recording", "Play over the loop"); }
    else popup("Recording off", "The band keeps going");
}
static void button_down(uint32_t b)
{
    switch (b) {
    case B_FX: case B_SEL: case B_SEQ: case B_REC: case B_SAVE: menu = (int8_t)b; menu_used = 0; menu_at = plat_ms(); break;
    case B_ENV: goto_page(PG_ENV); break;
    case B_LFO: goto_page(PG_LFO); break;
    case B_EDIT: if (page == PG_EDIT) set_part((part + 1u) % NPART); else goto_page(PG_EDIT); break;
    case B_GLO: goto_page(page == PG_GLO ? PG_GLO2 : PG_GLO); break;
    case B_HOME: goto_page(PG_HOME); break;
    case B_ARP: goto_page(page == PG_ARP ? PG_ARP2 : PG_ARP); break;
    case B_PLAY: if (est.playing) { cmd(C_STOP, 0, 0, 0, 0); recording = 0; } else start(0); re_top = 1; break;
    case B_OCTDN: case B_OCTUP:
        if (menu == B_SEL) { menu_used = 1; undo(b == B_OCTDN); break; }
        { char t[8]; int32_t o = clamp(set.oct + (b == B_OCTUP ? 1 : -1), -2, 2); set.oct = (int8_t)o; dirty |= 2u; dirty_at = plat_ms(); put(t, o > 0 ? "+" : ""); num(t, o); popup("Octave", t); if (chord_key >= 0) sound_chord(0); }
        break;
    default: break;
    }
}
static void button_up(uint32_t b)
{
    int tap;
    if (menu != (int8_t)b) return;
    tap = !menu_used; menu = -1; re_scene = 1;
    if (b == B_FX && punch_bits) { punch_bits = 0; cmd(C_PUNCH, 0, 0, 0, 0); }
    if (!tap || plat_ms() - menu_at > 450u) return;            /* held to read the menu: nothing else happens */
    switch (b) {
    case B_FX: goto_page(page == PG_FX ? PG_FX2 : PG_FX); break;
    case B_SEL: do_roll(R_ALL); break;
    case B_SEQ: goto_page(page == PG_BEAT ? PG_CHAIN : page == PG_CHAIN ? PG_HOOK : PG_BEAT); break;
    case B_REC: rec_tap(); break;
    case B_SAVE: goto_page(PG_SAVE); break;
    default: break;
    }
}
static void turn(uint32_t e, int32_t d)
{
    if (e >= EN_K1 && e <= EN_K4) {
        uint32_t i = e - EN_K1, p = menu == B_SEL ? (i == 3u ? PR_WILD : PR_NONE) : KNOBS[page][i];
        if (menu >= 0) menu_used = 1;
        par_turn(p, d); knob_at[i] = plat_ms(); re_cards = 1; if (page != PG_HOME || menu >= 0) re_scene = 1;
        return;
    }
    if (e == EN_ALGO) {
        char t[12]; int32_t v = clamp((int32_t)S.dial + (d > 0 ? 1 : -1), 0, 16);
        S.dial = (uint8_t)v; touch_song(CH_SEC); v -= 8; put(t, v > 0 ? "+" : ""); num(t, v); popup("Voicing", t);
        if (chord_key >= 0) sound_chord(1);
    } else if (e == EN_PRESET) {
        if (part == PART_DRUMS) { S.kit = wrap(S.kit, d, NKIT); popup(KIT[S.kit].n, "Drum kit"); touch_song(CH_MIX); }
        else {
            uint8_t *q = &S.snd[part];
            if (part == PART_LAYER) *q = (uint8_t)((*q == 255 ? 0 : *q + 1) + d + (int32_t)NSOUND + 1) % (NSOUND + 1u) == 0 ? 255 : (uint8_t)((((*q == 255 ? 0 : *q + 1) + d + (int32_t)NSOUND + 1) % (int32_t)(NSOUND + 1u)) - 1);
            else *q = wrap(*q, d, NSOUND);
            popup(*q < NSOUND ? SOUND[*q].n : "No layer", *q < NSOUND ? CAT_NAME[SOUND[*q].cat] : PARTN[part]); touch_song(CH_SOUND);
        }
        if (page == PG_EDIT) re_scene = 1;
    } else {                                                   /* SELECT: whatever the page is a list of; else the style to roll */
        if (page == PG_BEAT && menu != B_SEL) { beat_row = wrap(beat_row, d, 8); re_scene = 1; return; }
        if (page == PG_CHAIN && menu != B_SEL) {
            section_t *s = cur_sec();
            if (d > 0 && cursor + 1u >= s->nch && s->nch && s->nch < MAXCH && cursor + 1u == s->nch && sec_len(s) + 16u <= 240u) { s->ch[s->nch] = s->ch[cursor]; s->ch[s->nch].len = 16; s->nch++; cursor++; touch_song(CH_SEC); popup("Chord added", "Play a key to change it"); }
            else cursor = step8(cursor, d > 0 ? 1 : -1, 0, s->nch ? s->nch - 1 : 0);
            re_strip = re_scene = re_cards = 1; return;
        }
        if (page == PG_EDIT && menu != B_SEL) { set_part(wrap(part, d, NPART)); return; }
        if (menu >= 0) menu_used = 1;
        set.style = wrap(set.style, d, NSTYLE); dirty |= 2u; dirty_at = plat_ms(); popup(STYLE[set.style].n, "Press SEL to roll one"); re_top = 1;
    }
}
static void midi_in(void)
{
    uint32_t pkt; int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xF0u, ch = (pkt >> 8) & 15u, n = (pkt >> 16) & 127u, v = pkt >> 24 & 127u, i;
        static const uint8_t GM[8] = {36, 38, 39, 42, 46, 45, 37, 70};
        if (st == 0x90u && v) { if (ch == 9u) { for (i = 0; i < 8u; i++) if (GM[i] == n) cmd(C_HIT, i, v, 0, 0); } else cmd(C_LEAD, n, v, 0, 0); }
        else if (st == 0x80u || st == 0x90u) cmd(C_LEAD_OFF, n, 0, 0, 0);
    }
}
static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, up, down;
    int32_t d;
    touch_poll(); keys = touch_keys(); midi_in();
    down = btn & ~was_btn; up = was_btn & ~btn; was_btn = btn;
    for (k = 0; k < NB; k++) if (down >> k & 1u) button_down(k);
    down = keys & ~was_keys;
    { uint32_t u2 = was_keys & ~keys; was_keys = keys; for (k = 0; k < NKEYS; k++) if (down >> k & 1u) key_down(k); for (k = 0; k < NKEYS; k++) if (u2 >> k & 1u) key_up(k); }
    for (k = 0; k < NB; k++) if (up >> k & 1u) button_up(k);
    for (k = 0; k < NE; k++) if ((d = plat_enc((int)k)) != 0) { rs += (uint32_t)d + k * 77u; if (!rs) rs = 1; turn(k, d); }
    flush_changes();
}
/* Between frames: read the panel, then rest until the clock moves on. Reading it faster than this feels no quicker, and
 * a chip (or an emulator) that rests has its time free for the sound. */
void app_input_only(void)
{
#ifndef PLAT_HOST                                              /* (the simulator's clock stands still inside a call) */
    uint32_t t = plat_ms();
#endif
    input();
#ifndef PLAT_HOST
    while (plat_ms() - t < 2u) { }
#endif
}

/* ---- Lights: bright is on or sounding, dim is there to be pressed ---- */
static void lights(uint32_t now)
{
    static const uint8_t PGB[NPAGE] = {B_HOME, B_ENV, B_LFO, B_FX, B_FX, B_EDIT, B_GLO, B_GLO, B_ARP, B_ARP, B_SEQ, B_SEQ, B_SEQ, B_SAVE};
    uint32_t b = was_btn | 1u << PGB[page], k = was_keys, dk = 0, i, h = est.hits;
    est.hits &= ~h;
    for (i = 0; i < 8u; i++) if (h >> i & 1u) hits_at[i] = now;
    if (est.playing) b |= LED_PLAY_GREEN;
    if (recording && (est.count == 0 || (now >> 7 & 1u))) b |= 1u << B_REC;
    if (menu >= 0) {
        for (i = 0; i < menu_n(); i++) { uint32_t on = 0; if (menu == B_SEQ) on = i < 4u ? (song_mode ? 0 : S.sec == i) : i == 4u ? song_mode : 0; if (menu == B_SAVE) on = slot_used[i]; if (on) k |= 1u << WK[i]; else dk |= 1u << WK[i]; }
        if (menu == B_SEQ) for (i = 0; i < 5u; i++) { if (S.mute >> i & 1u) dk |= 1u << BK[i]; else k |= 1u << BK[i]; }
    } else if (page == PG_BEAT) {
        const section_t *s = cur_sec();
        uint32_t at = est.playing && est.si == S.sec ? est.step & 15u : 99u;
        for (i = 0; i < 16u; i++) { uint32_t on = bget(s->beat, beat_row, i) != 0u; if (on != (i == at)) k |= 1u << WK[i]; else if (!(i & 3u)) dk |= 1u << WK[i]; }
        for (i = 0; i < 8u; i++) if (i == beat_row || (hits_at[i] && now - hits_at[i] < 60u)) k |= 1u << BK[i]; else dk |= 1u << BK[i];
    } else if (page == PG_SAVE) {
        for (i = 0; i < 16u; i++) if (slot_used[i]) k |= 1u << WK[i]; else dk |= 1u << WK[i];
    } else {
        if (chord_key < 0 && est.playing && est.ci < S.s[est.si & 3].nch) {      /* the band's chord, on its own key */
            uint32_t r = S.s[est.si & 3].ch[est.ci].root;
            for (i = 0; i < 7u; i++) if ((uint32_t)m12(S.key + SCALE[S.scale].s[i]) == r) k |= 1u << WK[i];
        }
        for (i = 0; i < 16u; i++) dk |= 1u << WK[i];
        for (i = 0; i < 6u; i++) if (hits_at[PADS[i]] && now - hits_at[PADS[i]] < 70u) k |= 1u << BK[5 + i];
        if (chord_key >= 0) for (i = 0; i < 5u; i++) dk |= 1u << BK[i];
    }

    plat_lights(b, k, ((1u << NB) - 1u) & ~b, dk & ~k, 1);
}

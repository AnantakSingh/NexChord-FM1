/* NexChord FM1: the panel. What every key, button and knob does, the screens, the lights and the saves.
 * Part of fm1-base's unity build (device/unity.c, host/plat_host.c), after the platform.
 * SPDX-License-Identifier: MIT */
#include "nex.h"
#include "song.c"
#include "ui_draw.c"

/* ---------------------------------------------------------------- state --- */
#define SET_MAGIC 0x3253584Eu                                  /* "NXS2" */
#define SET_1_0 0x3153584Eu
typedef struct {
    uint32_t magic;
    uint8_t style, wild, human, fills, midi, touch, right, metro;    /* right: 0 chord strings, 1 the scale */
    int8_t oct; uint8_t rsv[7];
} settings_t;
static settings_t set;
static song_t S;                                               /* the song in hand */
static song_t hist[8] PLAT_POOL;                               /* what it was, for undo */
static uint8_t hist_n, hist_at;                                /* hist_at: how many steps back we are looking */
static uint8_t song_mode, dirty, recording;
static uint32_t dirty_at;
enum { CH_SOUND = 1, CH_MIX = 2, CH_SEC = 4 };
static uint8_t changed;                                        /* to pass on to the engine this frame */

enum { PG_HOME, PG_ENV, PG_LFO, PG_FX, PG_FX2, PG_EDIT, PG_GLO, PG_GLO2, PG_ARP, PG_ARP2, PG_BEAT, PG_CHAIN, PG_HOOK, PG_SAVE, NPAGE };
static uint8_t page, part, beat_row, cursor, clip_sec = 255;
static section_t clip;
enum { RO_NONE, RO_CHORD, RO_LEAD, RO_DRUM, RO_COLOUR, RO_MENU, RO_STEP };
static uint8_t role[NKEYS], keynote[NKEYS];
static uint32_t keyat[NKEYS], keystep[NKEYS];
static uint32_t was_keys, was_btn;
static int8_t chord_key = -1;                                  /* the key whose chord sounds */
static uint8_t colmask, held_v;
static chord_t mine;                                           /* the chord under the fingers, or the last one */
static uint8_t last_n, last_v[6];
static uint32_t chord_from;
static uint32_t punch_bits;
static int8_t menu = -1; static uint8_t menu_used; static uint32_t menu_at;   /* a held button's own menu */
static struct { char a[28], b[28]; uint32_t until; } pop;
static uint32_t knob_at[4], hits_at[8];
static uint8_t slot_used[16], slot_style[16]; static char slot_name[16][24];
static uint8_t re_top = 1, re_scene = 1, re_strip = 1, re_cards = 1;

static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
static uint8_t key_white[NKEYS];                               /* 0..15 for white keys, 16.. for black */
static const char *const KEYN[2][12] = {{"C", "C\002", "D", "D\002", "E", "F", "F\002", "G", "G\002", "A", "A\002", "B"}, {"C", "D\001", "D", "E\001", "E", "F", "G\001", "G", "A\001", "A", "B\001", "B"}};
static const char *const SECN[4] = {"Verse", "Chorus", "Break", "Intro"};
static const char *const PARTN[NPART] = {"Chords", "Bass", "Lead", "Layer", "Drums"};
static const char *const DRUMN[8] = {"Kick", "Snare", "Clap", "Hat", "Open", "Tom", "Rim", "Shake"};
static const char *const MODEN[NMODE] = {"Block", "Strum", "Wide", "Loose", "Harp", "Arp", "Phrase"};
static const char *const BASSN[NBASS] = {"Hold", "Pulse", "Octave", "Offbeat", "Groove", "Walk", "Kick", "Off"};
static const char *const PATN[NPAT] = {"Up", "Down", "Up-down", "Inward", "Thumb", "Skip", "Random"};
static const char *const RATEN[7] = {"1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const char *const DIRN[3] = {"Up", "Down", "Both"};

/* ----------------------------------------------------------------- text --- */
static void cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; }
static void put(char *d, const char *s) { *d = 0; cat(d, s); }
static void num(char *d, int32_t v)
{
    char t[12]; int n = 0; uint32_t u = (uint32_t)(v < 0 ? -v : v);
    while (*d) d++;
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    if (v < 0) *d++ = '-';
    while (n) *d++ = t[--n];
    *d = 0;
}
static const char *notename(uint32_t pc) { return KEYN[SCALE[S.scale].flats >> S.key & 1u][pc % 12u]; }
static void chordname(char *d, chord_t c) { put(d, notename(c.root)); cat(d, QUAL[c.q].n); if (c.bass != 255 && c.bass != c.root) { cat(d, "/"); cat(d, notename(c.bass)); } }
static void popup(const char *a, const char *b)
{
    uint32_t i;
    for (i = 0; i < 27u && a[i]; i++) pop.a[i] = a[i];
    pop.a[i] = 0;
    for (i = 0; i < 27u && b[i]; i++) pop.b[i] = b[i];
    pop.b[i] = 0; pop.until = plat_ms() + 1400u; re_scene = 1;
    if (ann_on()) { char t[60]; put(t, pop.a); cat(t, " "); cat(t, pop.b); ann_say(t, 0, ANN_NOW); }
}
void app_say(const char *a, const char *b) { popup(a, b); }

/* --------------------------------------------------------------- engine --- */
static void cmd(uint32_t t, uint32_t a, uint32_t b, uint32_t c, int32_t v) { ecmd_t e = {0}; e.t = (uint8_t)t; e.a = (uint8_t)a; e.b = (uint8_t)b; e.c = (uint8_t)c; e.v = (int16_t)v; eng_cmd(&e); }
static volatile uint8_t midi_out = 1;
void eng_note_out(uint32_t p, uint32_t n, uint32_t v)          /* audio interrupt */
{
    static const uint8_t CHAN[NPART] = {0, 1, 2, 0, 9}, GM[8] = {36, 38, 39, 42, 46, 45, 37, 70};
    uint32_t ch = CHAN[p % NPART];
    if (!midi_out) return;
    if (p == PART_DRUMS) n = GM[n & 7u];
    if (v) plat_midi_send(0x09u | (0x90u | ch) << 8 | n << 16 | v << 24, TO_USB);
    else plat_midi_send(0x08u | (0x80u | ch) << 8 | n << 16, TO_USB);
    if (p == PART_DRUMS) plat_midi_send(0x08u | (0x80u | ch) << 8 | n << 16, TO_USB);
}
void app_render(int32_t *lr, uint32_t n, uint32_t m) { eng_render(lr, n, m); }
void app_overload(void) { eng_overload(); }
void app_panic(void) { eng_silence(); }
static void touch_song(uint32_t what) { changed |= (uint8_t)what; dirty = 1; dirty_at = plat_ms(); }
static void flush_changes(void)
{
    bank_t *b;
    uint32_t k;
    if (!changed) return;
    b = eng_bank();
    if (changed & CH_SOUND) bank_sounds(b, &S);
    if (changed & (CH_MIX | CH_SOUND)) bank_mix(b, &S);
    if (changed & CH_SEC) for (k = 0; k < NSEC; k++) bank_section(b, &S, k);
    changed = 0;
}
static void give_song(int at_bar)                              /* the whole song, new, to the engine */
{
    bank_t *b = eng_free_bank();
    bank_all(b, &S); changed = 0; eng_queue(b, at_bar);
    skin_i = S.skin % NSKIN; if (cursor >= S.s[S.sec].nch) cursor = 0;
    re_top = re_scene = re_strip = re_cards = 1; dirty = 1; dirty_at = plat_ms();
}
static void remember(void)                                     /* before a big change */
{
    uint32_t i;
    if (hist_at) { for (i = hist_at; i < hist_n; i++) hist[i - hist_at] = hist[i]; hist_n = (uint8_t)(hist_n - hist_at); hist_at = 0; }
    if (hist_n && hist[0].magic) { for (i = hist_n < 7u ? hist_n : 7u; i; i--) hist[i] = hist[i - 1u]; }
    hist[0] = S; if (hist_n < 8u) hist_n++;
}
static void undo(int back)
{
    static song_t t;
    if (back ? hist_at >= hist_n : !hist_at) { popup(back ? "Nothing to undo" : "Nothing to redo", ""); return; }
    /* the present and the past change places, so redo is the same step the other way */
    if (back) { t = hist[hist_at]; hist[hist_at] = S; S = t; hist_at++; } else { hist_at--; t = hist[hist_at]; hist[hist_at] = S; S = t; }
    give_song(1); popup(back ? "Undo" : "Redo", S.name);
}
static uint32_t sec_at;                                        /* when a part was last asked for: the engine answers a moment later */
static void ask_section(uint32_t k, int at_bar) { S.sec = (uint8_t)k; sec_at = plat_ms(); cmd(C_SECTION, k, (uint32_t)at_bar, 0, 0); }
static void start(int count) { if (!song_mode) ask_section(S.sec, 0); eng_song_mode = song_mode; cmd(C_PLAY, (uint32_t)count, 0, 0, 0); }

static void do_roll(uint32_t what)
{
    remember();
    roll(&S, what == R_ALL ? set.style : S.style, what, (float)set.wild * 0.01f);
    give_song(1);
    if (what == R_ALL) { popup(S.name, STYLE[S.style].sub); if (!est.playing) start(0); }
}
static void wipe(void)
{
    uint32_t i, r, k;
    remember();
    for (i = 0; i < NSEC; i++) { S.s[i].nch = S.s[i].nhook = 0; for (r = 0; r < 8u; r++) for (k = 0; k < 8u; k++) S.s[i].beat[r][k] = 0; }
    put(S.name, "New song"); give_song(1);
}

/* ---- Saved songs ---- */
static int save_slot(uint32_t i)
{
    int r = plat_store_save(OBJ_SONG + i, &S, sizeof S);
    if (r == 0) { slot_used[i] = 1; slot_style[i] = S.style; put(slot_name[i], S.name); }
    return r;
}
static void load_slot(uint32_t i)
{
    static song_t t;
    if (!slot_used[i]) { popup("Empty slot", "Hold SAVE, press a key"); return; }
    if (plat_store_load(OBJ_SONG + i, &t, sizeof t) != (int)sizeof t || (song_from_1_0(&t), !song_ok(&t))) { popup("Can't read it", ""); return; }
    remember(); S = t; S.name[23] = 0; give_song(1); popup(S.name, "Loaded");
}
static void settings_save(void) { plat_store_save(OBJ_SETTINGS, &set, sizeof set); }

/* ---- The chord under the fingers ---- */
static int32_t cell_pos(void)                                  /* where we are in the section, to the nearest step */
{
    uint32_t L = sec_len(&S.s[est.si & 3]), p = est.secpos + ((est.clkq & 255u) >= 128u ? 1u : 0u);
    return (int32_t)(p % L);
}
static chord_t with_colour(chord_t c)
{
    static const uint8_t ONE[5] = {CO_FLIP, CO_7, CO_MAJ7, CO_9, CO_SUS};
    uint32_t m = colmask, i;
    if (!m) return c;
    if (m == 3u) return colour(c, CO_DIM, S.key, S.scale);
    if (m == 5u) return colour(c, CO_AUG, S.key, S.scale);
    if (m == 6u) return colour(c, CO_6, S.key, S.scale);
    if (m == 24u) return colour(c, CO_ADD9, S.key, S.scale);
    for (i = 0; i < 5u; i++) if (m >> i & 1u) c = colour(c, ONE[i], S.key, S.scale);
    return c;
}
static void sound_chord(int legato)
{
    ecmd_t e = {0};
    uint32_t i, n = voicing(mine, (int32_t)S.dial - 8, S.spread, last_v, last_n, e.note);
    last_n = (uint8_t)voicing(mine, 0, S.spread, last_v, last_n, last_v);
    for (i = 0; i < n; i++) e.note[i] = (uint8_t)(e.note[i] + 12 * set.oct);
    e.t = C_CHORD; e.a = (uint8_t)n; e.b = (uint8_t)(bass_note(mine) + (set.oct < 0 ? 0 : 12 * (set.oct / 2))); e.c = held_v; e.v = (int16_t)legato;
    eng_cmd(&e); re_scene = 1;
}
/* Recording. Chords land on the nearest beat, or on the half beat when clearly played there. In a part that had none,
 * each chord lasts until the next one, so four presses make a progression; over chords that are there, only the time it
 * was held is replaced. */
static uint32_t rec_pos(void) { uint32_t L = sec_len(&S.s[est.si & 3]), p = (uint32_t)cell_pos(); if ((p & 3u) == 3u) p++; else if ((p & 3u) == 1u) p--; return p % L; }
static uint8_t rec_fresh; static uint32_t rec_last;
static void commit_chord(void)
{
    static chord_t map[256];
    section_t *s = &S.s[est.si & 3];
    uint32_t L = sec_len(s), a = chord_from % L, b = rec_pos(), i, k = 0, n = 0;
    if (!s->nch) { for (i = 0; i < L; i++) map[i] = mine; rec_fresh = 1; }
    else { for (i = 0; i < L; i++) map[i] = chord_at(s, i); if (rec_fresh && a < rec_last) rec_fresh = 0; }
    rec_last = a;
    if (a == b) b = (a + 2u) % L;
    if (rec_fresh) b = 0;
    for (i = a; i != b || !k; i = (i + 1u) % L) { map[i] = mine; if (++k >= L) break; }
    for (i = 0; i < L; i++) {
        if (n && map[i].root == s->ch[n - 1u].root && map[i].q == s->ch[n - 1u].q && i % 16u) s->ch[n - 1u].len++;
        else if (n < MAXCH) { s->ch[n] = map[i]; s->ch[n].len = 1; n++; }
        else s->ch[n - 1u].len++;
    }
    s->nch = (uint8_t)n; touch_song(CH_SEC); re_strip = 1;
}
static chord_t sounding(void)                                  /* what the strings are tuned to */
{
    const section_t *s = &S.s[est.si & 3];
    if (chord_key < 0 && est.playing && est.ci < s->nch) return s->ch[est.ci];
    return mine;
}
static void chord_down(uint32_t k, uint32_t vel)
{
    int legato = chord_key >= 0;
    if (recording && est.playing) { if (legato) commit_chord(); chord_from = rec_pos(); }
    mine = with_colour(diatonic(S.key, S.scale, key_white[k], 3)); chord_key = (int8_t)k; held_v = (uint8_t)vel;
    if (page == PG_CHAIN && !est.playing) {
        section_t *s = &S.s[S.sec];
        if (cursor >= s->nch && s->nch < MAXCH) { s->nch = (uint8_t)(cursor + 1u); s->ch[cursor].len = 16; }
        if (cursor < s->nch) { uint8_t len = s->ch[cursor].len; s->ch[cursor] = mine; s->ch[cursor].len = len; if (sec_len(s) > 240u) s->ch[cursor].len = 4; if (sec_len(s) > 240u) s->nch--; cursor++; touch_song(CH_SEC); re_strip = 1; }
    }
    sound_chord(legato);
}
static void chord_up(uint32_t k)
{
    uint32_t i;
    if ((int32_t)k != chord_key) return;
    for (i = 0; i < NKEYS; i++) if (i != k && role[i] == RO_CHORD) {   /* another is still down: back to it */
        if (recording && est.playing) { commit_chord(); chord_from = rec_pos(); }
        chord_key = (int8_t)i; mine = with_colour(diatonic(S.key, S.scale, key_white[i], 3)); sound_chord(1); return;
    }
    if (recording && est.playing) commit_chord();
    chord_key = -1; cmd(C_CHORD_OFF, 0, 0, 0, 0); re_scene = 1;
}
static void lead_down(uint32_t k, uint32_t i, uint32_t vel)
{
    int32_t n = (int32_t)harp_note(sounding(), i, set.right, S.key, S.scale) + 12 * set.oct;
    if (n > 115) n = 115;
    keynote[k] = (uint8_t)n; keystep[k] = (uint32_t)cell_pos(); cmd(C_LEAD, (uint32_t)n, vel, 0, 0);
}
static void lead_up(uint32_t k)
{
    cmd(C_LEAD_OFF, keynote[k], 0, 0, 0);
    if (recording && est.playing) {
        section_t *s = &S.s[est.si & 3];
        uint32_t L = sec_len(s), e = (uint32_t)cell_pos(), d = (e + L - keystep[k]) % L, i, m = 0;
        if (!d) d = 1;
        if (d > 32u) d = 32;
        for (i = 0; i < s->nhook; i++) if (s->hook[i].p != keystep[k] || s->hook[i].n != keynote[k]) s->hook[m++] = s->hook[i];
        s->nhook = (uint8_t)m;
        if (s->nhook < MAXHOOK) { hook_t h; h.p = (uint8_t)keystep[k]; h.d = (uint8_t)d; h.n = keynote[k]; h.v = 78; s->hook[s->nhook++] = h; touch_song(CH_SEC); } else popup("Melody is full", "REC + key 2 clears it");
    }
}
static void drum_pad(uint32_t i, uint32_t vel)
{
    cmd(C_HIT, i, vel, 0, 0);
    if (recording && est.playing) { bset(S.s[est.si & 3].beat, i, (uint32_t)cell_pos() & 15u, vel > 105u ? 3u : vel > 50u ? 2u : 1u); touch_song(CH_SEC); }
}

/* ------------------------------------------------------------ parameters --- */
enum { PR_NONE, PR_FILTER, PR_MOTION, PR_SPACE, PR_PUMP, PR_MAC, PR_FXV = PR_MAC + NMACRO, PR_TIME = PR_FXV + NFX, PR_MODE, PR_PATT, PR_SPEED, PR_BASS, PR_AOCT, PR_GATE, PR_DIR, PR_HUMAN,
       PR_BEAT, PR_KIT, PR_SWING, PR_FILLS, PR_LEN, PR_KIND, PR_PROG, PR_SECT, PR_NEW, PR_BUSY, PR_HOCT, PR_VOL, PR_KEY = PR_VOL + NPART, PR_SCALE, PR_TEMPO, PR_RIGHT, PR_MIDI, PR_TOUCH, PR_METRO, PR_SPREAD, PR_WILD };
static const uint8_t KNOBS[NPAGE][4] = {
    {PR_FILTER, PR_MOTION, PR_SPACE, PR_PUMP},
    {PR_MAC + X_ATTACK, PR_MAC + X_RELEASE, PR_MAC + X_TONE, PR_MAC + X_BITE},
    {PR_MAC + X_MOTION, PR_MAC + X_FAT, PR_MAC + X_SPACE, PR_MAC + X_GRIT},
    {PR_FXV + G_ECHO, PR_FXV + G_VERB, PR_FXV + G_DRIVE, PR_FXV + G_CRUSH},
    {PR_TIME, PR_FXV + G_FEED, PR_FXV + G_SIZE, PR_FXV + G_SHIM},
    {PR_VOL + PART_CHORD, PR_VOL + PART_BASS, PR_VOL + PART_LEAD, PR_VOL + PART_DRUMS},
    {PR_KEY, PR_SCALE, PR_TEMPO, PR_RIGHT},
    {PR_MIDI, PR_TOUCH, PR_METRO, PR_SPREAD},
    {PR_MODE, PR_PATT, PR_SPEED, PR_BASS},
    {PR_AOCT, PR_GATE, PR_DIR, PR_HUMAN},
    {PR_BEAT, PR_KIT, PR_SWING, PR_FILLS},
    {PR_LEN, PR_KIND, PR_PROG, PR_SECT},
    {PR_NEW, PR_BUSY, PR_HOCT, PR_VOL + PART_LEAD},
    {PR_FILTER, PR_MOTION, PR_SPACE, PR_WILD},
};
static uint8_t beat_i = 255, prog_i = 255, busy = 45;
static uint32_t mpart(void) { return part < 4u ? part : 0u; }
static section_t *cur_sec(void) { return &S.s[S.sec & 3u]; }

static uint8_t step8(uint32_t v, int32_t d, int32_t lo, int32_t hi) { return (uint8_t)clamp((int32_t)v + d, lo, hi); }
static uint8_t wrap(uint32_t v, int32_t d, uint32_t n) { return (uint8_t)(((int32_t)v + d % (int32_t)n + (int32_t)n) % (int32_t)n); }
static uint8_t knobv(uint32_t v, int32_t d, int32_t hi, int32_t mid)      /* 2 a click, faster when turned fast; stops in the middle */
{
    int32_t a = d < 0 ? -d : d, o = (int32_t)v, n = o + d * (a > 2 ? 4 : 2) * (hi > 100 ? 2 : 1);
    if (mid && ((o < mid && n > mid) || (o > mid && n < mid))) n = mid;
    return (uint8_t)clamp(n, 0, hi);
}
static void rekey(uint32_t key, uint32_t sc)                   /* the whole song follows the key */
{
    int32_t sh = (int32_t)key - (int32_t)S.key;
    uint32_t i, k, d;
    if (sh > 6) sh -= 12;
    if (sh < -6) sh += 12;
    for (k = 0; k < NSEC; k++) {
        section_t *s = &S.s[k];
        for (i = 0; i < s->nch; i++) {
            chord_t c = s->ch[i], n;
            if (sc != S.scale) {
                for (d = 0; d < 7u && SCALE[S.scale].s[d] != m12(c.root - S.key); d++) { }
                if (d < 7u) { uint32_t z = QUAL[c.q].len > 4u ? 5u : QUAL[c.q].len; n = diatonic(S.key, sc, d, z < 3u ? 3u : z); n.len = c.len; c = n; }
            }
            c.root = (uint8_t)m12(c.root + sh); if (c.bass != 255) c.bass = (uint8_t)m12(c.bass + sh);
            s->ch[i] = c;
        }
        for (i = 0; i < s->nhook; i++) s->hook[i].n = (uint8_t)(s->hook[i].n + sh);
        refit(s, key, sc);
    }
    mine.root = (uint8_t)m12(mine.root + sh); S.key = (uint8_t)key; S.scale = (uint8_t)sc; last_n = 0;
    touch_song(CH_SEC); re_top = re_strip = re_scene = 1;
}
/* A knob's name, its value in words, and where its dial stands (0..100, -1 none). centre: it rests in the middle. */
static int32_t par_show(uint32_t p, const char **name, char *t, int *centre)
{
    static const char *const MACN[NMACRO] = {"Tone", "Bite", "Attack", "Release", "Fat", "Motion", "Space", "Grit"}, *const FXN[NFX] = {"Echo", "Repeats", "Reverb", "Size", "Shimmer", "Drive", "Crush", "Pump"};
    static const char *const TIMEN[9] = {"", "1/16", "1/8", "1/8.", "1/4", "5/16", "1/4.", "7/16", "1/2"}, *const SCS[NSCALE] = {"Major", "Minor", "Dorian", "Mixo", "Lydian", "Phryg", "Harm"};
    const section_t *s = cur_sec();
    int32_t v = -1;
    *centre = 0; t[0] = 0; *name = "";
    if (p >= PR_MAC && p < PR_MAC + NMACRO) { *name = MACN[p - PR_MAC]; *centre = 1; v = S.mac[mpart()][p - PR_MAC]; num(t, (v - 50) * 2); return v; }
    if (p >= PR_FXV && p < PR_FXV + NFX) { *name = FXN[p - PR_FXV]; v = S.fx[p - PR_FXV]; num(t, v); return v; }
    if (p >= PR_VOL && p < PR_VOL + NPART) { *name = PARTN[p - PR_VOL]; v = S.vol[p - PR_VOL]; if (S.mute >> (p - PR_VOL) & 1u) { put(t, "Off"); return 0; } num(t, v); return v; }
    switch (p) {
    case PR_FILTER: *name = "Filter"; *centre = 1; v = S.filter / 2; put(t, S.filter < 100 ? "Low" : S.filter > 100 ? "High" : "Open"); break;
    case PR_MOTION: *name = "Motion"; *centre = 1; v = S.motion; num(t, (v - 50) * 2); break;
    case PR_SPACE: *name = "Space"; *centre = 1; v = S.space; num(t, (v - 50) * 2); break;
    case PR_PUMP: *name = "Pump"; v = S.fx[G_PUMP]; num(t, v); break;
    case PR_TIME: *name = "Time"; v = S.dtime * 100 / 8; put(t, TIMEN[S.dtime <= 8 ? S.dtime : 8]); break;
    case PR_MODE: *name = "Hands"; v = S.mode * 100 / (NMODE - 1); put(t, MODEN[S.mode]); break;
    case PR_PATT: if (S.mode == M_PHRASE) { *name = "Phrase"; v = S.phrase * 100 / (NPHRASE - 1); num(t, S.phrase + 1); } else if (S.mode == M_ARP) { *name = "Pattern"; v = S.pat * 100 / (NPAT - 1); put(t, PATN[S.pat]); } else { *name = "Direction"; v = S.dir * 50; put(t, DIRN[S.dir % 3u]); } break;
    case PR_SPEED: *name = "Speed"; if (S.mode == M_ARP) { v = S.rate * 100 / 6; put(t, RATEN[S.rate]); } else { v = 100 - S.spd; num(t, v); } break;
    case PR_BASS: *name = "Bass"; v = S.bass * 100 / (NBASS - 1); put(t, BASSN[S.bass]); break;
    case PR_AOCT: *name = "Octaves"; v = (S.aoct - 1) * 50; num(t, S.aoct); break;
    case PR_GATE: *name = "Length"; v = S.gate; num(t, v); break;
    case PR_DIR: *name = "Strum"; v = S.dir * 50; put(t, DIRN[S.dir % 3u]); break;
    case PR_HUMAN: *name = "Human"; v = set.human; num(t, v); break;
    case PR_BEAT: *name = "Beat"; v = beat_i == 255 ? 0 : beat_i * 100 / (NBEAT - 1); if (beat_i == 255) put(t, "Yours"); else num(t, beat_i + 1); break;
    case PR_KIT: *name = "Kit"; v = S.kit * 100 / (NKIT - 1); put(t, KIT[S.kit].n); break;
    case PR_SWING: *name = "Swing"; v = S.swing; num(t, v); break;
    case PR_FILLS: *name = "Fills"; v = set.fills ? 100 : 0; put(t, set.fills ? "On" : "Off"); break;
    case PR_LEN: *name = "Length"; if (cursor < s->nch) { v = s->ch[cursor].len * 100 / 64; num(t, s->ch[cursor].len); cat(t, "/16"); } else put(t, "-"); break;
    case PR_KIND: *name = "Colour"; if (cursor < s->nch) { v = s->ch[cursor].q * 100 / (NQUAL - 1); put(t, QUAL[s->ch[cursor].q].n[0] ? QUAL[s->ch[cursor].q].n : "maj"); } else put(t, "-"); break;
    case PR_PROG: *name = "Chords"; v = prog_i == 255 ? 0 : prog_i * 100 / (NPROG - 1); if (prog_i == 255) put(t, "Yours"); else num(t, prog_i + 1); break;
    case PR_SECT: *name = "Part"; v = S.sec * 100 / 3; put(t, SECN[S.sec]); break;
    case PR_NEW: *name = "Rewrite"; put(t, "Turn"); break;
    case PR_BUSY: *name = "Busy"; v = busy; num(t, v); break;
    case PR_HOCT: *name = "Octave"; put(t, "+/-"); break;
    case PR_KEY: *name = "Key"; v = S.key * 100 / 11; put(t, notename(S.key)); break;
    case PR_SCALE: *name = "Scale"; v = S.scale * 100 / (NSCALE - 1); put(t, SCS[S.scale]); break;
    case PR_TEMPO: *name = "Tempo"; v = (S.bpm - 50) * 100 / 150; num(t, S.bpm); break;
    case PR_RIGHT: *name = "Strings"; v = set.right * 100; put(t, set.right ? "Scale" : "Chord"); break;
    case PR_MIDI: *name = "MIDI out"; v = set.midi ? 100 : 0; put(t, set.midi ? "On" : "Off"); break;
    case PR_TOUCH: *name = "Touch"; v = set.touch * 50; put(t, set.touch == 0 ? "Fixed" : set.touch == 1 ? "Normal" : "Wide"); break;
    case PR_METRO: *name = "Click"; v = set.metro ? 100 : 0; put(t, set.metro ? "On" : "Off"); break;
    case PR_SPREAD: *name = "Spread"; v = S.spread * 50; put(t, S.spread == 0 ? "Close" : S.spread == 1 ? "Open" : "Wide"); break;
    case PR_WILD: *name = "Wild"; v = set.wild; num(t, v); break;
    default: break;
    }
    return v < 0 ? v : v > 100 ? 100 : v;
}
static void par_turn(uint32_t p, int32_t d)
{
    section_t *s = cur_sec();
    int32_t u = d > 0 ? 1 : -1;
    uint32_t i;
    if (p >= PR_MAC && p < PR_MAC + NMACRO) { uint8_t *m = &S.mac[mpart()][p - PR_MAC]; *m = knobv(*m, d, 100, 50); touch_song(CH_SOUND); return; }
    if (p >= PR_FXV && p < PR_FXV + NFX) { uint8_t *m = &S.fx[p - PR_FXV]; *m = knobv(*m, d, p == PR_FXV + G_FEED ? 90 : 100, 0); touch_song(CH_MIX); return; }
    if (p >= PR_VOL && p < PR_VOL + NPART) { S.vol[p - PR_VOL] = knobv(S.vol[p - PR_VOL], d, 100, 0); S.mute &= (uint8_t)~(1u << (p - PR_VOL)); touch_song(CH_MIX); return; }
    switch (p) {
    case PR_FILTER: S.filter = knobv(S.filter, d, 200, 100); touch_song(CH_MIX); break;
    case PR_MOTION: S.motion = knobv(S.motion, d, 100, 50); touch_song(CH_SOUND); break;
    case PR_SPACE: S.space = knobv(S.space, d, 100, 50); touch_song(CH_SOUND); break;
    case PR_PUMP: S.fx[G_PUMP] = knobv(S.fx[G_PUMP], d, 100, 0); touch_song(CH_MIX); break;
    case PR_TIME: S.dtime = step8(S.dtime, u, 1, 8); touch_song(CH_MIX); break;
    case PR_MODE: S.mode = step8(S.mode, u, 0, NMODE - 1); touch_song(CH_MIX); if (S.mode == M_PHRASE) popup(PHRASE[S.phrase].n, PSTYLE_NAME[PHRASE[S.phrase].st]); break;
    case PR_PATT:
        if (S.mode == M_PHRASE) { S.phrase = wrap(S.phrase, d, NPHRASE); popup(PHRASE[S.phrase].n, PSTYLE_NAME[PHRASE[S.phrase].st]); }
        else if (S.mode == M_ARP) S.pat = step8(S.pat, u, 0, NPAT - 1);
        else S.dir = step8(S.dir, u, 0, 2);
        touch_song(CH_MIX); break;
    case PR_SPEED: if (S.mode == M_ARP) S.rate = step8(S.rate, u, 0, 6); else S.spd = (uint8_t)(100 - knobv(100u - S.spd, d, 100, 0)); touch_song(CH_MIX); break;
    case PR_BASS: S.bass = step8(S.bass, u, 0, NBASS - 1); touch_song(CH_MIX); flush_changes(); cmd(C_BASS_NOW, 0, 0, 0, 0); break;
    case PR_AOCT: S.aoct = step8(S.aoct, u, 1, 3); touch_song(CH_MIX); break;
    case PR_GATE: S.gate = knobv(S.gate, d, 100, 0); touch_song(CH_MIX); break;
    case PR_DIR: S.dir = step8(S.dir, u, 0, 2); touch_song(CH_MIX); break;
    case PR_HUMAN: set.human = knobv(set.human, d, 100, 0); dirty |= 2u; dirty_at = plat_ms(); eng_human = (float)set.human * 0.01f; break;
    case PR_BEAT: beat_i = beat_i == 255 ? (u > 0 ? 0 : NBEAT - 1) : wrap(beat_i, d, NBEAT); bcopy_(s->beat, BEAT[beat_i].b); S.kit = BEAT[beat_i].kit; S.swing = BEAT[beat_i].sw; popup(BEAT[beat_i].n, KIT[S.kit].n); touch_song(CH_SEC | CH_MIX); break;
    case PR_KIT: S.kit = wrap(S.kit, u, NKIT); popup(KIT[S.kit].n, "Drum kit"); touch_song(CH_MIX); break;
    case PR_SWING: S.swing = knobv(S.swing, d, 100, 0); touch_song(CH_MIX); break;
    case PR_FILLS: set.fills = u > 0; eng_fills = set.fills; dirty |= 2u; break;
    case PR_LEN:
        if (cursor < s->nch) {
            int32_t n = (int32_t)s->ch[cursor].len + u * 4;
            if (n < 4) { if (s->nch > 1u) { for (i = cursor; i + 1u < s->nch; i++) s->ch[i] = s->ch[i + 1u]; s->nch--; if (cursor >= s->nch) cursor = (uint8_t)(s->nch - 1u); popup("Chord removed", ""); } }
            else if (n <= 64 && sec_len(s) + (uint32_t)n - s->ch[cursor].len <= 240u) s->ch[cursor].len = (uint8_t)n;
            touch_song(CH_SEC); re_strip = 1;
        }
        break;
    case PR_KIND: if (cursor < s->nch) { s->ch[cursor].q = wrap(s->ch[cursor].q, d, NQUAL); refit(s, S.key, S.scale); touch_song(CH_SEC); re_strip = 1; } break;
    case PR_PROG:
        prog_i = prog_i == 255 ? (u > 0 ? 0 : NPROG - 1) : wrap(prog_i, d, NPROG);
        for (i = 0; i < PROG[prog_i].cnt; i++) { s->ch[i] = PROG[prog_i].c[i].deg < 7u ? diatonic(S.key, S.scale, PROG[prog_i].c[i].deg, 3) : mk((int32_t)S.key + PROG[prog_i].c[i].root, PROG[prog_i].c[i].q); s->ch[i].len = PROG[prog_i].len; }
        s->nch = PROG[prog_i].cnt; cursor = 0; refit(s, S.key, S.scale); popup(PROG[prog_i].n, SCALE[PROG[prog_i].sc].n); touch_song(CH_SEC); re_strip = 1; break;
    case PR_SECT: ask_section(step8(S.sec, u, 0, 3), 1); cursor = 0; re_strip = 1; break;
    case PR_NEW: roll_hook(s, S.key, S.scale, (float)busy * 0.01f, 67); touch_song(CH_SEC); break;
    case PR_BUSY: busy = knobv(busy, d, 100, 0); roll_hook(s, S.key, S.scale, (float)busy * 0.01f, 67); touch_song(CH_SEC); break;
    case PR_HOCT: for (i = 0; i < s->nhook; i++) { int32_t n = s->hook[i].n + 12 * u; if (n >= 40 && n <= 108) s->hook[i].n = (uint8_t)n; } touch_song(CH_SEC); break;
    case PR_KEY: rekey(wrap(S.key, u, 12), S.scale); break;
    case PR_SCALE: rekey(S.key, wrap(S.scale, u, NSCALE)); break;
    case PR_TEMPO: S.bpm = step8(S.bpm, d, 50, 200); touch_song(CH_MIX); re_top = 1; break;
    case PR_RIGHT: set.right = u > 0; dirty |= 2u; dirty_at = plat_ms(); break;
    case PR_MIDI: set.midi = u > 0; midi_out = set.midi; dirty |= 2u; dirty_at = plat_ms(); break;
    case PR_TOUCH: set.touch = step8(set.touch, u, 0, 2); dirty |= 2u; dirty_at = plat_ms(); break;
    case PR_METRO: set.metro = u > 0; eng_metro = set.metro; dirty |= 2u; dirty_at = plat_ms(); break;
    case PR_SPREAD: S.spread = step8(S.spread, u, 0, 2); touch_song(CH_SEC); if (chord_key >= 0) sound_chord(1); break;
    case PR_WILD: set.wild = knobv(set.wild, d, 100, 0); dirty |= 2u; dirty_at = plat_ms(); break;
    default: break;
    }
}
#include "ui_input.c"
#include "ui_screen.c"

/* ----------------------------------------------------------------- boot --- */
void app_init(void)
{
    uint32_t i;
    for (i = 0; i < 16u; i++) key_white[WK[i]] = (uint8_t)i;
    for (i = 0; i < 11u; i++) key_white[BK[i]] = (uint8_t)(16u + i);
    i = (uint32_t)plat_store_load(OBJ_SETTINGS, &set, sizeof set);
    if (i == sizeof set && set.magic == SET_1_0 && set.style < sizeof STYLE_1_0) { set.magic = SET_MAGIC; set.style = STYLE_1_0[set.style]; }
    if (i != sizeof set || set.magic != SET_MAGIC || set.style >= NSTYLE || set.wild > 100 || set.human > 100 || set.oct < -2 || set.oct > 2) {
        for (i = 0; i < sizeof set; i++) ((uint8_t *)&set)[i] = 0;
        set.magic = SET_MAGIC; set.wild = 30; set.human = 15; set.fills = 1; set.midi = 1; set.touch = 1;
    }
    eng_kits = KIT; eng_human = (float)set.human * 0.01f; eng_fills = set.fills; eng_metro = set.metro; midi_out = set.midi;
    eng_init(); dial_init();
    for (i = 0; i < 16u; i++) {
        struct { uint32_t magic; char name[24]; uint8_t style; } h;
        if (plat_store_head(OBJ_SONG + i, &h, sizeof h) == (int)sizeof h && (h.magic == SONG_MAGIC || h.magic == SONG_1_0) && plat_store_size(OBJ_SONG + i) == (int)sizeof S) { h.name[23] = 0; slot_used[i] = 1; slot_style[i] = h.magic == SONG_1_0 ? STYLE_1_0[h.style % sizeof STYLE_1_0] : h.style % NSTYLE; put(slot_name[i], h.name); }
    }
    if (plat_store_load(OBJ_NOW, &S, sizeof S) != (int)sizeof S || (song_from_1_0(&S), !song_ok(&S))) { rs = 0x5EED1234u; roll(&S, 0, R_ALL, 0.2f); set.style = 0; }
    S.name[23] = 0; mine = S.s[0].nch ? S.s[0].ch[0] : diatonic(S.key, S.scale, 0, 3);
    give_song(0); dirty = 0;
}
void app_ui_init(void) { touch_on(1); lcd_fill(0, 0, 240, 240, INK); re_top = re_scene = re_strip = re_cards = 1; }

/* For the tests on a computer (tests/basic.txt): "chg_x" is 1 if that part of the song changed since the last "mark". */
#define EX(name, val) if (same(what, name)) { *got = (int)(val); return 1; }
static int same(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static uint32_t sum(const void *p, uint32_t n) { const uint8_t *b = p; uint32_t h = 2166136261u; while (n--) h = (h ^ *b++) * 16777619u; return h; }
int app_expect(const char *what, int *got)
{
    static uint32_t was[8];
    uint32_t is[8], i, h[4] = {7, 7, 7, 7};
    for (i = 0; i < NSEC; i++) { h[0] = h[0] * 31u + sum(S.s[i].ch, 4u * S.s[i].nch); h[1] = h[1] * 31u + sum(S.s[i].beat, 64); h[2] = h[2] * 31u + sum(S.s[i].hook, 4u * S.s[i].nhook); }
    is[0] = h[0]; is[1] = h[1]; is[2] = h[2]; is[3] = sum(S.snd, 4); is[4] = sum(&S.mode, 10); is[5] = sum(S.fx, NFX); is[6] = sum(S.name, 24); is[7] = sum(S.mac, sizeof S.mac) + S.dial;
    if (same(what, "mark")) { for (i = 0; i < 8u; i++) was[i] = is[i]; *got = 1; return 1; }
    EX("chg_chords", is[0] != was[0]) EX("chg_beat", is[1] != was[1]) EX("chg_hook", is[2] != was[2]) EX("chg_sounds", is[3] != was[3]) EX("chg_groove", is[4] != was[4]) EX("chg_fx", is[5] != was[5]) EX("chg_name", is[6] != was[6]) EX("chg_shape", is[7] != was[7])
    EX("playing", est.playing) EX("page", page) EX("voices", est.voices) EX("nch", cur_sec()->nch) EX("nhook", cur_sec()->nhook) EX("style", set.style) EX("recording", recording) EX("dirty", dirty)
    EX("skey", S.key) EX("scale", S.scale) EX("bpm", S.bpm) EX("si", est.si) EX("sec", S.sec) EX("root", mine.root) EX("q", mine.q) EX("held", est.held) EX("kit", S.kit) EX("snd0", S.snd[0]) EX("slot0", slot_used[0]) EX("slot3", slot_used[3])
    EX("oct", set.oct) EX("dial", S.dial) EX("mute", S.mute) EX("song", song_mode) EX("filter", S.filter) EX("part", part) EX("row", beat_row) EX("cursor", cursor) EX("mode", S.mode) EX("drum0", bget(cur_sec()->beat, 0, 0)) EX("drum1", bget(cur_sec()->beat, 0, 1)) EX("punch", punch_bits) EX("beats", cur_sec()->beat[0][0] || cur_sec()->beat[1][2])
    EX("ch0root", cur_sec()->ch[0].root) EX("ch0len", cur_sec()->ch[0].len) EX("ch0q", cur_sec()->ch[0].q) EX("valid", song_ok(&S))
    return 0;
}

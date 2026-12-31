/* NexChord FM1: the screens. A status line, the picture, the progression, and four dials under the four knobs.
 * SPDX-License-Identifier: MIT */

#define SCENE_Y 22
#define SCENE_H 120
#define STRIP_Y 142
#define STRIP_H 34
#define CARD_Y 176
#define CARD_H 64

/* The battery: three bars and red when it is nearly empty; a bolt while a computer powers the FM-1. The chip cannot
 * see a plain charger, so on one of those the bars stay. */
static int batt = -1;                                          /* plat_battery's: 0..3 bars, 4 USB, -1 not read yet */
static void draw_batt(int32_t x, int32_t y)
{
    static const uint8_t BOLT[7] = {0x04, 0x0C, 0x18, 0x3E, 0x0C, 0x18, 0x10};
    uint16_t c = batt == 0 ? RED : batt == 1 ? LAMP : CREAM;
    int32_t i, k;
    box(x, y, 17, 11, batt == 0 ? RED : SAND); cv_rect(x + 1, y + 1, 15, 9, INK); cv_rect(x + 17, y + 3, 2, 5, batt == 0 ? RED : SAND);
    if (batt == 4) { for (i = 0; i < 7; i++) for (k = 0; k < 7; k++) if (BOLT[i] >> (6 - k) & 1) cv_rect(x + 5 + k, y + 2 + i, 1, 1, KNOBC[1]); }
    else for (i = 0; i < batt; i++) cv_rect(x + 2 + i * 5, y + 2, 3, 7, c);
}
static void batt_tick(uint32_t now)
{
    static uint32_t at; static uint8_t told;
    int b;
    if (now - at < 500u) return;
    at = now; b = plat_battery();
    if (b == batt) return;
    batt = b; re_top = 1;
    if (b >= 2) told = 0;                                      /* (said once; again only after it has been charged) */
    if (b == 0 && !told) { told = 1; popup("Battery low", "Plug in USB soon"); }
}

static void draw_top(void)
{
    char t[28];
    const char *n = part == PART_DRUMS ? KIT[S.kit].n : S.snd[part] < NSOUND ? SOUND[S.snd[part]].n : "No layer";
    int32_t x = 8, right = batt < 0 ? 233 : 209;
    cv_begin(240, 22, c565(mix(skin(0), (rgb_t){20, 17, 15}, 90)));
    if (est.count) { put(t, ""); num(t, est.count); tx(x, 4, &F17, t, RED); x += 20; }
    else if (est.playing) { int32_t i; for (i = 0; i < 9; i++) cv_rect(x, 6 + i / 2 + (i & 1), 1 + (i < 5 ? i * 2 : (8 - i) * 2), 1, LAMP); for (i = 0; i < 9; i++) cv_rect(x, 6 + i, i < 5 ? 2 + i * 2 : 2 + (8 - i) * 2, 1, recording ? RED : LAMP); x += 16; }
    else { cv_rect(x, 7, 8, 8, SAND); x += 16; }
    if (recording) { box(x, 6, 30, 11, RED); tx(x + 5, 6, &F13, "REC", INK); x += 36; }
    put(t, ""); num(t, S.bpm); x = tx(x, 6, &F13, t, CREAM); 
    put(t, notename(S.key)); cat(t, " "); cat(t, SCALE[S.scale].n); if (tw(&F13, t) > 80) { put(t, notename(S.key)); cat(t, S.scale == 6u ? " Harm" : " Mixo"); }
    if (x + 9 + tw(&F13, t) + 8 + tw(&F13, n) > right) put(t, notename(S.key));   /* a long sound name: the scale's gives way */
    x = tx(x + 9, 6, &F13, t, SAND) + 8;
    if (tw(&F13, n) > right - x) txfit(x, 6, right - x, &F13, n, CREAM); else txr(right, 6, &F13, n, CREAM);
    if (batt >= 0) draw_batt(214, 5);
    cv_blit(0, 0);
}

static const uint16_t *hues(void) { return KNOBC; }
static void page_title(const char *a, const char *b) { tx(12, 32, &F17, a, CREAM); if (b) txr(230, 34, &F13, b, SAND); }

static void menu_screen(void)
{
    static const char *const T[4] = {"", "", "", ""};
    uint32_t i, n = menu_n();
    const char *const *L = menu == B_FX ? MENU_FX : menu == B_SEL ? MENU_SEL : menu == B_SEQ ? MENU_SEQ : MENU_REC;
    char t[8];
    (void)T;
    if (menu == B_SAVE) { page_title("Save to...", "press a white key"); }
    else {
        page_title(menu == B_FX ? "Hold for effects" : menu == B_SEL ? "Roll only..." : menu == B_SEQ ? "Parts" : "Clear", menu == B_SEL ? "OCT is undo, redo" : menu == B_SEQ ? "black keys: mute" : 0);
        for (i = 0; i < n; i++) {
            int32_t x = 12 + (int32_t)(i / 5u) * 114, y = 54 + (int32_t)(i % 5u) * 17;
            int on = menu == B_FX && (PUNCH[i] < 8u ? (punch_bits & 7u) == PUNCH[i] : (punch_bits & PUNCH[i]) != 0u);
            if (menu == B_SEQ) on = i < 4u ? S.sec == i && !song_mode : i == 4u && song_mode;
            box(x, y, 17, 14, on ? LAMP : INK3); t[0] = 0; num(t, (int32_t)i + 1); txc(x + 9, y + 2, &F13, t, on ? INK : CREAM); tx(x + 23, y + 2, &F13, L[i], on ? LAMP : CREAM);
        }
        return;
    }
    for (i = 0; i < 16u; i++) { int32_t x = 12 + (int32_t)(i % 8u) * 27, y = 60 + (int32_t)(i / 8u) * 34; box(x, y, 24, 28, slot_used[i] ? c565(mix(skin(2), skin(3), 80)) : INK2); t[0] = 0; num(t, (int32_t)i + 1); txc(x + 12, y + 8, &F13, t, slot_used[i] ? INK : SAND); }
}

static void scene_home(uint32_t now)
{
    char t[40];
    chord_t c = sounding();
    uint32_t i;
    int32_t x, w;
    const char *n = notename(c.root), *q = QUAL[c.q].n;
    int live = est.held || est.playing;
    (void)now;
    sky(172, live ? 38 + (int32_t)(est.pump * 6.0f) : 38, 0);
    if (!S.s[est.playing ? est.si & 3 : S.sec & 3].nch && chord_key < 0 && !est.held) { txs(12, 58, &F26, "Play a chord", CREAM, 1); txs(12, 90, &F13, "white keys 1 to 7, or press SEL", CREAM, 1); return; }
    if (colmask && chord_key < 0) {
        static const char *const CN[5] = {"min / maj", "7", "maj 7", "9", "sus 4"};
        txs(12, 48, &F13, "Chord colour", CREAM, 1); for (i = 0, t[0] = 0; i < 5u; i++) if (colmask >> i & 1u) { if (t[0]) cat(t, " + "); cat(t, CN[i]); }
        txs(12, 64, &F26, t, CREAM, 2); return;
    }
    x = txs(12, 50, &F64, n, CREAM, 2);
    w = tw(&F26, q);
    if (x + 4 + w < 236) txs(x + 4, 50, &F26, q, CREAM, 2); else txs(x + 4, 54, &F17, q, CREAM, 2);
    /* the notes, on the ground */
    t[0] = 0; for (i = 0; i < QUAL[c.q].len; i++) { if (i) cat(t, "  "); cat(t, notename((uint32_t)c.root + QUAL[c.q].iv[i])); }
    txs(12, 123, &F13, t, CREAM, 1);
    txfit(12, 29, 130, &F13, S.name, CREAM);
    /* what is being struck */
    for (i = 0; i < 4u; i++) box(180 + (int32_t)i * 13, 31, 10, 4, est.playing && (est.step >> 2 & 3u) == i ? CREAM : INK3);
}
static void curve_env(void)
{
    const patch_t *p = &eng_bank()->p[mpart()];
    float a = fm_sqrtf(p->a) * 40.0f, d = fm_sqrtf(p->d) * 30.0f, r = fm_sqrtf(p->r) * 34.0f;
    int32_t x0 = 14, y0 = 130, y1 = 62, xa, xd, xs, xr, ys, i;
    if (a > 60.0f) a = 60.0f;
    if (d > 60.0f) d = 60.0f;
    if (r > 60.0f) r = 60.0f;
    xa = x0 + 2 + (int32_t)a; xd = xa + (int32_t)d; xs = xd + 26; xr = xs + (int32_t)r + 4; ys = y0 - (int32_t)((float)(y0 - y1) * p->s);
    for (i = x0; i <= xr; i++) {
        float y = i < xa ? (float)(i - x0) / (float)(xa - x0) : i < xd ? p->s + (1.0f - p->s) * (1.0f - (float)(i - xa) / (float)(xd - xa)) * (1.0f - (float)(i - xa) / (float)(xd - xa)) : i < xs ? p->s : p->s * (1.0f - (float)(i - xs) / (float)(xr - xs)) * (1.0f - (float)(i - xs) / (float)(xr - xs));
        int32_t yy = y0 - (int32_t)(y * (float)(y0 - y1));
        line(i, yy + 3, i, y0, KNOBC[0], 4); cv_rect(i, yy, 1, 3, KNOBC[0]);
    }
    (void)ys;
    cv_rect(x0, y0 + 1, 212, 1, INK3);
}
static void wave_lfo(uint32_t now)
{
    const patch_t *p = &eng_bank()->p[mpart()];
    float dep = fm_clampf(fm_fabsf(p->lf) * 0.35f + p->lp * 0.03f + p->la * 0.5f + p->pwm * 0.4f + p->mlf * 0.5f, 0.0f, 1.0f);
    int32_t x;
    for (x = 12; x < 228; x++) { float y = fm_sinf(((float)x * 0.004f * (1.0f + p->lr * 0.4f) + (float)(now % 10000u) * 0.0001f * p->lr * 0.4f) * 6.2831853f); int32_t yy = 94 - (int32_t)(y * (3.0f + dep * 30.0f)); line(x, 94, x, yy, KNOBC[2], 4); cv_rect(x, yy - 1, 1, 3, KNOBC[2]); }
}
static void bars_fx(void)
{
    static const char *const N[NFX] = {"Echo", "Rpt", "Verb", "Size", "Shim", "Drv", "Bits", "Pmp"};
    uint32_t i;
    for (i = 0; i < NFX; i++) { int32_t x = 12 + (int32_t)i * 27, h = S.fx[i] * 60 / 100; uint32_t mineq = page == PG_FX ? (i == G_ECHO || i == G_VERB || i == G_DRIVE || i == G_CRUSH) : (i == G_FEED || i == G_SIZE || i == G_SHIM); box(x, 56, 22, 60, INK2); if (h > 2) box(x, 116 - h, 22, h, mineq ? KNOBC[1] : INK3); if (mineq) txc(x + 11, 122, &F13, N[i], CREAM); }
}
static void grid_beat(void)
{
    const section_t *s = cur_sec();
    uint32_t r, i, at = est.playing && est.si == S.sec ? est.step & 15u : 99u;
    for (r = 0; r < 8u; r++) {
        int32_t y = 51 + (int32_t)r * 11;
        tx(8, y - 1, &F13, DRUMN[r], r == beat_row ? CREAM : SAND);
        for (i = 0; i < 16u; i++) { uint32_t v = bget(s->beat, r, i); int32_t x = 51 + (int32_t)i * 11 + (int32_t)(i >> 2) * 2; box(x, y, 9, 9, i == at ? (v ? CREAM : INK3) : v ? (v == 4u ? KNOBC[2] : v == 1u ? c565(mix(skin(2), (rgb_t){20, 17, 15}, 120)) : v == 2u ? KNOBC[0] : KNOBC[1]) : r == beat_row ? INK3 : INK2); }
    }
}
static void grid_phrase(void)
{
    uint32_t i, r, at = est.playing || est.held ? est.step & 15u : 99u;
    char t[28];
    if (S.mode == M_PHRASE) {
        const char *c = PHRASE[S.phrase].c, *b = PHRASE[S.phrase].b;
        uint32_t lc = 0, lb = 0;
        while (c[lc]) lc++;
        while (b[lb]) lb++;
        tx(12, 55, &F13, PHRASE[S.phrase].n, CREAM); txr(230, 55, &F13, PSTYLE_NAME[PHRASE[S.phrase].st], SAND);
        for (r = 0; r < 2u; r++) for (i = 0; i < 16u; i++) {
            char k = r ? (lb ? b[i % lb] : '.') : (lc ? c[i % lc] : '.');
            int32_t x = 12 + (int32_t)i * 13 + (int32_t)(i >> 2) * 3, y = r ? 108 : 76, h = k == '.' ? 4 : k == '-' ? 10 : k >= '1' && k <= '8' ? 8 + (k - '0') * 2 : k == 'X' || k == 'R' ? 26 : 19;
            box(x, y + 26 - h, 11, h, i == at ? CREAM : k == '.' ? INK3 : k == '-' ? c565(mix(skin(2), (rgb_t){20, 17, 15}, 130)) : r ? KNOBC[2] : KNOBC[0]);
        }
        return;
    }
    if (S.mode == M_ARP) {
        static const uint8_t SH[NPAT][8] = {{0,1,2,3,4,5,6,7}, {7,6,5,4,3,2,1,0}, {0,2,4,6,7,5,3,1}, {0,7,1,6,2,5,3,4}, {0,2,0,4,0,6,0,7}, {0,2,1,3,2,4,3,5}, {3,6,1,5,0,7,2,4}};
        for (i = 0; i < 16u; i++) { int32_t x = 12 + (int32_t)i * 13 + (int32_t)(i >> 2) * 3; box(x, 118 - SH[S.pat][i & 7u] * 8, 11, 7, i == at ? CREAM : KNOBC[0]); }
        put(t, PATN[S.pat]); cat(t, "  "); cat(t, RATEN[S.rate]); tx(12, 55, &F13, t, CREAM); return;
    }
    for (i = 0; i < 5u; i++) { int32_t o = S.mode == M_BLOCK ? 0 : S.mode == M_SLOP ? (int32_t)(i * 37u % 5u) * (6 + S.spd / 12) : (int32_t)(S.dir == 1u ? 4u - i : i) * (4 + S.spd / 6), y = 116 - (int32_t)i * 13; box(16 + o, y, 206 - o, 9, i & 1u ? KNOBC[1] : KNOBC[0]); }
    tx(12, 132, &F13, "", CREAM);
}
static void list_chain(void)
{
    const section_t *s = cur_sec();
    uint32_t i;
    char t[24];
    if (!s->nch) { tx(12, 72, &F17, "No chords yet", CREAM); tx(12, 96, &F13, "Stop the band and press keys 1 to 7", SAND); return; }
    for (i = 0; i < s->nch; i++) {
        int32_t x = 10 + (int32_t)(i & 3u) * 56, y = 52 + (int32_t)(i >> 2) * 22;
        int on = i == cursor, at = est.playing && est.si == S.sec && est.ci == i;
        box(x, y, 53, 20, on ? CREAM : at ? LAMP : INK2); chordname(t, s->ch[i]); if (tw(&F13, t) > 49) { put(t, notename(s->ch[i].root)); cat(t, "."); }
        txc(x + 27, y + 5, &F13, t, on || at ? INK : CREAM);
    }
}
static void roll_melody(void)
{
    const section_t *s = cur_sec();
    uint32_t i, L = sec_len(s), pos = est.playing && est.si == S.sec ? est.secpos : 999u;
    int32_t lo = 127, hi = 0;
    if (!s->nhook) { tx(12, 72, &F17, "No melody yet", CREAM); tx(12, 96, &F13, "Turn Rewrite, or press REC and play", SAND); return; }
    for (i = 0; i < s->nhook; i++) { if (s->hook[i].n < lo) lo = s->hook[i].n; if (s->hook[i].n > hi) hi = s->hook[i].n; }
    if (hi - lo < 8) hi = lo + 8;
    for (i = 0; i <= L / 16u; i++) cv_rect(12 + (int32_t)(i * 216u * 16u / L), 54, 1, 80, INK3);
    for (i = 0; i < s->nhook; i++) { const hook_t *h = &s->hook[i]; int32_t x = 12 + (int32_t)(h->p * 216u / L), w = (int32_t)(h->d * 216u / L) - 1; box(x, 126 - (h->n - lo) * 68 / (hi - lo), w < 3 ? 3 : w, 6, pos >= h->p && pos < (uint32_t)h->p + h->d ? CREAM : KNOBC[3]); }
}
static void keys_glo(void)
{
    static const uint8_t WP[7] = {0, 2, 4, 5, 7, 9, 11}, BP[5] = {1, 3, 6, 8, 10}, BX[5] = {0, 1, 3, 4, 5};
    uint32_t i;
    for (i = 0; i < 7u; i++) { int32_t x = 15 + (int32_t)i * 30; int on = in_scale(WP[i], S.key, S.scale); box(x, 56, 28, 72, WP[i] == S.key ? LAMP : on ? CREAM : RGB(120, 106, 94)); if (on) txc(x + 14, 112, &F13, notename(WP[i]), INK); }
    for (i = 0; i < 5u; i++) { int32_t x = 15 + (int32_t)BX[i] * 30 + 19; int on = in_scale(BP[i], S.key, S.scale); box(x, 56, 20, 42, BP[i] == S.key ? LAMP : on ? SAND : INK); if (on) txc(x + 10, 80, &F13, notename(BP[i]), INK); }
}
static void rows_edit(void)
{
    uint32_t i;
    for (i = 0; i < NPART; i++) {
        int32_t y = 52 + (int32_t)i * 17; int on = i == part, off = S.mute >> i & 1u;
        if (on) box(8, y - 1, 224, 16, INK3);
        tx(14, y + 2, &F13, PARTN[i], on ? LAMP : SAND);
        txfit(66, y + 2, 100, &F13, i == PART_DRUMS ? KIT[S.kit].n : S.snd[i] < NSOUND ? SOUND[S.snd[i]].n : "none", off ? INK3 : CREAM);
        cv_rect(172, y + 5, 54, 4, INK2); if (!off) cv_rect(172, y + 5, 54 * S.vol[i] / 100, 4, on ? LAMP : SAND);
    }
}
static void grid_save(void)
{
    uint32_t i;
    char t[8];
    for (i = 0; i < 16u; i++) {
        int32_t x = 10 + (int32_t)(i & 3u) * 56, y = 52 + (int32_t)(i >> 2) * 22;
        rgb_t k; k.r = SKIN[STYLE[slot_style[i]].skin][3][0]; k.g = SKIN[STYLE[slot_style[i]].skin][3][1]; k.b = SKIN[STYLE[slot_style[i]].skin][3][2];
        box(x, y, 53, 20, slot_used[i] ? c565(k) : INK2);
        if (slot_used[i]) txfit(x + 4, y + 5, 46, &F13, slot_name[i], INK); else { t[0] = 0; num(t, (int32_t)i + 1); txc(x + 27, y + 5, &F13, t, SAND); }
    }
}
static void scene(uint32_t now)
{
    if (menu >= 0 && (menu_used || now - menu_at > 220u) && now >= pop.until) { sky(172, 0, 1); menu_screen(); return; }
    if (now < pop.until) {
        int32_t w;
        sky(172, 38 + (int32_t)(est.pump * 6.0f), 1);
        w = tw(&F26, pop.a);
        if (w < 224) txs(12, 60, &F26, pop.a, CREAM, 2); else txs(12, 64, &F17, pop.a, CREAM, 2);
        txs(12, 92, &F13, pop.b, CREAM, 1); return;
    }
    if (page == PG_HOME) { scene_home(now); return; }
    sky(172, 0, 1);
    switch (page) {
    case PG_ENV: page_title("Shape", PARTN[mpart()]); curve_env(); break;
    case PG_LFO: page_title("Movement", PARTN[mpart()]); wave_lfo(now); break;
    case PG_FX: page_title("Effects", "hold FX to play them"); bars_fx(); break;
    case PG_FX2: page_title("Echo and room", "1 / 2"); bars_fx(); break;
    case PG_EDIT: page_title("Parts", "EDIT picks one"); rows_edit(); break;
    case PG_GLO: page_title("Key and tempo", SCALE[S.scale].n); keys_glo(); break;
    case PG_GLO2: {
        char t[40] = "CPU "; num(t, (int32_t)plat_cpu_pct()); cat(t, "%   voices "); num(t, est.voices); cat(t, "   dropouts "); num(t, (int32_t)plat_xruns());
        page_title("Settings", "NexChord FM1 1.2.1"); tx(12, 54, &F13, "MIDI out: chords 1, bass 2, lead 3,", SAND); tx(12, 69, &F13, "drums 10. Notes in play the lead.", SAND); tx(12, 87, &F13, "Touch: how hard you play counts.", SAND);
        tx(12, 123, &F13, t, CREAM);
        if (batt >= 0) { int32_t v = (plat_battery_mv() + 5) / 10; put(t, "Battery "); num(t, v / 100); cat(t, "."); num(t, v / 10 % 10); num(t, v % 10); cat(t, batt == 4 ? " V, on USB" : batt == 0 ? " V, charge it" : " V"); tx(12, 105, &F13, t, batt == 0 ? RED : CREAM); }
        break; }
    case PG_ARP: page_title("Hands", MODEN[S.mode]); grid_phrase(); break;
    case PG_ARP2: page_title("Hands, more", MODEN[S.mode]); grid_phrase(); break;
    case PG_BEAT: page_title("Beat", SECN[S.sec]); grid_beat(); break;
    case PG_CHAIN: page_title("Chords", SECN[S.sec]); list_chain(); break;
    case PG_HOOK: page_title("Melody", SECN[S.sec]); roll_melody(); break;
    default: page_title("Songs", "hold SAVE to store"); grid_save(); break;
    }
}
static void draw_scene(uint32_t now)
{
    int32_t y;
    for (y = SCENE_Y; y < SCENE_Y + SCENE_H; y += 60) {
        cv_begin(240, 60, INK); cv_oy = -y; cv_y0 = 0; cv_y1 = 60;
        scene(now);
        cv_oy = 0; cv_blit(0, (uint32_t)y);
    }
}
static void draw_strip(void)
{
    uint32_t si = est.playing ? est.si & 3u : S.sec & 3u, i, a = 0, L = sec_len(&S.s[si]);
    const section_t *s = &S.s[si];
    int32_t x0 = 58, w = 176;
    char t[20];
    cv_begin(240, STRIP_H, INK);
    tx(8, 5, &F13, SECN[si], CREAM);
    for (i = 0; i < 4u; i++) box(8 + (int32_t)i * 11, 21, 8, 5, i == si ? LAMP : est.next == i ? CREAM : INK3);
    if (!s->nch) { box(x0, 5, w, 24, INK2); tx(x0 + 8, 11, &F13, "no chords", SAND); }
    for (i = 0; i < s->nch; i++) {
        int32_t x = x0 + (int32_t)(a * (uint32_t)w / L), x2 = x0 + (int32_t)((a + s->ch[i].len) * (uint32_t)w / L), on = est.playing && est.ci == i;
        box(x, 5, x2 - x - 1, 24, on ? c565(mix(skin(2), skin(3), 128)) : INK2);
        if (on) { int32_t p = (int32_t)(est.secpos * (uint32_t)w / L) + x0; if (p > x) cv_rect(x + 1, 26, p - x, 3, CREAM); }
        chordname(t, s->ch[i]); if (tw(&F13, t) > x2 - x - 4) put(t, notename(s->ch[i].root));
        if (tw(&F13, t) <= x2 - x - 2) txc((x + x2) / 2, 11, &F13, t, on ? INK : CREAM);
        a += s->ch[i].len;
    }
    cv_blit(0, STRIP_Y);
}
static void draw_cards(uint32_t now)
{
    uint32_t i;
    cv_begin(240, CARD_H, INK2);
    for (i = 0; i < 4u; i++) {
        uint32_t p = menu == B_SEL ? (i == 3u ? PR_WILD : PR_NONE) : KNOBS[page][i];
        const char *n; char t[20]; int c; int32_t x = (int32_t)i * 60, v = par_show(p, &n, t, &c);
        int hot = knob_at[i] && now - knob_at[i] < 900u;
        if (i) cv_rect(x, 8, 1, 48, INK);
        if (p == PR_NONE) continue;
        txc(x + 30, 3, &F13, n, hot ? CREAM : SAND);
        if (v >= 0 && !hot && tw(&F13, t) <= 26) { dial(x + 14, 19, v, c, hues()[i], INK3); txc(x + 30, 31, &F13, t, CREAM); }
        else if (v >= 0) { dial(x + 14, 13, v, c, hues()[i], INK3); cv_rect(x + 6, 40, 48, 18, INK2); if (tw(&F17, t) < 57) txc(x + 30, 43, &F17, t, hues()[i]); else { int32_t w = tw(&F13, t); if (w < 58) txc(x + 30, 45, &F13, t, hues()[i]); else txfit(x + 3, 45, 55, &F13, t, hues()[i]); } }
        else txc(x + 30, 28, &F17, t, hues()[i]);
    }
    cv_blit(0, CARD_Y);
}

static void speak(void)
{
    if (ann_on() && ann_where()) { char t[80], c[16]; put(t, S.name); cat(t, ". "); num(t, S.bpm); cat(t, " BPM. KEY "); cat(t, notename(S.key)); cat(t, " "); cat(t, SCALE[S.scale].n); cat(t, ". CHORD "); chordname(c, sounding()); cat(t, c); ann_say(t, 0, ANN_NOW); }
    ann_tick(plat_ms());
}
void app_frame(void)
{
    static uint32_t last_step, last_scene, last_sig, pop_was, hot_was, menu_was;
    uint32_t now, sig, i, hot = 0, mv;
    input(); speak(); now = plat_ms();
    if (est.playing && song_mode && S.sec != est.si) { S.sec = est.si; re_strip = 1; }
    if (est.playing && !song_mode && est.next == 255 && S.sec != est.si && now - sec_at > 150u) S.sec = est.si;
    sig = est.playing | (uint32_t)est.si << 2 | (uint32_t)est.ci << 5 | (uint32_t)est.next << 13 | (uint32_t)est.count << 21 | (uint32_t)est.held << 25 | (uint32_t)recording << 29;
    if (sig != last_sig) { last_sig = sig; re_top = re_strip = re_scene = 1; }
    if (est.step != last_step) { last_step = est.step; if (est.playing && !(est.step & 1u)) re_strip = 1; if (page == PG_BEAT || page == PG_ARP || page == PG_HOOK || page == PG_ARP2) re_scene = 1; }
    if ((now < pop.until) != (pop_was != 0u)) { pop_was = now < pop.until; re_scene = 1; }
    for (i = 0; i < 4u; i++) if (knob_at[i] && now - knob_at[i] < 900u) hot |= 1u << i;
    if (hot != hot_was) { hot_was = hot; re_cards = 1; }
    mv = menu >= 0 ? 1u + (menu_used || now - menu_at > 220u) : 0u; if (mv != menu_was) { menu_was = mv; re_scene = re_cards = 1; }
    if (changed || (dirty & 1u && now - dirty_at < 40u)) re_scene = re_cards = 1;
    if (page == PG_HOME && est.playing) {                      /* the sun beats with the kick: drawn when it has changed size */
        static uint32_t look_was; uint32_t look = (uint32_t)(est.pump * 6.0f) | (est.step >> 2 & 3u) << 4;
        if (look != look_was && now - last_scene > 32u) { look_was = look; re_scene = 1; }
    }
    if ((page == PG_LFO && now - last_scene > 60u) || (page == PG_GLO2 && now - last_scene > 400u)) re_scene = 1;
    batt_tick(now); lights(now);
    if (re_scene && now - last_scene > 24u) { re_scene = 0; last_scene = now; draw_scene(now); input(); }
    if (re_strip) { re_strip = 0; draw_strip(); }
    if (re_cards) { re_cards = 0; draw_cards(now); }
    if (re_top) { re_top = 0; draw_top(); }
    /* The song in hand is kept without asking, but only while the band rests: a flash write stops the sound for a moment. */
    if (dirty && !est.playing && !est.voices && !was_keys && now - dirty_at > 2500u) {
        if (dirty & 1u) plat_store_save(OBJ_NOW, &S, sizeof S);
        settings_save(); dirty = 0;
    }
}

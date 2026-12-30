/* NexChord FM1: chords, voicings and the Roll, which writes a whole song idea. Ports of the phone app's music.js,
 * gen.js and presets.js (tweak). Main loop only.
 * SPDX-License-Identifier: MIT */
#include "data.h"
#include "fastmath.h"

#define SONG_MAGIC 0x32584E46u                                 /* "FNX2" */
#define SONG_1_0 0x31584E46u                                   /* "FNX1": the same, with 1.0's longer lists of kits and styles */

static uint32_t rs = 0x9E3779B9u;
static uint32_t rnd32(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static float df(float a, float b) { return a + (b - a) * (float)(rnd32() >> 8) * (1.0f / 16777216.0f); }
static uint32_t di(uint32_t n) { return n ? (rnd32() >> 8) % n : 0u; }
static int dp(float x) { return df(0.0f, 1.0f) < x; }
static uint32_t pick(const lst_t *l) { return l->v[di(l->n)]; }
static uint8_t pct(float x) { return (uint8_t)(x < 0.0f ? 0.0f : x > 100.0f ? 100.0f : x + 0.5f); }
static int32_t m12(int32_t n) { return ((n % 12) + 12) % 12; }

/* ---- Chords ---- */
static int has_iv(uint32_t q, uint32_t iv) { uint32_t i; for (i = 0; i < QUAL[q].len; i++) if (QUAL[q].iv[i] == iv) return 1; return 0; }
static int bright(uint32_t sc) { uint32_t i; for (i = 0; i < 7; i++) if (SCALE[sc].s[i] == 4) return 1; return 0; }
static int in_scale(int32_t pc, uint32_t key, uint32_t sc) { uint32_t i; int32_t d = m12(pc - (int32_t)key); for (i = 0; i < 7; i++) if (SCALE[sc].s[i] == d) return 1; return 0; }
static chord_t mk(int32_t root, uint32_t q) { chord_t c; c.root = (uint8_t)m12(root); c.q = (uint8_t)q; c.len = 16; c.bass = 255; return c; }

static chord_t diatonic(uint32_t key, uint32_t sc, uint32_t deg, uint32_t size)
{
    const uint8_t *s = SCALE[sc].s;
    int32_t iv[5], base = s[deg % 7u] + 12 * (int32_t)(deg / 7u);
    uint32_t k, q;
    for (k = 0; k < size; k++) { uint32_t i = deg + 2u * k; iv[k] = s[i % 7u] + 12 * (int32_t)(i / 7u) - base; }
    for (q = 0; q < NQUAL; q++) {
        if (QUAL[q].len != size) continue;
        for (k = 0; k < size && QUAL[q].iv[k] == iv[k]; k++) { }
        if (k == size) return mk((int32_t)key + base, q);
    }
    return size > 3u ? diatonic(key, sc, deg, size - 1u) : mk((int32_t)key + base, Q_MAJ);   /* no everyday name: the smaller chord */
}
/* The black keys beside the chords change its colour; two together give the ones between. */
enum { CO_NONE, CO_FLIP, CO_7, CO_MAJ7, CO_9, CO_SUS, CO_6, CO_DIM, CO_AUG, CO_ADD9 };
static chord_t colour(chord_t c, uint32_t co, uint32_t key, uint32_t sc)
{
    int mn = has_iv(c.q, 3), dm = mn && has_iv(c.q, 6), dom = in_scale(c.root + 10, key, sc) && !in_scale(c.root + 11, key, sc);
    switch (co) {
    case CO_FLIP: c.q = mn ? Q_MAJ : Q_MIN; break;
    case CO_7: c.q = dm ? Q_M7B5 : mn ? Q_M7 : Q_X7; break;
    case CO_MAJ7: c.q = mn ? Q_MM7 : Q_MAJ7; break;
    case CO_9: c.q = dm ? Q_M9B5 : mn ? Q_M9 : dom ? Q_X9 : Q_MAJ9; break;
    case CO_SUS: c.q = Q_SUS4; break;
    case CO_6: c.q = mn ? Q_M6 : Q_X6; break;
    case CO_DIM: c.q = Q_DIM; break;
    case CO_AUG: c.q = Q_AUG; break;
    case CO_ADD9: c.q = mn ? Q_MADD9 : Q_ADD9; break;
    default: break;
    }
    return c;
}

static void sortb(uint8_t *v, uint32_t n) { uint32_t i, j; for (i = 1; i < n; i++) { uint8_t x = v[i]; for (j = i; j && v[j - 1] > x; j--) v[j] = v[j - 1]; v[j] = x; } }
/* Notes for a chord, close to the ones before it. dial: whole steps of the voicing dial, up or down. */
static uint32_t voicing(chord_t c, int32_t dial, uint32_t spread, const uint8_t *prev, uint32_t np, uint8_t *out)
{
    uint8_t pc[6], best[6], v[6];
    uint32_t n = 0, i, k, r, o;
    float cost = 1e9f;
    for (i = 0; i < QUAL[c.q].len; i++) {
        uint8_t x = (uint8_t)m12(c.root + QUAL[c.q].iv[i]);
        if (QUAL[c.q].len == 6 && QUAL[c.q].iv[i] == 7) continue;   /* six notes: the fifth is the one not missed */
        for (k = 0; k < n && pc[k] != x; k++) { }
        if (k == n) pc[n++] = x;
    }
    sortb(pc, n);
    for (r = 0; r < n; r++)
        for (o = 4; o <= 5; o++) {
            int32_t last = -1, sum = 0;
            float m, f;
            for (k = 0; k < n; k++) { int32_t p = pc[(r + k) % n] + 12 * (int32_t)o; while (p <= last) p += 12; v[k] = (uint8_t)p; last = p; sum += p; }
            m = (float)sum / (float)n; f = fm_fabsf(m - 62.0f) * (np ? 0.35f : 1.0f);
            if (np) for (k = 0; k < n; k++) { int32_t d = 99, e; for (i = 0; i < np; i++) { e = (int32_t)v[k] - prev[i]; if (e < 0) e = -e; if (e < d) d = e; } f += (float)d / (float)n * 2.0f; }
            else if (pc[r] != c.root) f += 1.5f;
            if (n > 1u && v[1] - v[0] == 1) f += 1.5f;
            if (f < cost) { cost = f; for (k = 0; k < n; k++) best[k] = v[k]; }
        }
    if (spread >= 1u && n >= 3u) best[n - 2u] = (uint8_t)(best[n - 2u] - 12);
    if (spread >= 2u && n >= 3u) { if (n == 3u) best[0] = (uint8_t)(best[0] - 12); best[n - 1u] = (uint8_t)(best[n - 1u] + 12); }
    sortb(best, n);
    for (; dial > 0; dial--) { best[0] = (uint8_t)(best[0] + 12); sortb(best, n); }
    for (; dial < 0; dial++) { best[n - 1u] = (uint8_t)(best[n - 1u] - 12); sortb(best, n); }
    while (best[0] < 33) for (k = 0; k < n; k++) best[k] = (uint8_t)(best[k] + 12);
    while (best[n - 1u] > 100) for (k = 0; k < n; k++) best[k] = (uint8_t)(best[k] - 12);
    for (k = 0, i = 0; k < n; k++) if (!k || best[k] != best[k - 1u]) out[i++] = best[k];
    return i;
}
static uint8_t bass_note(chord_t c) { uint32_t p = c.bass == 255 ? c.root : c.bass; return (uint8_t)((p < 4u ? 36u : 24u) + p); }

/* The strings on the right: the chord's notes going up, or the whole scale from the key note. */
static uint8_t harp_note(chord_t c, uint32_t i, uint32_t scale_mode, uint32_t key, uint32_t sc)
{
    uint32_t p, n = 0, k;
    if (scale_mode) return (uint8_t)(60u + key - (key > 6u ? 12u : 0u) + SCALE[sc].s[i % 7u] + 12u * (i / 7u));
    for (p = 55; p < 120u; p++) {
        for (k = 0; k < QUAL[c.q].len && (uint32_t)m12(c.root + QUAL[c.q].iv[k]) != p % 12u; k++) { }
        if (k < QUAL[c.q].len && n++ == i) return (uint8_t)p;
    }
    return 119;
}

/* ---- Chains and hooks ---- */
static uint32_t sec_len(const section_t *s) { uint32_t i, n = 0; for (i = 0; i < s->nch; i++) n += s->ch[i].len; return n ? n : 64u; }
static chord_t chord_at(const section_t *s, uint32_t p) { uint32_t a = 0, i; for (i = 0; i < s->nch; i++) { if (p < a + s->ch[i].len) return s->ch[i]; a += s->ch[i].len; } return s->ch[0]; }

typedef struct { uint8_t f, t[5][2]; } next_t;                 /* where each scale degree likes to go, and how much */
static const uint8_t NX_MAJ[7][5][2] = {{{4,4},{5,3},{6,4},{2,2},{3,2}}, {{5,5},{4,1},{1,1},{3,1}}, {{6,5},{4,3},{2,1}}, {{1,3},{5,4},{6,2},{2,1},{3,2}}, {{1,3},{6,4},{4,2}}, {{4,5},{2,2},{5,2},{3,1},{1,1}}, {{1,1}}};
static const uint8_t NX_MIN[7][5][2] = {{{6,4},{4,3},{7,3},{3,1},{5,1}}, {{5,1}}, {{7,3},{6,3},{4,2}}, {{1,3},{5,2},{7,2},{6,2}}, {{1,4},{6,3},{4,1}}, {{7,4},{3,2},{4,2},{5,2},{1,1}}, {{1,3},{3,2},{6,3},{5,1}}};

/* chords into s; returns the progression's number, or 255 for a new walk */
static uint32_t roll_chain(section_t *s, const style_t *st, uint32_t key, uint32_t sc, float wild)
{
    chord_t cs[8];
    uint32_t n = 0, i, fits = 0, res = 255, col = dp(0.8f) ? st->col : di(3), len = 16, tot = 0;
    static const uint8_t LENS[8][4] = {{16,16,16,16},{16,16,16,16},{16,16,16,16},{24,8,24,8},{24,8,16,16},{12,20,12,20},{16,16,24,8},{8,8,8,8}};
    for (i = 0; i < NPROG; i++) if (PROG[i].sc == sc) fits++;
    if (fits && dp(sc < 2u ? 0.55f : 0.8f)) {
        uint32_t k = di(fits);
        for (i = 0; i < NPROG; i++) if (PROG[i].sc == sc && !k--) break;
        res = i; len = PROG[i].len;
        for (n = 0; n < PROG[res].cnt; n++) {
            if (PROG[res].c[n].deg < 7u && col) cs[n] = diatonic(key, sc, PROG[res].c[n].deg, col == 2u ? 5u : 4u);
            else cs[n] = mk((int32_t)key + PROG[res].c[n].root, PROG[res].c[n].q);
        }
    } else {
        const uint8_t (*T)[5][2] = bright(sc) ? NX_MAJ : NX_MIN;
        static const uint8_t S0[2][3] = {{6, 4, 6}, {4, 6, 2}};
        uint32_t d[4], w, k;
        d[0] = dp(0.6f) ? 1u : S0[bright(sc)][di(bright(sc) ? 3u : 2u)];
        for (i = 1; i < 4u; i++) {
            const uint8_t (*t)[2] = T[d[i - 1u] - 1u];
            for (k = 0, w = 0; k < 5u; k++) w += t[k][1];
            w = di(w);
            for (k = 0; k < 4u && w >= t[k][1]; k++) w -= t[k][1];
            d[i] = t[k][0];
        }
        if (d[3] == d[0]) d[3] = d[2] != 5u && d[0] != 5u && dp(0.5f) ? 5u : d[2] != 4u && d[0] != 4u ? 4u : 6u;
        for (n = 0; n < 4u; n++) cs[n] = diatonic(key, sc, d[n] - 1u, col == 2u ? 5u : col ? 4u : 3u);
        if (dp(0.15f + wild * 0.45f)) {                        /* one colour from outside the key now and then */
            static const uint8_t BR[6][2] = {{5, Q_M6}, {10, Q_X9}, {8, Q_MAJ7}, {4, Q_X7S9}, {2, Q_X9}, {3, Q_MAJ7}}, DK[4][2] = {{5, Q_X9}, {1, Q_MAJ7}, {7, Q_X7S9}, {10, Q_X9}};
            const uint8_t *x = bright(sc) ? BR[di(6)] : DK[di(4)];
            k = 1u + di(3);
            cs[k] = sc == 5u || sc == 6u ? mk((int32_t)key + 7, Q_X7) : mk((int32_t)key + x[0], x[1]);
        }
    }
    for (i = 0; i < n; i++) cs[i].len = (uint8_t)len;
    if (len == 16u && n == 4u) { const uint8_t *l = LENS[di(8)]; for (i = 0; i < 4u; i++) cs[i].len = l[i]; }
    else if (n == 2u) cs[0].len = cs[1].len = dp(0.5f) ? 32 : 16;
    for (i = 0; i < n; i++) { s->ch[i] = cs[i]; tot += cs[i].len; }
    if (tot == 32u && n <= 8u && dp(0.6f)) { for (i = 0; i < n; i++) s->ch[n + i] = cs[i]; n *= 2u; }   /* short loops go round twice */
    s->nch = (uint8_t)n;
    return res;
}

/* Every note belongs to the chord under it, or is a scale note that does not rub against it. */
static uint32_t fit_note(int32_t n, chord_t c, uint32_t key, uint32_t sc, int strong)
{
    int32_t k, j;
    for (k = 0; k < 7; k++)
        for (j = 0; j < 2; j++) {
            int32_t x = j ? n + k : n - k, p = m12(x), a;
            int me = 0, below = 0, above = 0;
            for (a = 0; a < QUAL[c.q].len; a++) { int32_t t = m12(c.root + QUAL[c.q].iv[a]); if (t == p) me = 1; if (t == m12(p - 1)) below = 1; if (t == m12(p + 1)) above = 1; }
            if (me || (!strong && in_scale(p, key, sc) && !below && !(above && !in_scale(p + 1, key, sc)))) return (uint32_t)x;
        }
    return (uint32_t)n;
}
static void refit(section_t *s, uint32_t key, uint32_t sc)
{
    uint32_t L = sec_len(s), i, m = 0;
    if (!s->nch) return;
    for (i = 0; i < s->nhook; i++) {
        hook_t h = s->hook[i];
        int32_t n = h.n;
        if (h.p >= L) continue;
        n = n > 88 ? n - 12 : n < 57 ? n + 12 : n;
        h.n = (uint8_t)fit_note(n, chord_at(s, h.p), key, sc, h.p % 8u == 0u || h.d >= 3u || i + 1u == s->nhook);
        if (h.d > L - h.p) h.d = (uint8_t)(L - h.p);
        s->hook[m++] = h;
    }
    s->nhook = (uint8_t)m;
}
typedef struct { uint8_t n; struct { uint8_t p, d; int8_t k; } e[12]; } motif_t;
static void motif(motif_t *m, const char *r)
{
    static const int8_t K0[5] = {0, 2, 4, 4, 7}, J[10] = {1, 1, -1, -1, 2, -2, 0, 0, 4, -3};
    int32_t k = K0[di(5)], turn = 0, i, j;
    m->n = 0;
    for (i = 0; i < 16 && r[i]; i++) {
        if (r[i] != 'x' || m->n >= 12) continue;
        if (m->n) { j = turn ? (turn > 0 ? -1 : 1) : J[di(10)]; turn = j > 2 || j < -2 ? j : 0; k += j; if (k > 9) k -= 3; if (k < -2) k += 3; }
        for (j = 1; r[i + j] == '-'; j++) { }
        m->e[m->n].p = (uint8_t)i; m->e[m->n].d = (uint8_t)j; m->e[m->n++].k = (int8_t)k;
    }
}
static void write_hook(section_t *s, uint32_t key, uint32_t sc, float dens, uint32_t lo)
{
    static const char FORM[5][5] = {"AAAB", "ABAB", "AABA", "ABAC", "AAB-"};
    uint32_t L = sec_len(s), bars = (L + 15u) / 16u, b, i, f = di(5);
    int32_t off = m12((int32_t)key - (int32_t)lo), base = (int32_t)lo + (off > 6 ? off - 12 : off);
    float rate = fm_clampf(dens + df(-0.2f, 0.2f), 0.0f, 1.0f);
    motif_t M[3];
    #define RP(x) RHY[clamp((int32_t)((x) * (float)(NRHY - 1) + df(-3.0f, 3.0f) + 0.5f), 0, NRHY - 1)]
    motif(&M[0], RP(rate));
    if (dp(0.5f)) motif(&M[1], RP(rate * 0.7f)); else { M[1] = M[0]; for (i = 0; i < M[1].n; i++) M[1].e[i].k = (int8_t)(7 - M[1].e[i].k / 2); }
    motif(&M[2], RHY[di(6)]);
    s->nhook = 0;
    for (b = 0; b < bars; b++) {
        char c = FORM[f][b & 3u];
        int32_t sh = dp(0.25f) ? (int32_t)di(3) - 1 : 0;
        const motif_t *m;
        if (sh == 0 && dp(0.08f)) sh = 2;
        if (c == '-') continue;
        m = &M[c - 'A'];
        for (i = 0; i < m->n; i++) {
            uint32_t p = b * 16u + m->e[i].p;
            int32_t k = m->e[i].k + sh, oct = k >= 0 ? k / 7 : -((6 - k) / 7);
            hook_t *h = &s->hook[s->nhook];
            if (p >= L || s->nhook >= MAXHOOK) continue;
            h->p = (uint8_t)p; h->d = m->e[i].d; h->v = p % 4u == 0u ? 86 : 68;
            h->n = (uint8_t)(base + 12 * oct + SCALE[sc].s[k - 7 * oct]);
            s->nhook++;
        }
    }
    refit(s, key, sc);
}
static float score_hook(const section_t *s)                    /* singable: small steps, a clear peak, some repeats, room to breathe */
{
    uint32_t i, n = s->nhook, same = 0, big = 0, tops = 0, uniq = 0, seen[4] = {0};
    int32_t lo = 127, hi = 0, d, r;
    float iv, t;
    if (n < 3u) return -9.0f;
    for (i = 0; i < n; i++) { int32_t x = s->hook[i].n; if (x < lo) lo = x; if (x > hi) hi = x; if (!(seen[x >> 5] >> (x & 31) & 1u)) { uniq++; seen[x >> 5] |= 1u << (x & 31); } if (i) { d = x - s->hook[i - 1u].n; if (!d) same++; if (d > 7 || d < -7) big++; } }
    for (i = 0; i < n; i++) if (s->hook[i].n == hi) tops++;
    iv = (float)(n - 1u); r = hi - lo; t = (float)same / iv - 0.45f;
    return (r >= 5 && r <= 16 ? 2.0f : r < 5 ? -1.5f : -1.0f) - (float)big / iv * 5.0f - (t > 0.0f ? t * 5.0f : 0.0f) + (tops <= 2u || tops <= n / 6u ? 1.0f : 0.0f)
         + (s->hook[n - 1u].p % 16u < 13u ? 0.6f : 0.0f) + fm_clampf((float)uniq / 5.0f, 0.0f, 1.0f);
}
static void roll_hook(section_t *s, uint32_t key, uint32_t sc, float dens, uint32_t lo)
{
    static section_t best;
    float bs = -99.0f;
    uint32_t i;
    for (i = 0; i < 14u; i++) { float x; write_hook(s, key, sc, dens, lo); x = score_hook(s) + df(0.0f, 0.8f); if (x > bs) { bs = x; best = *s; } }
    *s = best;
}

/* ---- Beats ---- */
static uint32_t bget(const uint8_t b[8][8], uint32_t r, uint32_t s) { return s & 1u ? b[r][s >> 1] >> 4 : b[r][s >> 1] & 15u; }
static void bset(uint8_t b[8][8], uint32_t r, uint32_t s, uint32_t v) { uint8_t *p = &b[r][s >> 1]; *p = (uint8_t)(s & 1u ? (*p & 15u) | v << 4 : (*p & 240u) | v); }
static int brow(const uint8_t b[8][8], uint32_t r) { uint32_t i; for (i = 0; i < 8u; i++) if (b[r][i]) return 1; return 0; }
static void bcopy_(uint8_t d[8][8], const uint8_t s[8][8]) { uint32_t i, j; for (i = 0; i < 8u; i++) for (j = 0; j < 8u; j++) d[i][j] = s[i][j]; }
static void bzero_(uint8_t d[8][8]) { uint32_t i, j; for (i = 0; i < 8u; i++) for (j = 0; j < 8u; j++) d[i][j] = 0; }
static int near_bpm(uint32_t b, uint32_t bpm) { int32_t a = (int32_t)b - (int32_t)bpm, c = 2 * (int32_t)b - (int32_t)bpm, d = (int32_t)b / 2 - (int32_t)bpm; return (a < 14 && a > -14) || (c < 14 && c > -14) || (d < 14 && d > -14); }

static void beat_variants(song_t *o)                           /* a lifted chorus, a stripped break, a drumless intro */
{
    uint32_t r, s;
    uint8_t (*g)[8] = o->s[0].beat, (*up)[8] = o->s[1].beat, (*br)[8] = o->s[2].beat, (*in)[8] = o->s[3].beat;
    int any = 0;
    for (r = 0; r < 8u; r++) any |= brow(g, r);
    bcopy_(up, g); bcopy_(br, g); bzero_(in);
    if (!any) return;
    if (!brow(g, 4)) for (s = 2; s < 16u; s += 4u) bset(up, 4, s, 2); else for (s = 0; s < 16u; s += 2u) if (!bget(up, 7, s)) bset(up, 7, s, 1);
    if (!brow(g, 2)) for (s = 0; s < 16u; s++) if (bget(g, 1, s) > 1u) bset(up, 2, s, bget(g, 1, s));
    for (r = 0; r < 3u; r++) for (s = 0; s < 16u; s++) bset(br, r, s, 0);
    for (s = 0; s < 16u; s++) bset(br, 4, s, 0);
    bset(br, 0, 0, 3);
    if (dp(0.6f)) { bset(br, 6, 4, 2); bset(br, 6, 12, 2); }
    for (s = 0; s < 16u; s++) { bset(in, 3, s, bget(g, 3, s) ? 1u : 0u); bset(in, 7, s, bget(g, 7, s)); }
}
static void roll_beat1(song_t *o, const style_t *st, float wild)
{
    uint32_t own = pick(&st->beats), r, s, n;
    uint8_t (*g)[8] = o->s[0].beat;
    if (own == 255u) { bzero_(g); o->kit = (uint8_t)pick(&st->kits); o->swing = 0; beat_variants(o); return; }
    bcopy_(g, BEAT[own].b);
    if (dp(wild * 0.6f)) {                             /* hats and percussion from another beat that moves at this speed */
        for (n = 0; n < 40u; n++) {
            uint32_t x = di(NBEAT);
            if (x == own || !near_bpm(BEAT[x].bpm, o->bpm) || BEAT[x].g != BEAT[own].g) continue;
            for (s = 0; s < 8u; s++) { g[3][s] = BEAT[x].b[3][s]; g[4][s] = BEAT[x].b[4][s]; g[6][s] = BEAT[x].b[6][s]; g[7][s] = BEAT[x].b[7][s]; }
            break;
        }
    }
    if (dp(0.45f)) { static const uint8_t R[3] = {1, 6, 7}; r = R[di(3)]; for (n = 1u + di(3); n--;) { s = di(16); if ((s & 3u) && !bget(g, r, s)) bset(g, r, s, 1); } }
    if (dp(wild * 0.4f) && brow(g, 3)) { static const uint8_t S[5] = {3, 7, 11, 14, 15}; bset(g, 3, S[di(5)], 4); }
    if (dp(0.3f)) { static const uint8_t S[4] = {7, 10, 11, 14}; s = S[di(4)]; if (!bget(g, 0, s)) bset(g, 0, s, 2); }
    o->kit = (uint8_t)(dp(0.75f) ? BEAT[own].kit : dp(1.0f - wild * 0.5f) ? pick(&st->kits) : di(NKIT));
    o->swing = BEAT[own].sw ? BEAT[own].sw : dp(0.2f) ? pct(df(10.0f, 30.0f)) : 0;
    beat_variants(o);
}

/* another beat than the one there was, if the style has one */
static void roll_beat(song_t *o, const style_t *st, float wild)
{
    uint8_t was[8][8];
    uint32_t t, r, k, d = 0;
    bcopy_(was, o->s[0].beat);
    for (t = 0; t < 12u && !d; t++) { roll_beat1(o, st, wild); for (r = 0; r < 8u; r++) for (k = 0; k < 8u; k++) d |= (uint32_t)(was[r][k] ^ o->s[0].beat[r][k]); }
}

/* ---- Sounds, groove, space ---- */
static uint32_t any_sound(uint32_t cats) { uint32_t i; for (;;) { i = di(NSOUND); if (cats >> SOUND[i].cat & 1u) return i; } }
#define CATS_HOOK 0x7C0u                                       /* Vox Chip Harp Bell Lead */
#define CATS_BASS 0x800u
#define CATS_CHORD 0x1FFu
#define CATS_PAD 0x045u                                        /* Pad Strings Vox */
static void macs(uint8_t *m, float a) { uint32_t i; for (i = 0; i < NMACRO; i++) m[i] = i == X_ATTACK ? 50 : pct(50.0f + df(-a, a) * 100.0f); }
static void roll_sounds(song_t *o, const style_t *st, float wild)
{
    float w = wild * 0.45f, a = 0.1f + wild * 0.22f;
    uint32_t t = 0;
    o->snd[0] = (uint8_t)(dp(w) ? any_sound(CATS_CHORD) : pick(&st->ch));
    o->snd[1] = (uint8_t)(dp(w) ? any_sound(CATS_BASS) : pick(&st->ba));
    do o->snd[2] = (uint8_t)(dp(w) || t > 6u ? any_sound(CATS_HOOK) : pick(&st->hp)); while (o->snd[2] == o->snd[0] && t++ < 12u);
    o->snd[3] = (uint8_t)(dp(0.35f + wild * 0.2f) ? dp(w) ? any_sound(CATS_PAD) : pick(&st->lay) : 255u);
    if (o->snd[3] == o->snd[0]) o->snd[3] = 255;
    o->vol[PART_LAYER] = pct(df(35.0f, 60.0f));
    macs(o->mac[0], a); macs(o->mac[1], a * 0.5f); macs(o->mac[2], a); macs(o->mac[3], a * 0.5f);
}
static uint32_t phrase_in(uint32_t st) { uint32_t i, n = 0; for (i = 0; i < NPHRASE; i++) if (PHRASE[i].st == st) n++; n = di(n); for (i = 0; i < NPHRASE; i++) if (PHRASE[i].st == st && !n--) return i; return 0; }
static void roll_groove(song_t *o, const style_t *st, float wild)
{
    uint32_t h = pick(&st->hands);
    o->spd = pct(df(20.0f, 60.0f)); o->dir = (uint8_t)di(3); o->rate = 4; o->aoct = 1; o->gate = 60; o->pat = PT_UP;
    if (wild > 0.4f && dp(wild * 0.35f)) h = 16u + PHRASE[di(NPHRASE)].st;
    if (h >= 16u) { o->mode = M_PHRASE; o->phrase = (uint8_t)phrase_in(h - 16u); } else o->mode = (uint8_t)h;
    if (h == M_ARP) { static const uint8_t R[5] = {2, 4, 4, 4, 3}, P[6] = {PT_UP, PT_UPDOWN, PT_CONV, PT_THUMB, PT_SKIP, PT_RANDOM}; o->rate = R[di(5)]; o->aoct = (uint8_t)(1u + di(3)); o->pat = P[di(6)]; o->gate = pct(df(30.0f, 80.0f)); }
    o->bass = (uint8_t)pick(&st->bm);
}
static void roll_space(song_t *o, const style_t *st, float wild)
{
    static const uint8_t T[6] = {2, 3, 3, 3, 4, 6};
    float a = 8.0f + wild * 20.0f;
    uint32_t i;
    for (i = 0; i < NFX; i++) o->fx[i] = st->fx[i];
    o->dtime = T[di(6)];
    o->fx[G_ECHO] = pct((float)o->fx[G_ECHO] + df(-a, a)); o->fx[G_VERB] = pct((float)o->fx[G_VERB] + df(-a, a)); o->fx[G_SIZE] = pct((float)o->fx[G_SIZE] + df(-a, a));
    o->fx[G_DRIVE] = pct((float)o->fx[G_DRIVE] + df(-a, a)); o->fx[G_PUMP] = pct((float)o->fx[G_PUMP] + df(-a, a));
    o->fx[G_FEED] = pct(fm_clampf((float)o->fx[G_FEED] + df(-10.0f, 10.0f), 0.0f, 72.0f));
    if (dp(wild * 0.25f)) o->fx[G_SHIM] = pct(df(15.0f, 40.0f));
    if (o->fx[G_CRUSH] < 5 && dp(wild * 0.15f)) o->fx[G_CRUSH] = pct(df(5.0f, 15.0f));
}

/* ---- A whole idea ---- */
enum { R_SOUND = 1, R_CHORDS = 2, R_GROOVE = 4, R_BEAT = 8, R_HOOK = 16, R_SPACE = 32, R_ALL = 63 };
static void song_blank(song_t *o)
{
    uint32_t i, j;
    uint8_t *b = (uint8_t *)o;
    for (i = 0; i < sizeof *o; i++) b[i] = 0;
    o->magic = SONG_MAGIC; o->bpm = 100; o->filter = 100; o->dial = 8; o->motion = o->space = 50; o->snd[3] = 255; o->aoct = 1; o->rate = 4; o->gate = 60; o->spd = 35; o->dtime = 3;
    for (i = 0; i < 4; i++) for (j = 0; j < NMACRO; j++) o->mac[i][j] = 50;
    for (i = 0; i < NPART; i++) o->vol[i] = 80;
}
static void roll(song_t *o, uint32_t style, uint32_t what, float wild)
{
    const style_t *st = &STYLE[style % NSTYLE], *mash = st;
    int whole = what == R_ALL, side = dp(0.5f);
    uint32_t i, oldkey = o->key;
    if (whole) {
        song_blank(o);
        o->style = (uint8_t)(style % NSTYLE); o->mash = 255; o->skin = st->skin;
        if (wild > 0.45f && dp((wild - 0.35f) * 0.9f)) { o->mash = (uint8_t)di(NSTYLE); if (o->mash == o->style) o->mash = 255; else mash = &STYLE[o->mash]; }
        { const char *a = W1[di(NW1)], *b = W2[di(NW2)]; char *d = o->name; for (i = 0; i < 11u && *a; i++) *d++ = *a++; *d++ = ' '; for (i = 0; i < 11u && *b; i++) *d++ = *b++; *d = 0; }
        o->bpm = (uint8_t)(st->bpm0 + di((uint32_t)(st->bpm1 - st->bpm0) + 1u)); o->key = (uint8_t)di(12); o->scale = (uint8_t)pick(&st->sc);
    }
    if (what & R_CHORDS) {
        uint32_t a = roll_chain(&o->s[0], st, o->key, o->scale, wild), b, t;
        for (t = 0; t < 8u; t++) { b = roll_chain(&o->s[1], st, o->key, o->scale, wild); if ((b != a || b == 255u) && o->s[1].ch[0].root != o->s[0].ch[0].root) break; }
        for (i = 0; i < MAXCH; i++) { o->s[2].ch[i] = o->s[dp(0.5f) ? 0 : 0].ch[i]; o->s[3].ch[i] = o->s[0].ch[i]; }
        o->s[2].nch = o->s[3].nch = o->s[0].nch;
        if (dp(0.5f)) { for (i = 0; i < MAXCH; i++) o->s[2].ch[i] = o->s[1].ch[i]; o->s[2].nch = o->s[1].nch; }
    }
    if (what & R_SOUND) roll_sounds(o, side ? st : mash, wild);
    if (what & R_GROOVE) roll_groove(o, side ? mash : st, wild);
    if (what & R_BEAT) roll_beat(o, side ? mash : st, wild);
    if (what & R_HOOK) {
        uint32_t c = SOUND[o->snd[2]].cat, lo = c == 10u || c == 6u || c == 2u || c == 5u || c == 1u ? 62u : 67u;   /* Lead Vox Strings Brass Keys sit lower */
        float dn = (float)st->dens * 0.01f;
        if (whole && dp(0.08f)) o->s[0].nhook = 0; else roll_hook(&o->s[0], o->key, o->scale, dn, lo);
        roll_hook(&o->s[1], o->key, o->scale, dn + 0.15f < 0.9f ? dn + 0.15f : 0.9f, lo);
        roll_hook(&o->s[2], o->key, o->scale, 0.1f, lo);
        o->s[3].nhook = 0;
        if (dp(0.5f)) { for (i = 0; i < MAXHOOK; i++) o->s[3].hook[i] = o->s[0].hook[i]; o->s[3].nhook = o->s[0].nhook; }
    } else if (what & R_CHORDS) for (i = 0; i < NSEC; i++) refit(&o->s[i], o->key, o->scale);
    if (what & R_SPACE) roll_space(o, side ? st : mash, wild);
    (void)oldkey;
}
/* The same song, a little different. Returns what changed, as R_ bits. */
static uint32_t twist(song_t *o)
{
    static const uint8_t W[5] = {R_CHORDS, R_BEAT, R_HOOK, R_SOUND, R_GROOVE};
    section_t *s = &o->s[o->sec & 3u];
    uint32_t a = di(5), b = (a + 1u + di(4)) % 5u, did = W[a] | W[b], n, i;
    if ((did & R_CHORDS) && s->nch) {
        static const uint8_t C[7] = {CO_7, CO_MAJ7, CO_9, CO_9, CO_SUS, CO_6, CO_6};
        i = di(s->nch); n = s->ch[i].len;
        s->ch[i] = dp(0.5f) ? colour(s->ch[i], C[di(7)], o->key, o->scale) : diatonic(o->key, o->scale, di(6), 4);
        s->ch[i].len = (uint8_t)n; refit(s, o->key, o->scale);
    }
    if (did & R_BEAT) { static const uint8_t R[6] = {0, 1, 3, 3, 6, 7}; for (n = 2u + di(2); n--;) { uint32_t r = R[di(6)], x = di(16); if (x & 3u) bset(s->beat, r, x, bget(s->beat, r, x) ? 0u : r == 3u && dp(0.4f) ? 4u : 1u + di(2)); } }
    if ((did & R_HOOK) && s->nhook) { static const int8_t J[5] = {-3, -2, 2, 3, 5}; for (n = s->nhook / 4u > 2u ? s->nhook / 4u : 2u; n--;) { i = di(s->nhook); s->hook[i].n = (uint8_t)(s->hook[i].n + J[di(5)]); } refit(s, o->key, o->scale); }
    if (did & R_SOUND) for (i = 0; i < 3u; i += 2u) { static const uint8_t M[5] = {X_TONE, X_BITE, X_MOTION, X_SPACE, X_FAT}; for (n = 0; n < 5u; n++) o->mac[i][M[n]] = pct((float)o->mac[i][M[n]] + df(-20.0f, 20.0f)); }
    if (did & R_GROOVE) { if (o->mode == M_PHRASE) o->phrase = (uint8_t)phrase_in(PHRASE[o->phrase].st); else if (o->mode == M_ARP) o->pat = (uint8_t)di(NPAT); else o->spd = pct(df(10.0f, 90.0f)); }
    return did;
}

/* ---- From the song to what the engine plays ---- */
static uint8_t uni_cap = 3;
static float xm(uint32_t v) { return ((float)v - 50.0f) * 0.02f; }
static void patch_make(patch_t *q, uint32_t snd, const uint8_t *m, uint32_t motion, uint32_t space)
{
    const patch_t *p = &SOUND[snd % NSOUND].p;
    float tone = xm(m[X_TONE]), bite = xm(m[X_BITE]), at = xm(m[X_ATTACK]), rl = xm(m[X_RELEASE]), fat = xm(m[X_FAT]), mo = fm_clampf(xm(m[X_MOTION]) + xm(motion), -1.0f, 1.2f), sp = fm_clampf(xm(m[X_SPACE]) + xm(space), -1.2f, 1.2f), gr = xm(m[X_GRIT]), x;
    patch_t t = *p;
    if (tone != 0.0f) t.cut = fm_clampf((p->cut < 9000.0f ? p->cut : 9000.0f) * fm_exp2f(tone * 3.5f), 80.0f, 20000.0f);
    if (p->eng == E_PD) { t.pre = p->pre * fm_exp2f(bite * 1.2f); t.pr = 1.0f + (p->pr - 1.0f) * fm_exp2f(tone * 0.8f); }
    if (p->fold > 0.0f) t.fold = p->fold * fm_exp2f(bite * 1.2f);
    if (p->eng == E_REED) t.bark = fm_clampf(p->bark * fm_exp2f(tone * 0.9f), 0.1f, 6.0f);
    if (p->eng == E_KS) t.brt = fm_clampf(p->brt * fm_exp2f(tone * 1.2f), 0.05f, 1.0f);
    if (p->eng == E_FM) { t.i1 = p->i1 * fm_exp2f(bite * 1.4f); t.i2 = p->i2 * fm_exp2f(bite * 1.4f); }
    t.res = fm_clampf(p->res + bite * 0.45f * (bite > 0.0f ? 1.4f : 0.8f), 0.0f, 0.95f);
    t.a = at > 0.0f ? p->a + at * at * 1.5f : p->a * fm_exp2f(at * 5.0f); if (t.a < 0.001f) t.a = 0.001f;
    t.r = p->r * fm_exp2f(rl * 3.0f); if (t.r < 0.03f) t.r = 0.03f;
    if (p->s < 0.05f) t.d = p->d * fm_exp2f(rl * 1.5f);
    if (p->eng != E_FM && p->eng != E_KS && p->eng != E_REED && fat > 0.05f) { uint32_t u = fat > 0.5f ? 5u : 3u; if (u > t.uni) t.uni = (uint8_t)u; }
    if (t.uni > uni_cap) t.uni = uni_cap;
    t.det = p->det * fm_exp2f(fat * 1.6f); t.ch = fm_clampf(p->ch + fat * 0.6f, 0.0f, 1.0f);
    if (mo > 0.0f) { t.lf = p->lf + mo * 1.6f; t.lp = p->lp + mo * 12.0f; t.lr = p->lr * (1.0f + mo * 0.4f); }
    else { x = 1.0f + mo; if (x < 0.0f) x = 0.0f; t.lf = p->lf * x; t.lp = p->lp * x; t.la = p->la * x; }
    x = fm_exp2f(sp * 2.2f); t.rv = fm_clampf(p->rv * x + (sp > 0.0f ? sp * 0.2f : 0.0f), 0.0f, 1.2f); t.dl = fm_clampf(p->dl * x, 0.0f, 1.0f);
    t.drv = fm_clampf(p->drv + gr * (gr > 0.0f ? 1.2f : p->drv), 0.0f, 1.5f); if (t.drv > 0.05f && t.cut >= 17000.0f) t.cut = 16000.0f;
    eng_cook(&t); *q = t;
}
static void bank_sounds(bank_t *b, const song_t *o)
{
    static const uint8_t flat[NMACRO] = {50, 50, 50, 50, 50, 50, 50, 50};
    uint32_t i;
    (void)flat;
    for (i = 0; i < 3u; i++) patch_make(&b->p[i], o->snd[i], o->mac[i], i == 1u ? 50u : o->motion, i == 1u ? 50u : o->space);
    if (o->snd[3] < NSOUND) patch_make(&b->p[3], o->snd[3], o->mac[3], o->motion, o->space);
    b->layer = o->snd[3] < NSOUND;
}
static void bank_mix(bank_t *b, const song_t *o)
{
    uint32_t i;
    for (i = 0; i < NPART; i++) { float v = (float)o->vol[i] * 0.01f; b->vol[i] = o->mute >> i & 1u ? 0.0f : v * v * 1.6f; }
    b->vol[PART_LAYER] = b->vol[PART_CHORD] * (float)o->vol[PART_LAYER] * 0.01f;
    for (i = 0; i < NFX; i++) b->fx[i] = (float)o->fx[i] * 0.01f;
    b->filter = ((float)o->filter - 100.0f) * 0.01f; b->bpm = (float)o->bpm; b->swing = (float)o->swing * 0.01f; b->spd = (float)o->spd * 0.01f; b->gate = (float)o->gate * 0.01f;
    b->dtime = (float)o->dtime; b->dir = o->dir; b->rate = o->rate; b->aoct = o->aoct ? o->aoct : 1; b->pat = o->pat; b->kit = o->kit < NKIT ? o->kit : 0; b->bass = o->bass;
    b->phc = PHRASE[o->phrase % NPHRASE].c; b->phb = PHRASE[o->phrase % NPHRASE].b; b->mode = o->mode;
}
static void bank_section(bank_t *b, const song_t *o, uint32_t k)
{
    const section_t *s = &o->s[k];
    esec_t *e = &b->s[k];
    uint32_t i, np = 0;
    uint8_t prev[6];
    for (i = 0; i < s->nch; i++) {
        vchord_t v;
        uint32_t j;
        v.n = (uint8_t)voicing(s->ch[i], (int32_t)o->dial - 8, o->spread, prev, np, v.note);
        /* the dial moves the whole voicing, so the next chord follows the undialled one: near enough, and it stays put */
        np = voicing(s->ch[i], 0, o->spread, prev, np, prev);
        for (j = v.n; j < 6u; j++) v.note[j] = 0;
        v.bass = bass_note(s->ch[i]); v.len = s->ch[i].len; v.idx = (uint8_t)i;
        e->ch[i] = v;
    }
    e->nch = s->nch; e->len = (uint8_t)sec_len(s);
    bcopy_(e->beat, s->beat); e->drums = (uint8_t)(brow(s->beat, 0) || brow(s->beat, 1));
    e->nhook = 0; for (i = 0; i < s->nhook; i++) e->hook[i] = s->hook[i]; e->nhook = s->nhook;
}
static void bank_all(bank_t *b, const song_t *o) { uint32_t k; bank_sounds(b, o); bank_mix(b, o); for (k = 0; k < NSEC; k++) bank_section(b, o, k); }
static void song_from_1_0(song_t *o)
{
    if (o->magic != SONG_1_0 || o->kit >= sizeof KIT_1_0 || o->style >= sizeof STYLE_1_0) return;
    o->kit = KIT_1_0[o->kit]; o->style = STYLE_1_0[o->style]; o->mash = 255; o->magic = SONG_MAGIC;
}
static int song_ok(const song_t *o)                            /* a saved song that could not harm: every index in range */
{
    uint32_t i, k;
    if (o->magic != SONG_MAGIC || o->key > 11 || o->scale >= NSCALE || o->bpm < 30 || o->kit >= NKIT || o->style >= NSTYLE || o->skin >= NSKIN || o->mode >= NMODE || o->bass >= NBASS || o->phrase >= NPHRASE || o->rate > 6 || o->pat >= NPAT || o->dial > 16 || !o->dtime) return 0;
    for (i = 0; i < 3u; i++) if (o->snd[i] >= NSOUND) return 0;
    for (k = 0; k < NSEC; k++) {
        const section_t *s = &o->s[k];
        if (s->nch > MAXCH || s->nhook > MAXHOOK || sec_len(s) > 255u) return 0;
        for (i = 0; i < s->nch; i++) if (s->ch[i].root > 11 || s->ch[i].q >= NQUAL || !s->ch[i].len) return 0;
    }
    return 1;
}

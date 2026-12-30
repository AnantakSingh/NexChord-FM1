/* NexChord FM1: the sound engine. A port of the phone app's Engine (app/js/engine.js) to the FM-1's chip: the
 * sequencer, the voices, live-synthesised drums, chorus, tape echo, plate reverb and the master chain. All of it runs
 * in the audio interrupt, in slices of NB samples.
 * SPDX-License-Identifier: MIT */
#include "voice.h"

estat_t est;
volatile uint8_t eng_song_mode, eng_trans = 1, eng_fills = 1, eng_metro, eng_rec_hush;
volatile float eng_human = 0.15f;
const kit_t *eng_kits;

static voice_t V[NV];
static bus_t o;
static bank_t banks[3];
static bank_t *B = &banks[0], *volatile nextB;
static uint32_t now, vage;
static float pumpE, pg = 1.0f;

/* ---- Commands from the main loop: one writer, one reader ---- */
#define CQ 64
static ecmd_t cq[CQ];
static volatile uint32_t cw, cr;
int eng_cmd(const ecmd_t *c)
{
    uint32_t w = cw;
    if (w - cr >= CQ) return 0;
    cq[w % CQ] = *c;
    __asm__ volatile("" ::: "memory");
    cw = w + 1u;
    return 1;
}
bank_t *eng_bank(void) { return nextB ? nextB : B; }
static uint8_t bank_i;
/* neither playing nor waiting; one that waits is taken back and written again */
bank_t *eng_free_bank(void)
{
    uint32_t i;
    bank_t *b = nextB;
    nextB = 0;
    __asm__ volatile("" ::: "memory");
    if (b && b != B) return b;
    for (i = 1; i < 3; i++) { b = &banks[(bank_i + i) % 3u]; if (b != B) { bank_i = (uint8_t)((bank_i + i) % 3u); break; } }
    return b;
}
void eng_queue(bank_t *b, int at_bar)
{
    ecmd_t c = {0};
    __asm__ volatile("" ::: "memory");
    est.banked = 1; nextB = b;
    if (at_bar && est.playing) return;
    c.t = C_BANK; eng_cmd(&c);
}

/* ---- The sequencer's state ---- */
typedef struct { uint8_t n, bass, note[6]; float vel; uint8_t src; } cur_t;
static cur_t cur;                                              /* the chord sounding; n 0: none */
static uint8_t playing, user_held, dirF;
static int32_t si, ci = -1, next_sec = -1, oi;
static uint32_t arpI, sec_start, know;
static float clk, count_in, spb_s;                             /* clk: sixteenths since play */
static int32_t last_bass = -1;
static uint8_t fillI;
static const uint8_t ORDER[10] = {3, 0, 0, 1, 0, 0, 1, 2, 1, 1};
static const float RATE[7] = {4.0f, 8.0f / 3.0f, 2.0f, 4.0f / 3.0f, 1.0f, 2.0f / 3.0f, 0.5f};
/* last-beat fills: kick, snare, clap, hat, open, tom, rim, shaker; four steps each; 4 is a roll */
static const uint8_t FILL[6][8][4] = {
    {{2,0,0,0},{2,2,3,3},{0},{0,0,0,3},{1,0,1,0},{0,2,0,2},{0},{0}},
    {{2,0,0,0},{1,2,4,3},{0},{0},{0},{0},{0},{0}},
    {{2,0,0,2},{0},{2,0,2,3},{0},{0,0,2,0},{0},{0,2,0,2},{0}},
    {{0},{0,0,0,3},{0},{2,2,4,4},{0},{0},{0},{0}},
    {{2,0,2,0},{0,2,0,3},{0},{0},{0},{3,2,2,3},{0},{0}},
    {{2,2,0,0},{0,0,2,4},{0},{0},{0,0,0,2},{0},{2,0,0,0},{0}},
};
enum { S_USER, S_CHAIN, S_SEQ };

/* Things due soon: strummed notes, late drum hits. */
#define NPEND 40
static struct { uint32_t t; uint8_t kind, note, src, chord; float vel, dur; } pend[NPEND];   /* kind 0 free, 1 note, 2 drum */
static float crashE, riseN; static uint32_t rise0; static uint8_t rising;

static void drum_hit(uint32_t i, float vel);

static uint32_t samples(float s) { return (uint32_t)(s * SR); }

static void note_off(voice_t *v)
{
    v->timed = 0;
    if (v->held && !v->lay) eng_note_out(v->part, v->note, 0);
    voice_release(v);
}
static float spare(const voice_t *v)                           /* how little a voice would be missed */
{
    return (v->held ? 0.0f : 1e6f) + (v->part == PART_BASS ? 0.0f : 1000.0f) + (v->lay ? 700.0f : 0.0f) + (1.0f - v->env) * 500.0f + (float)(vage - v->age) * 0.5f;
}
static voice_t *alloc(void)
{
    voice_t *best = &V[0];
    float score = -1.0f;
    uint32_t i;
    for (i = 0; i < NV; i++) {
        float s;
        if (!V[i].on) return &V[i];
        s = spare(&V[i]);
        if (s > score) { score = s; best = &V[i]; }
    }
    if (best->held) note_off(best);
    return best;
}
/* When a block comes near its time (the platform says so), fewer voices may sound for a while: the ones least missed
 * fade out in a few milliseconds, instead of the whole sound breaking up. Two calm seconds give one back. */
static uint8_t vmax = NV;
static uint32_t calm = 99;                                     /* blocks since the last time */
void eng_overload(void)
{
    uint32_t n = est.voices < vmax ? est.voices : vmax;
    if (calm > 4u && n > 6u) vmax = (uint8_t)(n - 2u);         /* (the last cut needs a few blocks to be felt) */
    if (calm > 4u) calm = 0;
}
#define NSOFT 12u                                              /* above this, notes already let go fade out early */
static void shed(void)
{
    uint32_t i, n = 0;
    voice_t *best = 0;
    float score = -1.0f;
    for (i = 0; i < NV; i++) if (V[i].on && !V[i].fast) { float s = spare(&V[i]); n++; if (s > score) { score = s; best = &V[i]; } }
    if (best && (n > vmax || (n > NSOFT && !best->held))) { if (best->held) note_off(best); voice_kill(best); }
}
static voice_t *note(uint32_t part, uint32_t n, float vel, uint32_t src, float dur, float glide, uint32_t lay)   /* dur < 0: until released */
{
    voice_t *v;
    uint32_t i;
    if (n > 120u) return 0;
    for (i = 0; i < NV; i++) {
        voice_t *w = &V[i];
        if (w->on && !w->fast && w->part == part && w->note == n && w->lay == lay) { if (w->held) note_off(w); voice_kill(w); }
    }
    v = alloc();
    voice_start(v, &B->p[lay ? PART_LAYER : part], n, vel, part, src, glide);
    v->lay = (uint8_t)lay; v->age = ++vage;
    if (dur >= 0.0f) { v->timed = 1; v->off_at = now + samples(dur > 0.03f ? dur : 0.03f); }
    if (!lay) eng_note_out(part, n, (uint32_t)clampf(vel * 127.0f, 1.0f, 127.0f));
    if (part == PART_CHORD && B->layer && !lay) note(part, n, vel, src, dur, 0.0f, 1);
    return v;
}
static void release_part(uint32_t part, const uint8_t *keep, uint32_t nkeep, int soft)
{
    uint32_t i, k;
    for (i = 0; i < NV; i++) {
        voice_t *v = &V[i];
        if (!v->on || !v->held || v->part != part) continue;
        for (k = 0; k < nkeep && keep[k] != v->note; k++) { }
        if (k < nkeep) continue;
        if (soft) v->relmul = 0.55f;
        note_off(v);
    }
}
static void later(float sec, uint32_t kind, uint32_t n, float vel, float dur, uint32_t src, uint32_t chord)
{
    uint32_t i;
    for (i = 0; i < NPEND; i++)
        if (!pend[i].kind) {
            pend[i].t = now + samples(sec); pend[i].kind = (uint8_t)kind; pend[i].note = (uint8_t)n; pend[i].vel = vel;
            pend[i].dur = dur; pend[i].src = (uint8_t)src; pend[i].chord = (uint8_t)chord;
            return;
        }
}
static void drop_pend(void) { uint32_t i; for (i = 0; i < NPEND; i++) if (pend[i].chord) pend[i].kind = 0; }

static void bass_on(int32_t n, float vel, float dur)
{
    uint32_t i;
    float gl = B->p[PART_BASS].gl > 0.0f && last_bass >= 0 ? (float)last_bass : 0.0f;
    if (B->bass == B_OFF || n <= 0) return;
    for (i = 0; i < NV; i++) if (V[i].on && V[i].held && V[i].part == PART_BASS) { note_off(&V[i]); V[i].fast = 1; }
    last_bass = n;
    note(PART_BASS, (uint32_t)n, vel, cur.src, dur, gl, 0);
}

static void fire(const uint8_t *n, uint32_t cnt, float vel, float gap, uint32_t src, int rev)
{
    uint32_t i;
    for (i = 0; i < cnt; i++) {
        float v = clampf(vel * (1.0f + rnd() * eng_human * 0.3f) - (float)i * gap * 0.6f, 0.15f, 1.0f);
        uint32_t x = n[rev ? cnt - 1u - i : i];
        if (!i || gap < 0.001f) note(PART_CHORD, x, v, src, -1.0f, 0.0f, 0);
        else later((float)i * gap, 1, x, v, -1.0f, src, 1);
    }
}
static int phrase_bass(void) { return B->mode == M_PHRASE && B->phb && B->phb[0]; }

static void chord_on(const uint8_t *nn, uint32_t cnt, uint32_t bass, float vel, uint32_t src, int legato)
{
    uint32_t md = B->mode, i, k, m;
    int fresh = !cur.n, rhythmic = md == M_ARP || md == M_PHRASE;
    uint8_t add[24];
    if (cnt > 6) cnt = 6;
    drop_pend();
    cur.n = (uint8_t)cnt; for (i = 0; i < cnt; i++) cur.note[i] = nn[i];
    cur.bass = (uint8_t)bass; cur.vel = vel; cur.src = (uint8_t)src;
    if (fresh && !playing && (rhythmic || (B->bass != B_ROOT && B->bass != B_OFF))) clk = 0.0f;   /* the pattern starts on the touch */
    if (fresh) arpI = 0;
    if (B->bass == B_ROOT && !phrase_bass()) {
        int same = 0;
        if (legato && last_bass == (int32_t)bass) for (i = 0; i < NV; i++) if (V[i].on && V[i].held && V[i].part == PART_BASS) same = 1;
        if (!same) bass_on((int32_t)bass, 0.85f, -1.0f);
    }
    if (rhythmic) { release_part(PART_CHORD, 0, 0, 1); return; }
    if (legato && md == M_BLOCK) {                             /* notes in common hold on; only the new ones sound */
        m = 0;
        for (i = 0; i < cnt; i++) {
            for (k = 0; k < NV; k++) if (V[k].on && V[k].held && V[k].part == PART_CHORD && !V[k].lay && V[k].note == nn[i]) break;
            if (k == NV) add[m++] = nn[i];
        }
        release_part(PART_CHORD, nn, cnt, 1);
        fire(add, m, vel, 0.0f, src, 0);
        return;
    }
    release_part(PART_CHORD, 0, 0, 1);
    dirF ^= 1u;
    {
        int rev = B->dir == 1 || (B->dir == 2 && !dirF);
        switch (md) {
        case M_STRUM: fire(nn, cnt, vel, 0.006f + B->spd * 0.09f, src, rev); break;
        case M_STRUM2:
            for (i = 0; i < cnt; i++) { add[i] = nn[i]; add[i + cnt] = (uint8_t)(nn[i] + 12); }
            fire(add, cnt * 2u, vel, 0.005f + B->spd * 0.075f, src, rev);
            break;
        case M_SLOP:
            for (i = 0; i < cnt; i++) later(rnd01() * (0.02f + B->spd * 0.16f), 1, nn[i], clampf(vel * (0.75f + rnd() * 0.3f), 0.2f, 1.0f), -1.0f, src, 1);
            break;
        case M_HARP:
            for (i = 0; i < cnt * 4u; i++) { uint32_t x = nn[i % cnt] + 12u * (i / cnt); if (x < 100u) later((float)i * (0.018f + B->spd * 0.09f), 1, x, vel * (1.0f - (float)i * 0.02f), 0.5f, src, 1); }
            break;
        default: fire(nn, cnt, vel, 0.0f, src, 0); break;
        }
    }
}
static void chord_off(void) { drop_pend(); cur.n = 0; release_part(PART_CHORD, 0, 0, 0); release_part(PART_BASS, 0, 0, 0); }

static esec_t *sec(void) { return &B->s[si]; }
static void resume_chain(void)
{
    esec_t *s = sec();
    if (ci >= 0 && ci < s->nch) chord_on(s->ch[ci].note, s->ch[ci].n, s->ch[ci].bass, 0.8f, S_CHAIN, 0);
}
static void use_bank(void)
{
    if (!nextB) return;
    B = nextB; nextB = 0; ci = -1; est.banked = 0;
    if (cur.src == S_CHAIN) { chord_off(); if (!playing) cur.n = 0; }
}
static float clickE; static uint32_t clickP, clickD;
static void click(int hi) { clickE = 1.0f; clickP = 0; clickD = (uint32_t)((hi ? 1760.0f : 1175.0f) / SR * F32); }

static void play(int count)
{
    clk = 0.0f; ci = -1; playing = 1; oi = 0; sec_start = 0; know = 0;
    if (eng_song_mode) si = ORDER[0];
    count_in = count ? 16.0f : 0.0f;
    if (cur.n && cur.src == S_CHAIN) cur.n = 0;
}
static void stop(void)
{
    uint32_t i;
    playing = 0; count_in = 0.0f; rising = 0; ci = -1;
    for (i = 0; i < NPEND; i++) if (!pend[i].chord) pend[i].kind = 0;
    use_bank();
    for (i = 0; i < NV; i++) if (V[i].on && V[i].held && V[i].src != S_USER) note_off(&V[i]);
    if (cur.n && cur.src != S_USER) chord_off();
    next_sec = -1;
}

static uint32_t beat_at(const esec_t *s, uint32_t i, uint32_t st) { uint32_t b = s->beat[i][st >> 1]; return st & 1u ? b >> 4 : b & 15u; }
static int in_chord(int32_t n) { uint32_t i; for (i = 0; i < cur.n; i++) if (cur.note[i] % 12u == (uint32_t)(n + 120) % 12u) return 1; return 0; }
static uint32_t nearest(uint32_t n)
{
    int32_t d;
    for (d = 0; d < 7; d++) { if (in_chord((int32_t)n - d)) return n - (uint32_t)d; if (in_chord((int32_t)n + d)) return n + (uint32_t)d; }
    return n;
}

static void bass_step(uint32_t s)
{
    static const int8_t GR[16] = {0, -1, -1, 0, -1, -1, 0, -1, -1, -1, 12, 0, -1, -1, 7, -1};
    static const float GD[16] = {2.6f, 0, 0, 0.8f, 0, 0, 1.7f, 0, 0, 0, 0.9f, 1.6f, 0, 0, 1.4f, 0};
    static const int8_t WK[4] = {0, 7, 12, 7};
    int32_t b = cur.bass;
    uint32_t i;
    switch (B->bass) {
    case B_PULSE: if (!(s & 1u)) bass_on(b, s & 3u ? 0.7f : 0.9f, spb_s * 1.6f); break;
    case B_OCTAVE: if (!(s & 1u)) bass_on(b + (s & 3u ? 12 : 0), 0.85f, spb_s * 1.5f); break;
    case B_OFFBEAT: if ((s & 3u) == 2u) bass_on(b, 0.9f, spb_s * 1.8f); break;
    case B_GROOVE: if (GR[s] >= 0) bass_on(b + GR[s], s ? 0.75f : 0.95f, spb_s * GD[s]); break;
    case B_WALK: if (!(s & 3u)) bass_on(b + WK[s >> 2], 0.85f, spb_s * 3.6f); break;
    case B_KICK: for (i = 0; i < 16u && !beat_at(sec(), 0, i); i++) { } if (i < 16u ? beat_at(sec(), 0, s) != 0 : s == 0) bass_on(b, 0.95f, spb_s * 2.5f); break;
    default: break;
    }
}
static uint32_t slen(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }
static uint32_t run(const char *s, uint32_t len, uint32_t i) { uint32_t n = 1; while (n < len && s[(i + n) % len] == '-') n++; return n; }

static void phrase_step(uint32_t k)
{
    const char *f = B->phc;
    uint32_t len, i, q;
    if (f && (len = slen(f)) != 0u) {
        char c = f[i = k % len];
        if (c != '.' && c != '-') {
            float dur = spb_s * ((float)run(f, len, i) - 0.35f), v = cur.vel;
            if (c == 'x' || c == 'X') for (q = 0; q < cur.n; q++) note(PART_CHORD, cur.note[q], c == 'X' ? clampf(v * 1.15f, 0.0f, 1.0f) : v * 0.75f, cur.src, dur, 0.0f, 0);
            else if (c == 'u' || c == 'd') for (q = 0; q < cur.n; q++) {
                uint32_t n = cur.note[c == 'u' ? q : cur.n - 1u - q]; float w = v * (c == 'd' ? 0.75f : 0.95f);
                if (q) later((float)q * 0.016f, 1, n, w, dur, cur.src, 1); else note(PART_CHORD, n, w, cur.src, dur, 0.0f, 0);
            } else { q = (uint32_t)(c - '1'); note(PART_CHORD, cur.note[q % cur.n] + 12u * (q / cur.n), clampf(v * 1.2f, 0.0f, 1.0f), cur.src, dur, 0.0f, 0); }
        }
    }
    f = B->phb;
    if (f && (len = slen(f)) != 0u) {
        char c = f[i = k % len];
        if (c != '.' && c != '-') bass_on(cur.bass + (c == 'o' || c == 'O' ? 12 : c == '5' ? 7 : c == '7' ? 10 : 0), c == 'R' || c == 'O' ? 1.0f : 0.8f, spb_s * ((float)run(f, len, i) - 0.25f));
    }
}

static void arp_step(uint32_t j, float len)
{
    uint32_t L = cur.n * B->aoct, i = arpI++, k, c, q, p;
    float dur = len * spb_s * (0.15f + B->gate * 1.5f), vel = cur.vel * (j & 3u ? 0.78f : 1.0f) * 1.2f;
    if (!L) return;
    k = i % L;
    switch (B->pat) {
    case PT_DOWN: k = L - 1u - k; break;
    case PT_UPDOWN: c = L > 1u ? 2u * L - 2u : 1u; q = i % c; k = q < L ? q : c - q; break;
    case PT_RANDOM: k = (uint32_t)(rnd01() * (float)L) % L; break;
    case PT_CONV: q = k; k = q & 1u ? L - 1u - (q >> 1) : q >> 1; break;
    case PT_THUMB: k = i & 1u ? 1u + ((i >> 1) % (L > 1u ? L - 1u : 1u)) : 0u; k %= L; break;
    case PT_SKIP: { static const uint8_t S[4] = {0, 2, 1, 3}; k = (S[i & 3u] + ((i >> 2) * 2u) % (L > 4u ? L - 3u : 1u)) % L; break; }
    default: break;
    }
    p = cur.note[k % cur.n] + 12u * (k / cur.n);
    note(PART_CHORD, p, clampf(vel, 0.0f, 1.0f), cur.src, dur, 0.0f, 0);
}

static void step(uint32_t k)
{
    uint32_t s = k & 15u, i, q, a;
    know = k;
    if (playing) {
        esec_t *S;
        if (!s && k && nextB) use_bank();
        if (eng_metro && !(k & 3u)) click(s == 0);
        if (!s && next_sec >= 0 && k) { si = next_sec; next_sec = -1; sec_start = k; ci = -1; if (eng_trans) crashE = 1.0f; }
        if (!k) sec_start = 0;
        if (k - sec_start >= sec()->len) {
            sec_start = k; ci = -1;
            if (eng_song_mode) { oi = (oi + 1) % 10; if (eng_trans && si != ORDER[oi]) crashE = 1.0f; si = ORDER[oi]; }
        }
        S = sec(); q = k - sec_start;
        if (eng_trans && eng_song_mode && S->len - q == 16u && ORDER[(oi + 1) % 10] != si) { rising = 1; rise0 = now; riseN = 16.0f * spb_s * SR; }
        if (S->nch) {
            for (a = 0, i = 0; i < S->nch && q >= a + S->ch[i].len; i++) a += S->ch[i].len;
            if ((int32_t)i != ci && i < S->nch) { ci = (int32_t)i; if (!user_held) chord_on(S->ch[i].note, S->ch[i].n, S->ch[i].bass, 0.8f, S_CHAIN, 0); }
        }
        for (i = 0; i < S->nhook; i++) {
            hook_t *h = &S->hook[i];
            if (h->p != q) continue;
            note(PART_LEAD, user_held && cur.n ? nearest(h->n) : h->n, clampf((float)h->v * (1.35f / 100.0f) * (1.0f + rnd() * eng_human * 0.3f), 0.15f, 1.35f), S_SEQ, (float)h->d * spb_s * 0.94f, 0.0f, 0);
        }
        if (!s) fillI = (uint8_t)((uint32_t)(rnd01() * 6.0f) % 6u);
        for (i = 0; i < 8u; i++) {
            uint32_t v = beat_at(S, i, s);
            if (eng_fills && ((k >> 4) & 3u) == 3u && s >= 12u && S->drums && FILL[fillI][i][s - 12u] > v) v = FILL[fillI][i][s - 12u];
            if (v >= 4u) { drum_hit(i, 0.5f); later(spb_s / 3.0f, 2, i, 0.66f, 0.0f, S_SEQ, 0); later(spb_s * 2.0f / 3.0f, 2, i, 0.82f, 0.0f, S_SEQ, 0); }
            else if (v) {
                float vel = (v == 1u ? 0.38f : v == 2u ? 0.75f : 1.0f) * (1.0f + rnd() * eng_human * 0.35f), d = rnd01() * eng_human * 0.012f;
                if (d < 0.0015f || !i) drum_hit(i, vel); else later(d, 2, i, vel, 0.0f, S_SEQ, 0);
            }
        }
    }
    if (!cur.n) return;
    if (B->mode == M_PHRASE) phrase_step(k);
    if (B->bass != B_ROOT && B->bass != B_OFF && !phrase_bass()) bass_step(s);
}

static void advance(void)
{
    float inc = ((float)NB / SR) / spb_s, p0 = clk, p1, sw = B->swing * 0.62f, len, t;
    int32_t k, j;
    if (count_in > 0.0f) {
        float c0 = 16.0f - count_in;
        count_in -= inc;
        if ((int32_t)(c0 * 0.25f - 1e-6f + 1.0f) != (int32_t)((c0 + inc) * 0.25f - 1e-6f + 1.0f) || c0 == 0.0f) if (count_in > 0.01f) click(c0 == 0.0f);
        if (count_in > 0.0f) return;
        count_in = 0.0f;
    }
    p1 = p0 + inc;
    k = (int32_t)p0 - 1; if (k < 0) k = 0;
    for (; (float)k <= p1; k++) { t = (float)k + (k & 1 ? sw : 0.0f); if (t >= p0 && t < p1) step((uint32_t)k); }
    if (cur.n && B->mode == M_ARP) {
        len = RATE[B->rate % 7u];
        j = (int32_t)(p0 / len) - 1; if (j < 0) j = 0;
        for (; (float)j * len < p1; j++) { t = (float)j * len + (B->rate == 4u && (j & 1) ? sw : 0.0f); if (t >= p0 && t < p1) arp_step((uint32_t)j, len); }
    }
    clk = p1;
    if (clk > 61440.0f && !((uint32_t)clk & 15u)) {            /* long sessions: keep the clock's fraction exact */
        uint32_t back = 61440u - 64u * 16u;
        if (sec_start >= back) { clk -= (float)back; sec_start -= back; }
    }
}

/* ---- Drums, made as they play: the app's recipes, one voice a drum ---- */
typedef struct {
    uint8_t on; float t, vel, a[8]; uint32_t p[6]; float z[6];
} drum_t;
static drum_t D[8];
static float kL[NB], kR[NB], lofi[2]; static uint32_t lofin;
static float hatchoke = 1.0f;
static const float DPAN[8] = {0, 0, 0, 0.18f, 0.18f, -0.3f, 0.32f, -0.25f}, DREV[8] = {0, 0.16f, 0.2f, 0.03f, 0.05f, 0.12f, 0.2f, 0.08f};
typedef struct { uint8_t n; float f[3], d[3], a[3]; } rim_t;
static const rim_t RIM[9] = {
    {2, {1700, 480}, {0.03f, 0.03f}, {0.7f, 0.8f}}, {1, {2450}, {0.07f}, {1}}, {2, {540, 800}, {0.28f, 0.28f}, {0.6f, 0.6f}},
    {1, {1900}, {0.02f}, {0.4f}}, {1, {1318}, {0.09f}, {0.7f}}, {2, {1050, 1630}, {0.045f, 0.03f}, {0.8f, 0.4f}},
    {2, {330, 505}, {0.16f, 0.05f}, {0.8f, 0.3f}}, {3, {2960, 4460, 6120}, {0.4f, 0.3f, 0.2f}, {0.3f, 0.25f, 0.15f}}, {1, {900}, {0.1f}, {0.7f}},
};
static void drum_hit(uint32_t i, float vel)
{
    drum_t *d = &D[i & 7u];
    uint32_t k;
    if (vel < 0.02f) return;
    if (i == 3u) { D[4].on = 0; }                              /* the hats share one pair of cymbals */
    if (i == 4u) { D[3].on = 0; }
    d->on = 1; d->t = 0.0f; d->vel = vel > 1.2f ? 1.2f : vel;
    for (k = 0; k < 8; k++) d->a[k] = 1.0f;
    for (k = 0; k < 6; k++) { d->z[k] = 0.0f; if (i != 3u && i != 4u) d->p[k] = 0; }
    if (!i) pumpE = 1.0f;
    est.hits |= 1u << i;
    eng_note_out(PART_DRUMS, i, (uint32_t)clampf(vel * 127.0f, 1.0f, 127.0f));
}
static inline float ek(float tau) { return fm_expf(-1.0f / (tau * SR)); }          /* per-sample decay */
static inline float hpc(float f) { return 1.0f - fm_expf(-6.2831853f * f / SR); }

static PLAT_RAM_CODE void drums(void)
{
    const kit_t *K = &eng_kits[B->kit];
    const float *G = DRUM_GAIN[B->kit];
    float g0 = o.pg[PART_DRUMS] * 0.64f, x, y, b[NB];
    uint32_t i, n;
    for (i = 0; i < NB; i++) kL[i] = kR[i] = 0.0f;
    for (n = 0; n < 8; n++) {
        drum_t *d = &D[n];
        float *a = d->a, *z = d->z, gl, gr, rv, end;
        uint32_t *p = d->p;
        if (!d->on) continue;
        switch (n) {
        case 0: {
            float ka = r_ek(K->k[2]), kb = r_ek(0.004f), kc = r_ek(K->k[3] * 0.3f), kd = r_ek(0.0025f), dr = 1.0f + K->k[4] * 2.4f, at = d->t * 2500.0f, da = 2500.0f / SR;
            for (i = 0; i < NB; i++) {
                p[0] += (uint32_t)((K->k[0] + K->k[1] * a[0] + K->k[1] * 1.6f * a[1]) * (F32 / SR));
                x = sat((sinq(p[0]) * a[2] + (a[3] > 0.001f ? rnd() * K->k[5] * a[3] : 0.0f)) * dr);
                a[0] *= ka; a[1] *= kb; a[2] *= kc; a[3] *= kd;
                b[i] = x * (at < 1.0f ? at : 1.0f); at += da;
            }
            end = K->k[3] * 1.6f; if (end > 1.3f) end = 1.3f;
            break; }
        case 1: {
            float ka = r_ek(0.008f), kc = r_ek(K->s[2] * 0.45f), kn = r_ek(K->s[3] * 0.48f), kr = r_ek(0.09f), h = r_hpc(K->s[4]);
            uint32_t d2 = (uint32_t)(K->s[0] * 1.78f * (F32 / SR)), d3 = (uint32_t)(K->s[0] * 1.78f * 2.3f * (F32 / SR));
            for (i = 0; i < NB; i++) {
                p[0] += (uint32_t)(K->s[0] * (1.0f + 0.6f * a[0]) * (F32 / SR)); p[1] += d2; p[2] += d3;
                x = rnd() * a[2]; z[0] += (x - z[0]) * h; y = x - z[0]; z[1] += (y - z[1]) * h; y -= z[1];
                x = (sint(p[0]) * 0.8f + sint(p[1]) * 0.35f) * a[1] * 1.2f + y * K->s[1] * 1.9f + K->s[5] * sint(p[2]) * a[3];
                a[0] *= ka; a[1] *= kc; a[2] *= kn; a[3] *= kr;
                b[i] = sat(x);
            }
            end = 0.45f; break; }
        case 2: {
            float kb = r_ek(0.0045f), kc = r_ek(K->cd * 0.48f), h = r_hpc(550.0f), g = 0.08932f, k = 1.0f / 1.1f, a1 = 1.0f / (1.0f + g * (g + k)), t = d->t;
            for (i = 0; i < NB; i++) {
                float v1, v3;
                if (t >= 0.011f && a[2] > 0.5f) { a[2] = 0.0f; a[0] = 1.0f; }
                if (t >= 0.022f && a[3] > 0.5f) { a[3] = 0.0f; a[0] = 1.0f; }
                y = a[0]; if (t > 0.031f) { if (a[1] * 0.75f > y) y = a[1] * 0.75f; a[1] *= kc; }
                a[0] *= kb; t += 1.0f / SR;
                x = rnd() * y; v3 = x - z[1]; v1 = a1 * z[0] + g * a1 * v3; y = z[1] + g * a1 * z[0] + g * g * a1 * v3;
                z[0] = 2.0f * v1 - z[0]; z[1] = 2.0f * y - z[1]; x = v1 * k;
                z[2] += (x - z[2]) * h; y = x - z[2]; z[3] += (y - z[3]) * h; b[i] = sat((y - z[3]) * 3.4f);
            }
            end = 0.5f; break; }
        case 3: case 4: {
            static const float MF[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
            float dc = K->h[n - 3], ka = r_ek(dc * 0.45f), h = r_hpc(K->h[3]), nn = K->h[4], sq = (1.0f - nn * 0.7f) / 6.0f;
            uint32_t di[6], j;
            for (j = 0; j < 6; j++) di[j] = (uint32_t)(MF[j] * 1.6f * K->h[2] * (F32 / SR));
            for (i = 0; i < NB; i++) {
                int32_t c = 6;
                for (j = 0; j < 6; j++) { p[j] += di[j]; c -= (int32_t)(p[j] >> 31) * 2; }
                x = ((float)c * sq + rnd() * nn) * a[0]; a[0] *= ka;
                z[0] += (x - z[0]) * h; y = x - z[0]; z[1] += (y - z[1]) * h; b[i] = y - z[1];
            }
            end = dc * 1.8f; if (end > 1.0f) end = 1.0f; break; }
        case 5: {
            float ka = r_ek(0.03f), kc = r_ek(K->t[1] * 0.48f), kn = r_ek(0.015f);
            for (i = 0; i < NB; i++) {
                p[0] += (uint32_t)(K->t[0] * (1.0f + K->t[2] * a[0]) * (F32 / SR));
                b[i] = sat((sinq(p[0]) + (a[2] > 0.001f ? 0.1f * rnd() * a[2] : 0.0f)) * a[1] * 1.5f);
                a[0] *= ka; a[1] *= kc; a[2] *= kn;
            }
            end = K->t[1] * 2.2f; break; }
        case 6: {
            const rim_t *r = &RIM[K->rim];
            uint32_t j, sq = K->rim == 2u || K->rim == 4u, ns = K->rim == 0u || K->rim == 3u;
            float kk[3], kn = r_ek(0.0075f), kl = r_ek(0.05f), g = r_fm_tanf(3.14159f * 850.0f / SR), k = 1.0f / 0.9f, a1 = 1.0f / (1.0f + g * (g + k));
            for (j = 0; j < r->n; j++) kk[j] = r_ek(r->d[j] * 0.48f);
            for (i = 0; i < NB; i++) {
                x = 0.0f;
                for (j = 0; j < r->n; j++) {
                    float fr = K->rim == 8u ? r->f[0] * (0.3f + 3.0f * a[4]) : r->f[j];
                    p[j] += (uint32_t)(fr * (F32 / SR));
                    y = sq ? (p[j] >> 31 ? -0.6f : 0.6f) : sint(p[j]);
                    x += y * r->a[j] * a[j]; a[j] *= kk[j];
                }
                a[4] *= kl;
                if (ns) { x += rnd() * 0.8f * a[3]; a[3] *= kn; }
                x = sat(x * 1.3f);
                if (K->rim == 2u) { float v3 = x - z[1], v1 = a1 * z[0] + g * a1 * v3; y = z[1] + g * a1 * z[0] + g * g * a1 * v3; z[0] = 2.0f * v1 - z[0]; z[1] = 2.0f * y - z[1]; x = v1 * k; }
                b[i] = x;
            }
            end = 0.4f; break; }
        default: {
            float ka = r_ek(K->x[0] * 0.48f), h = r_hpc(K->x[1]), t = d->t;
            for (i = 0; i < NB; i++) {
                y = t < 0.012f ? t * (1.0f / 0.012f) : a[0]; if (t >= 0.012f) a[0] *= ka;
                t += 1.0f / SR;
                x = rnd() * y; z[0] += (x - z[0]) * h; y = x - z[0]; z[1] += (y - z[1]) * h; b[i] = y - z[1];
            }
            end = 0.2f; break; }
        }
        gl = d->vel * g0 * G[n]; gr = gl * (DPAN[n] < 0.0f ? 1.0f + DPAN[n] : 1.0f); gl *= DPAN[n] > 0.0f ? 1.0f - DPAN[n] : 1.0f;
        rv = (DREV[n] + (n ? K->room * 0.35f : 0.0f)) * 0.35f;
        d->t += (float)NB / SR;
        if (d->t >= end) { float f = 1.0f; for (i = 0; i < NB; i++) { b[i] *= f; f -= 1.0f / NB; } d->on = 0; }
        for (i = 0; i < NB; i++) { kL[i] += b[i] * gl; kR[i] += b[i] * gr; }
        if (rv > 0.0f) for (i = 0; i < NB / 2; i++) o.r[i] += (b[2 * i] + b[2 * i + 1]) * gl * rv;
    }
    if (K->lofi) {
        uint32_t h = K->lofi == 2u ? 6u : 3u;
        float q = K->lofi == 2u ? 18.0f : 60.0f, iq = 1.0f / q;
        for (i = 0; i < NB; i++) {
            if (++lofin >= h) { lofin = 0; lofi[0] = r_fm_floorf(kL[i] * q + 0.5f) * iq; lofi[1] = r_fm_floorf(kR[i] * q + 0.5f) * iq; }
            kL[i] = lofi[0]; kR[i] = lofi[1];
        }
    }
    (void)hatchoke;
}

/* a noise riser into a new section, and a crash on its first beat */
static PLAT_RAM_CODE void sweep(void)
{
    static float z[4];
    uint32_t i;
    float G = o.pg[PART_DRUMS];
    if (rising) {
        float x = (float)(now - rise0) / riseN, c, a;
        if (x >= 1.0f) rising = 0;
        else {
            c = 0.03f * r_fm_exp2f(x * 4.17f); a = x * x * 0.2f * G;
            for (i = 0; i < NB; i++) { float y; z[0] += (rnd() - z[0]) * c; z[1] += (z[0] - z[1]) * c * 0.4f; y = (z[0] - z[1]) * a; o.d[0][i] += y; o.d[1][i] += y; o.r[i >> 1] += y * 0.18f; }
        }
    }
    if (crashE > 0.002f)
        for (i = 0; i < NB; i++) {
            float a, l = rnd(), r = rnd();
            crashE *= 0.99993f; a = crashE * 0.13f * G;
            z[2] += (l - z[2]) * 0.35f; z[3] += (r - z[3]) * 0.35f; l = (l - z[2]) * a; r = (r - z[3]) * a;
            kL[i] += l; kR[i] += r; o.r[i >> 1] += (l + r) * 0.07f;
        }
}

/* ---- Effects ---- */
#define CHN 512
static float cho[2][CHN]; static uint32_t chw; static uint32_t chph;
static INL float tapf(const float *b, float d) { uint32_t k = (uint32_t)d; float f = d - (float)k, x = b[(chw - k) & (CHN - 1)]; return x + (b[(chw - k - 1u) & (CHN - 1)] - x) * f; }
static PLAT_RAM_CODE void chorus(void)
{
    uint32_t i;
    for (i = 0; i < NB; i++) {
        float tr, l, r;
        chph += (uint32_t)(0.6f / SR * F32);
        tr = 2.0f * fm_fabsf((float)(int32_t)chph * (1.0f / 2147483648.0f)) - 1.0f;
        cho[0][chw & (CHN - 1)] = o.c[0][i]; cho[1][chw & (CHN - 1)] = o.c[1][i];
        l = tapf(cho[0], (3.6f + 1.75f * tr) * 44.1f) + 0.6f * tapf(cho[1], (6.1f - 1.4f * tr) * 44.1f);
        r = tapf(cho[1], (3.6f - 1.75f * tr) * 44.1f) + 0.6f * tapf(cho[0], (6.1f + 1.4f * tr) * 44.1f);
        chw++;
        o.d[0][i] += l * 0.72f; o.d[1][i] += r * 0.72f;
    }
}

/* Half-rate: tape echo (ping-pong) and plate reverb after Dattorro (1997). */
#define H (NB / 2)
#define EN 16384
static int16_t ech[2][EN] PLAT_POOL;
static uint32_t ew; static float elen = 8000.0f, ez[4], ewow;
#define PS(n) ((uint32_t)((n) * 0.741f))                       /* 29761 Hz to 22050 */
static float plate[17600] PLAT_POOL;
typedef struct { float *b; uint32_t n, len, w; } dly_t;
enum { D_PRE, D_I0, D_I1, D_I2, D_I3, D_A1, D_D1, D_A2, D_D2, D_B1, D_E1, D_B2, D_E2, ND };
static dly_t dl[ND];
static float pbw, pd1, pd2, pfa, pfb, phz, plfo;
static float shb[2048]; static uint32_t shw, shp;
static void fx_init(void)
{
    static const uint16_t L[ND] = {534, 142, 107, 379, 277, 672, 4453, 1800, 3720, 908, 4217, 2656, 3163};
    float *p = plate;
    uint32_t i;
    for (i = 0; i < ND; i++) { dl[i].b = p; dl[i].n = PS(L[i]); dl[i].len = dl[i].n + 20u; dl[i].w = 0; p += dl[i].len; }
}
static INL float drd(const dly_t *d, uint32_t n) { int32_t r = (int32_t)d->w - (int32_t)n; if (r < 0) r += (int32_t)d->len; return d->b[r]; }
static INL void dwr(dly_t *d, float x) { d->b[d->w] = x; if (++d->w == d->len) d->w = 0; }
static INL float ap(dly_t *d, uint32_t n, float x, float g) { float y = drd(d, n), v = x - g * y; dwr(d, v); return y + g * v; }

static uint32_t punch;
static float wetL[H + 1], wetR[H + 1], wetpk;
static PLAT_RAM_CODE void sends(void)
{
    uint32_t i;
    int pe = (punch & P_ECHO) != 0, pw = (punch & P_WASH) != 0;
    float want = B->dtime * spb_s * (SR * 0.5f), fb = (pe ? 0.82f : B->fx[G_FEED]) * 1.06f, wet = pe && B->fx[G_ECHO] < 0.7f ? 0.7f : B->fx[G_ECHO], ww;
    float rv = (pw && B->fx[G_VERB] < 0.9f ? 0.9f : B->fx[G_VERB]) * 0.9f, size = B->fx[G_SIZE], decay = pw ? 0.94f : 0.35f + size * 0.56f, damp = 1.0f - (0.42f - size * 0.2f);
    float shim = B->fx[G_SHIM] * 0.9f * 0.3f * (1.25f - decay);
    uint32_t m1, m2;
    while (want > (float)(EN - 200)) want *= 0.5f;
    if (want < 200.0f) want = 200.0f;
    ewow += (float)NB / SR * 0.7f; if (ewow >= 1.0f) ewow -= 1.0f; ww = sint(turns(ewow)) * 8.0f;
    plfo += (float)NB / SR * 0.9f; if (plfo >= 1.0f) plfo -= 1.0f;
    m1 = PS(672) + (uint32_t)(sint(turns(plfo)) * 5.0f + 6.0f); m2 = PS(908) + (uint32_t)(sint(turns(plfo + 0.25f)) * 5.0f + 6.0f);
    wetL[0] = wetL[H]; wetR[0] = wetR[H];
    for (i = 0; i < H; i++) {
        float d, f, l, r, tl, tr, inp, x, a, b, outA, outB;
        uint32_t k;
        elen += (want - elen) * 0.0005f; d = elen + ww; k = (uint32_t)d; f = d - (float)k;
        l = (float)ech[0][(ew - k) & (EN - 1)]; l += ((float)ech[0][(ew - k - 1u) & (EN - 1)] - l) * f; l *= 1.0f / 16384.0f;
        r = (float)ech[1][(ew - k) & (EN - 1)]; r += ((float)ech[1][(ew - k - 1u) & (EN - 1)] - r) * f; r *= 1.0f / 16384.0f;
        ez[0] += (l - ez[0]) * 0.62f; ez[1] += (r - ez[1]) * 0.62f; ez[2] += (ez[0] - ez[2]) * 0.036f; ez[3] += (ez[1] - ez[3]) * 0.036f;
        tl = ez[0] - ez[2]; tr = ez[1] - ez[3]; inp = (o.e[0][i] + o.e[1][i]) * 1.5f;
        ech[0][ew & (EN - 1)] = (int16_t)(sat(inp + tr * fb) * 16384.0f); ech[1][ew & (EN - 1)] = (int16_t)(sat(tl * fb + o.e[1][i] * 0.15f) * 16384.0f); ew++;
        tl *= wet; tr *= wet;
        x = o.r[i] + (tl + tr) * 0.11f;
        phz += (x - phz) * 0.04f; x -= phz - 1e-15f;           /* the lows stay out of the tail, the tail out of denormals */
        if (shim > 0.0f) {
            uint32_t q, q2; float t, w1;
            shp = (shp + 1u) & 1023u; q = 1024u - shp; q2 = 1024u - ((shp + 512u) & 1023u); t = (float)shp * (1.0f / 1024.0f);
            w1 = 0.5f - 0.5f * sint(turns(t + 0.25f));
            x += sat((shb[(shw - q) & 2047u] * w1 + shb[(shw - q2) & 2047u] * (1.0f - w1)) * shim);
        }
        a = drd(&dl[D_PRE], dl[D_PRE].n); dwr(&dl[D_PRE], x);
        pbw += (a - pbw) * 0.9f; x = pbw;
        x = ap(&dl[D_I0], dl[D_I0].n, x, 0.75f); x = ap(&dl[D_I1], dl[D_I1].n, x, 0.75f); x = ap(&dl[D_I2], dl[D_I2].n, x, 0.625f); x = ap(&dl[D_I3], dl[D_I3].n, x, 0.625f);
        a = ap(&dl[D_A1], m1, x + decay * pfb, -0.7f); b = drd(&dl[D_D1], dl[D_D1].n); dwr(&dl[D_D1], a);
        pd1 += (b - pd1) * damp; a = ap(&dl[D_A2], dl[D_A2].n, pd1 * decay, 0.5f); outA = drd(&dl[D_D2], dl[D_D2].n); dwr(&dl[D_D2], a);
        a = ap(&dl[D_B1], m2, x + decay * pfa, -0.7f); b = drd(&dl[D_E1], dl[D_E1].n); dwr(&dl[D_E1], a);
        pd2 += (b - pd2) * damp; b = ap(&dl[D_B2], dl[D_B2].n, pd2 * decay, 0.5f); outB = drd(&dl[D_E2], dl[D_E2].n); dwr(&dl[D_E2], b);
        pfa = outA; pfb = outB;
        l = drd(&dl[D_E1], PS(266)) + drd(&dl[D_E1], PS(2974)) - drd(&dl[D_B2], PS(1913)) + drd(&dl[D_E2], PS(1996)) - drd(&dl[D_D1], PS(1990)) - drd(&dl[D_A2], PS(187)) - drd(&dl[D_D2], PS(1066));
        r = drd(&dl[D_D1], PS(353)) + drd(&dl[D_D1], PS(3627)) - drd(&dl[D_A2], PS(1228)) + drd(&dl[D_D2], PS(2673)) - drd(&dl[D_E1], PS(2111)) - drd(&dl[D_B2], PS(335)) - drd(&dl[D_E2], PS(121));
        shb[shw & 2047u] = (l + r) * 0.18f; shw++;
        wetL[i + 1] = tl + l * rv; wetR[i + 1] = tr + r * rv;
    }
    wetpk = 0.0f; for (i = 1; i <= H; i += 4u) { float a = fm_fabsf(wetL[i]) + fm_fabsf(wetR[i]); if (a > wetpk) wetpk = a; }
    for (i = 0; i < H; i++) {                                  /* back to full rate, halfway points between */
        o.d[0][2 * i] += (wetL[i] + wetL[i + 1]) * 0.5f; o.d[0][2 * i + 1] += wetL[i + 1];
        o.d[1][2 * i] += (wetR[i] + wetR[i + 1]) * 0.5f; o.d[1][2 * i + 1] += wetR[i + 1];
    }
}

/* ---- The master chain ---- */
#define RN 8192
static int16_t ring[2][RN] PLAT_POOL;                          /* half-rate, for stutter and tape stop */
static uint32_t rw, stlen, ststart, stp; static float tapeV, tapeP, dive, rise, fsm, comp = 1.0f, lim = 1.0f, crs[3], fl[4], fh[4];
static float la[2][NB];
static PLAT_RAM_CODE void svf(float *st, float *const m[2], float fc, float res, int high)
{
    float g = r_fm_tanf(3.14159265f * clampf(fc, 20.0f, SR * 0.42f) / SR), k = 2.0f - 1.8f * res, a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
    uint32_t c, i;
    for (c = 0; c < 2; c++) {
        float s1 = st[c * 2], s2 = st[c * 2 + 1], *b = m[c];
        for (i = 0; i < NB; i++) { float x = b[i], v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3; s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2; b[i] = high ? x - k * v1 - v2 : v2; }
        st[c * 2] = s1; st[c * 2 + 1] = s2;
    }
}
static void set_punch(uint32_t v)
{
    static const float DIV[8] = {0, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.25f, 0.25f};
    uint32_t old = punch;
    punch = v;
    if ((v & P_STUT) && (v & P_STUT) != (old & P_STUT)) {
        stlen = (uint32_t)(DIV[v & P_STUT] * spb_s * SR * 0.5f); if (stlen > RN - 64u) stlen = RN - 64u; if (stlen < 64u) stlen = 64u;
        ststart = rw - stlen; stp = 0;
    }
    if ((v & P_TAPE) && !(old & P_TAPE)) { tapeP = 0.0f; tapeV = 1.0f; ststart = rw; }
}
static PLAT_RAM_CODE void master(float *L, float *R, int32_t *out, float gain0, float gain1)
{
    float *const m[2] = {L, R};
    float x, e = 0.0f, pk = 0.0f, tg, mg, lt, l0, l1, dgain = (gain1 - gain0) / NB;
    float cr = punch & P_CRUSH ? 0.85f : B->fx[G_CRUSH];
    uint32_t i;
    if (B->fx[G_DRIVE] > 0.01f) {
        float k = 1.0f + B->fx[G_DRIVE] * 5.0f, c = 1.05f * r_fm_powf(k, -0.62f);
        for (i = 0; i < NB; i++) { L[i] = sat(L[i] * k) * c; R[i] = sat(R[i] * k) * c; }
    }
    if (cr > 0.02f) {
        float hold = 1.0f + cr * cr * 14.0f, q = r_fm_exp2f(13.0f - cr * 9.0f), iq = 1.0f / q;
        for (i = 0; i < NB; i++) { crs[2] += 1.0f; if (crs[2] >= hold) { crs[2] -= hold; crs[0] = r_fm_floorf(L[i] * q + 0.5f) * iq; crs[1] = r_fm_floorf(R[i] * q + 0.5f) * iq; } L[i] = crs[0]; R[i] = crs[1]; }
    }
    dive += (punch & P_DIVE ? (1.0f - dive) * 0.0024f : -dive * 0.04f); rise += (punch & P_RISE ? (1.0f - rise) * 0.0024f : -rise * 0.04f);
    fsm += (B->filter - fsm) * 0.1f; x = clampf(fsm - dive * 1.05f + rise * 1.05f, -1.0f, 1.0f);
    if (x < -0.02f) svf(fl, m, 18000.0f * r_fm_exp2f((x + 0.02f) * 7.2f), 0.45f, 0); else fl[0] = fl[1] = fl[2] = fl[3] = 0.0f;
    if (x > 0.02f) svf(fh, m, 25.0f * r_fm_exp2f((x - 0.02f) * 7.8f), 0.4f, 1); else fh[0] = fh[1] = fh[2] = fh[3] = 0.0f;
    for (i = 0; i < NB / 2; i++) {
        uint32_t a, j = 2u * i;
        ring[0][rw & (RN - 1)] = (int16_t)(clampf(L[j] + L[j + 1], -3.9f, 3.9f) * 4096.0f); ring[1][rw & (RN - 1)] = (int16_t)(clampf(R[j] + R[j + 1], -3.9f, 3.9f) * 4096.0f);
        if (punch & P_STUT) {
            float g = stp < 32u ? (float)stp * (1.0f / 32.0f) : stlen - stp < 32u ? (float)(stlen - stp) * (1.0f / 32.0f) : 1.0f;
            g *= 1.0f / 8192.0f; a = (ststart + stp) & (RN - 1);
            L[j] = L[j + 1] = (float)ring[0][a] * g; R[j] = R[j + 1] = (float)ring[1][a] * g;
            if (++stp >= stlen) stp = 0;
            continue;                                          /* the loop is kept: nothing new goes over it */
        }
        if (punch & P_TAPE) {
            float g; uint32_t k;
            tapeV -= 1.0f / (SR * 0.45f); if (tapeV < 0.0f) tapeV = 0.0f;
            tapeP += tapeV; k = (uint32_t)tapeP; g = tapeP - (float)k; a = ststart + k;
            { float v = (tapeV * 4.0f < 1.0f ? tapeV * 4.0f : 1.0f) * (1.0f / 8192.0f);
              L[j] = L[j + 1] = ((float)ring[0][a & (RN - 1)] * (1.0f - g) + (float)ring[0][(a + 1u) & (RN - 1)] * g) * v;
              R[j] = R[j + 1] = ((float)ring[1][a & (RN - 1)] * (1.0f - g) + (float)ring[1][(a + 1u) & (RN - 1)] * g) * v; }
        }
        rw++;
    }
    for (i = 0; i < NB; i++) { float a = fm_fabsf(L[i]) + fm_fabsf(R[i]); if (a > e) e = a; }
    e *= 0.5f / 0.32f; tg = e > 1.0f ? r_fm_powf(e, -0.45f) : 1.0f; comp += (tg - comp) * (tg < comp ? 0.17f : 0.012f);
    mg = 1.28f * comp;
    for (i = 0; i < NB; i++) { float a = fm_fabsf(L[i]), b = fm_fabsf(R[i]); if (b > a) a = b; if (a > pk) pk = a; }
    pk *= mg; lt = pk > 0.92f ? 0.92f / pk : 1.0f; l0 = lim; l1 = lt < l0 ? lt : l0 + (lt - l0) * 0.024f;
    for (i = 0; i < NB; i++) {                                 /* the gain moves one slice ahead of the sound */
        float g = l0 + (l1 - l0) * (float)(i + 1u) * (1.0f / NB), a = la[0][i], b = la[1][i];
        la[0][i] = L[i] * mg; la[1][i] = R[i] * mg; a *= g; b *= g;
        if (clickE > 0.001f) { clickP += clickD; x = sint(clickP) * clickE * 0.35f; clickE *= 0.9985f; a += x; b += x; }
        gain0 += dgain;
        out[2 * i] = (int32_t)(clampf(a, -0.99f, 0.99f) * gain0); out[2 * i + 1] = (int32_t)(clampf(b, -0.99f, 0.99f) * gain0);
    }
    lim = l1; est.level = pk > est.level ? pk : est.level * 0.94f;
}

/* ---- One slice ---- */
static void commands(void)
{
    while (cr != cw) {
        const ecmd_t *c = &cq[cr % CQ];
        uint32_t i;
        switch (c->t) {
        case C_CHORD: user_held = 1; chord_on(c->note, c->a, c->b, (float)c->c * (1.0f / 127.0f), S_USER, c->v); break;
        case C_CHORD_OFF: user_held = 0; chord_off(); if (playing) resume_chain(); break;
        case C_LEAD: note(PART_LEAD, c->a, (float)c->b * (1.0f / 127.0f), S_USER, -1.0f, 0.0f, 0); break;
        case C_LEAD_OFF: for (i = 0; i < NV; i++) if (V[i].on && V[i].held && V[i].part == PART_LEAD && V[i].src == S_USER && V[i].note == c->a) note_off(&V[i]); break;
        case C_HIT: drum_hit(c->a, (float)c->b * (1.0f / 127.0f)); break;
        case C_PLAY: play(c->a); break;
        case C_STOP: stop(); break;
        case C_PANIC: for (i = 0; i < NV; i++) if (V[i].on) { if (V[i].held) note_off(&V[i]); voice_kill(&V[i]); } for (i = 0; i < NPEND; i++) pend[i].kind = 0; cur.n = 0; user_held = 0; punch = 0; break;
        case C_SECTION: if (playing && c->b) next_sec = c->a & 3; else { si = c->a & 3; ci = -1; if (playing) sec_start = know & ~15u; } break;
        case C_BANK: use_bank(); break;
        case C_PUNCH: set_punch((uint32_t)(uint16_t)c->v); break;
        case C_BEND: o.bend = (float)c->v * (1.0f / 100.0f); break;
        case C_BASS_NOW: if (cur.n) { release_part(PART_BASS, 0, 0, 0); if (B->bass == B_ROOT) bass_on(cur.bass, 0.85f, -1.0f); } break;
        default: break;
        }
        cr = cr + 1u;
    }
}

static volatile uint8_t hush;
void eng_silence(void) { hush = 1; }

static void slice(int32_t *out, float g0, float g1)
{
    static float mL[NB], mR[NB];
    uint32_t i, k, nv = 0;
    float pt, dp;
    now += NB; spb_s = 15.0f / B->bpm;
    commands(); advance();
    for (i = 0; i < NPEND; i++)
        if (pend[i].kind && (int32_t)(now - pend[i].t) >= 0) {
            k = pend[i].kind; pend[i].kind = 0;
            if (k == 1u) note(PART_CHORD, pend[i].note, pend[i].vel, pend[i].src, pend[i].dur, 0.0f, 0); else drum_hit(pend[i].note, pend[i].vel);
        }
    for (i = 0; i < NB; i++) o.d[0][i] = o.d[1][i] = o.c[0][i] = o.c[1][i] = 0.0f;
    for (i = 0; i < H; i++) o.e[0][i] = o.e[1][i] = o.r[i] = 0.0f;
    for (i = 0; i < NPART; i++) o.pg[i] += (B->vol[i] - o.pg[i]) * 0.15f;
    for (i = 0; i < 4u; i++) o.on[i] = 0;
    shed();
    for (i = 0; i < NV; i++) if (V[i].on) { if (V[i].timed && (int32_t)(now - V[i].off_at) >= 0) note_off(&V[i]); PLAT_FAR(voice_render)(&V[i], &o); nv++; }
    for (i = 0; i < 4u; i++) if (o.on[i]) PLAT_FAR(part_out)(&o, i, &B->p[i]);
    PLAT_FAR(drums)(); PLAT_FAR(sweep)();
    if (punch & (P_ECHO | P_WASH))
        for (i = 0; i < H; i++) {
            float x = (o.d[0][2 * i] + kL[2 * i]) * 0.6f, y = (o.d[1][2 * i] + kR[2 * i]) * 0.6f;
            if (punch & P_ECHO) { o.e[0][i] += x; o.e[1][i] += y; }
            if (punch & P_WASH) o.r[i] += (x + y) * 0.6f;
        }
    {   /* effects with nothing in them, and nothing left ringing, rest */
        static uint32_t cq0, sq0;
        int c = 0, e = punch != 0u || rising || crashE > 0.002f;
        for (i = 0; i < 4u; i++) if (o.on[i]) { e = 1; if (B->p[i].ch > 0.0f) c = 1; }
        for (i = 0; i < 8u; i++) if (D[i].on) e = 1;
        cq0 = c ? 0u : cq0 + 1u; if (cq0 <= CHN / NB + 1u) PLAT_FAR(chorus)();
        sq0 = e || wetpk > 0.00004f ? 0u : sq0 + 1u; if (sq0 < (uint32_t)SR / NB) PLAT_FAR(sends)();   /* (the longest echo is shorter than a second) */
        else wetL[H] = wetR[H] = 0.0f;
    }
    pumpE *= fm_expf(-((float)NB / SR) / clampf(spb_s * 1.15f, 0.07f, 0.3f)); pt = 1.0f - B->fx[G_PUMP] * 0.95f * pumpE; dp = (pt - pg) / NB;
    for (i = 0; i < NB; i++) { pg += dp; mL[i] = o.d[0][i] * pg + kL[i]; mR[i] = o.d[1][i] * pg + kR[i]; }
    pg = pt;
    PLAT_FAR(master)(mL, mR, out, g0, g1);
    est.voices = (uint8_t)nv; if (nv > est.maxv) est.maxv = (uint8_t)nv;
}

void eng_cook(patch_t *p)
{
    const float dt = (float)NB / SR;
    if (p->uni > 3) p->uni = 3;
    if (!p->uni) p->uni = 1;
    p->kd = slew(p->d); p->kr = slew(p->r); p->krs = slew(p->r * 0.55f); p->kfd = slew(p->fd); p->kfr = slew(p->fr);
    p->khp = p->hp > 0.0f ? hpc(p->hp) : 0.0f; p->kgl = p->gl > 0.0f ? 1.0f - fm_expf(-dt / (p->gl * 0.3f)) : 1.0f;
    if (p->eng == E_FM) { p->k1 = fm_expf(-dt / (p->md1 * 0.4f)); p->k2 = fm_expf(-dt / (p->md2 * 0.4f)); p->k3 = fm_expf(-dt / (p->cd2 * 0.4f)); }
    p->dup = fm_exp2f(p->det * (1.0f / 1200.0f)); p->ddn = 1.0f / p->dup; p->nrm = 1.0f / fm_sqrtf((float)p->uni); p->idrv = 1.0f / (1.0f + p->drv * 1.6f);
}
void eng_init(void)
{
    uint32_t i;
    tables_init(); fx_init();
    for (i = 0; i < NV; i++) V[i].ks = -1;
    B->bpm = 100.0f; B->dtime = 3.0f; B->s[0].len = B->s[1].len = B->s[2].len = B->s[3].len = 64;
    for (i = 0; i < 4; i++) { B->p[i].uni = 1; B->p[i].d = B->p[i].r = 0.3f; B->p[i].fd = B->p[i].fr = 0.3f; B->p[i].cut = 4000.0f; eng_cook(&B->p[i]); }
    spb_s = 0.15f;
}

void eng_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float gain;
    float want = (float)master_q12 * (1.0f / 4096.0f), d;
    uint32_t i;
    want = want * want * 8300000.0f;
    d = (want - gain) * ((float)NB / (float)n);
    if (hush) { hush = 0; for (i = 0; i < NV; i++) voice_free(&V[i]); for (i = 0; i < 8; i++) D[i].on = 0; playing = 0; cur.n = 0; }
    for (i = 0; i + NB <= n; i += NB) { slice(lr + 2u * i, gain, gain + d); gain += d; }
    gain = want;
    if (vmax < NV && ++calm > (uint32_t)(2.0f * SR) / n) { calm = 0; vmax++; }
    est.playing = playing; est.si = (uint8_t)si; est.ci = ci < 0 ? 255 : (uint8_t)ci; est.next = next_sec < 0 ? 255 : (uint8_t)next_sec;
    est.count = count_in > 0.0f ? (uint8_t)(1 + (int32_t)((16.0f - count_in) * 0.25f)) : 0; est.held = cur.n; est.order_i = (uint8_t)oi;
    est.step = (uint32_t)clk; est.clkq = (uint32_t)(clk * 256.0f); est.secpos = playing ? est.step - sec_start : 0; est.pump = pumpE;
}

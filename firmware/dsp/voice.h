/* NexChord FM1: one synth voice. A port of the phone app's Voice (app/js/engine.js): six ways of making a tone,
 * then folder, ring modulator, filter and envelopes. Everything slow runs once every NB samples.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "plat.h"
#include "../nex.h"
#define INL inline __attribute__((always_inline))
#define inline INL                         /* what runs from RAM may not call into the flash: its helpers go inline */
#include "fastmath.h"
#undef inline
#include "tables.h"

#define SR 44100.0f
#define NB 64
#define NV 16
#define NKS 8
#define KSN 1100
#define F32 4294967296.0f
#define SINB 11
#define SINN (1 << SINB)

static float SINT[SINN + 1], SUBT[256];                /* a sine; a fat one, for sub oscillators */
/* Wavetables: seven bands per wave, from 48 harmonics down to 1, 16-bit. */
static const uint16_t WLEN[7] = {512, 512, 256, 128, 64, 64, 64};
static const uint16_t WOFF[7] = {0, 513, 1026, 1283, 1412, 1477, 1542};
static const uint8_t WBITS[7] = {9, 9, 8, 7, 6, 6, 6};
#define WSIZE 1607
static int16_t waves[NWAVE][WSIZE] PLAT_POOL;
static float kspool[NKS][KSN] PLAT_POOL;
static uint8_t ksused[NKS];

static uint32_t seed = 22222;
static INL float rnd(void) { seed = seed * 196314165u + 907633515u; return (float)(int32_t)seed * (1.0f / 2147483648.0f); }
static INL float rnd01(void) { seed = seed * 196314165u + 907633515u; return (float)(seed >> 8) * (1.0f / 16777216.0f); }
static INL float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static INL float sinq(uint32_t ph)                      /* sine of a 32-bit phase, interpolated */
{
    uint32_t i = ph >> (32 - SINB);
    float f = (float)((ph >> (32 - SINB - 12)) & 4095u) * (1.0f / 4096.0f);
    return SINT[i] + (SINT[i + 1] - SINT[i]) * f;
}
static INL float sint(uint32_t ph) { return SINT[ph >> (32 - SINB)]; }
static INL float sat(float x)
{
    float y;
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    y = x * x;
    return x * (27.0f + y) / (27.0f + 9.0f * y);
}
static INL uint32_t turns(float x) { return (uint32_t)(int32_t)(x * 65536.0f) << 16; }     /* cycles to phase, wraps */
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }

typedef struct {
    patch_t *p;
    uint32_t ph[8], age, off_at, t0;
    float env, fe, amp, gl, gr, relmul, lph, cp, f1, f2, f3, f4, h1, dc, dcx, fb, e1, e2, e3, t, vel, pan, drift;
    float klen, kz, kg, inc, pf, kt, ke1, ke2, fg, fa, fa2, fb1, fb2;
    int32_t kw;
    int8_t ks;
    uint8_t on, held, st, fst, fast, part, src, lay, timed;
    uint8_t note;
} voice_t;

typedef struct {
    float d[2][NB], c[2][NB], e[2][NB / 2], r[NB / 2];
    float v[4][2][NB], hp[4][2];                               /* each part's voices, mixed before its sends */
    uint8_t on[4];
    float pg[NPART], bend;
} bus_t;

static void tables_init(void)
{
    uint32_t w, m, k, i;
    for (i = 0; i <= SINN; i++)
        SINT[i] = fm_sinf(6.28318531f * (float)i / (float)SINN);
    SINT[SINN] = SINT[0] = 0.0f;
    for (i = 0; i < 256; i++) SUBT[i] = sat(SINT[i * (SINN / 256)] * 2.2f);
    for (w = 0; w < NWAVE; w++) {
        static float t[513];
        float norm = 0.0f;
        for (m = 0; m < 7; m++) {
            uint32_t n = WLEN[m], top = m == 0 ? 48u : 64u >> m;
            float e = 0.0f;
            for (i = 0; i < n; i++) t[i] = 0.0f;
            for (k = 0; k < top; k++) {
                float a = RECIPE[w][k], ph = (float)(k * k) * 0.37f;
                uint32_t p, dp = (uint32_t)(k + 1u) << (32 - WBITS[m]);
                if (a == 0.0f) continue;
                p = turns(ph - fm_floorf(ph));
                for (i = 0; i < n; i++) { t[i] += a * sinq(p); p += dp; }
            }
            if (!m) {
                for (i = 0; i < n; i++) e += t[i] * t[i];
                norm = 0.5f / fm_sqrtf(e / (float)n);
            }
            for (i = 0; i < n; i++) {
                float x = clampf(t[i] * norm * 8192.0f, -32700.0f, 32700.0f);
                waves[w][WOFF[m] + i] = (int16_t)x;
            }
            waves[w][WOFF[m] + n] = waves[w][WOFF[m]];
        }
    }
}

static INL void voice_free(voice_t *v) { v->on = 0; if (v->ks >= 0) { ksused[v->ks] = 0; v->ks = -1; } }

static void pluck(voice_t *v, const patch_t *p, float note, float vel)
{
    float f = mtof(note), n = SR / f, w, q, soft, z = 0.0f, mean = 0.0f, e = 1e-6f, g, *b;
    int32_t i, len, pick;
    for (i = 0; i < NKS && ksused[i]; i++) { }
    if (i == NKS) { voice_free(v); return; }
    ksused[i] = 1; v->ks = (int8_t)i; b = kspool[i];
    while (n > (float)(KSN - 4)) { n *= 0.5f; f *= 2.0f; }
    len = (int32_t)n + 1;
    w = 6.2831853f / n;
    q = p->damp * fm_sinf(w) / (1.0f - p->damp * fm_cosf(w));      /* the loop filter's own delay: atan(q) / w */
    v->klen = n - q * (1.0f - q * q * (0.33333f - q * q * 0.2f)) / w;
    if (v->klen < 4.0f) v->klen = 4.0f;
    soft = clampf(p->brt * (0.45f + vel * 0.7f), 0.05f, 1.0f);
    for (i = 0; i < len; i++) { z += (rnd() - z) * soft; b[i] = z; mean += z; }
    mean /= (float)len;
    pick = (int32_t)((float)len * 0.18f); if (pick < 2) pick = 2;
    {   /* pick position: a comb round the loop, done in place from a kept copy of the wrapped end */
        static float tail[KSN / 5 + 8];
        for (i = 0; i < pick; i++) tail[i] = b[len - pick + i] - mean;
        for (i = len - 1; i >= pick; i--) b[i] = (b[i] - mean) - 0.8f * (b[i - pick] - mean);
        for (i = 0; i < pick; i++) b[i] = (b[i] - mean) - 0.8f * tail[i];
    }
    for (i = 0; i < len; i++) e += b[i] * b[i];
    g = 0.42f / fm_sqrtf(e / (float)len);
    for (i = 0; i < len; i++) b[i] *= g;
    for (; i < KSN; i++) b[i] = 0.0f;
    v->kw = len; v->kz = 0.0f;
    v->kg = fm_powf(0.001f, 1.0f / (f * p->sus * fm_exp2f((60.0f - note) / 36.0f)));
}

static void voice_start(voice_t *v, patch_t *p, uint32_t note, float vel, uint32_t part, uint32_t src, float glide)
{
    uint32_t i;
    voice_free(v);
    v->p = p; v->note = (uint8_t)note; v->vel = vel; v->part = (uint8_t)part; v->src = (uint8_t)src;
    v->on = v->held = 1; v->st = v->fst = v->fast = 0; v->timed = 0;
    v->env = v->fe = v->amp = v->t = 0.0f; v->relmul = 1.0f;
    v->lph = p->lsync ? 0.0f : rnd01();
    v->cp = glide > 0.0f ? glide : (float)note;
    v->f1 = v->f2 = v->f3 = v->f4 = v->h1 = v->dc = v->dcx = v->fb = 0.0f;
    v->pan = part == PART_BASS ? 0.0f : clampf((float)((note * 7u) % 12u) / 11.0f - 0.5f, -0.5f, 0.5f) * p->wid;
    v->drift = rnd() * 2.2f;
    for (i = 0; i < 8; i++) { rnd(); v->ph[i] = p->eng == E_VA || p->eng == E_WT || p->eng == E_PD ? seed : 0u; }
    v->e1 = v->e2 = v->e3 = 1.0f; v->pf = -999.0f; v->fg = 0.0f;
    if (p->eng == E_FM) v->kt = fm_exp2f((60.0f - (float)note) * (1.0f / 40.0f));
    if (p->eng == E_REED) { float ring = fm_exp2f((60.0f - (float)note) * (1.0f / 24.0f)); v->ke1 = fm_expf(-((float)NB / SR) / (0.55f * ring)); v->ke2 = fm_expf(-((float)NB / SR) / (0.05f * ring)); }
    if (p->eng == E_KS) pluck(v, p, (float)((int32_t)note + p->oct * 12), vel);
}
static void voice_release(voice_t *v) { if (v->held) { v->held = 0; v->st = v->fst = 2; } }
static void voice_kill(voice_t *v) { voice_release(v); v->fast = 1; }

static inline float slew(float t) { return 1.0f - fm_expf(-((float)NB / SR) / (t * 0.32f > 0.0008f ? t * 0.32f : 0.0008f)); }

/* The slower sums, once each in RAM for the code that runs there. */
#define RAMF static PLAT_RAM_CODE __attribute__((noinline)) float
RAMF r_fm_expf(float x) { return fm_expf(x); }
RAMF r_fm_exp2f(float x) { return fm_exp2f(x); }
RAMF r_fm_tanf(float x) { return fm_tanf(x); }
RAMF r_fm_sinf(float x) { return fm_sinf(x); }
RAMF r_fm_sqrtf(float x) { return fm_sqrtf(x); }
RAMF r_fm_powf(float x, float y) { return fm_powf(x, y); }
RAMF r_fm_floorf(float x) { return fm_floorf(x); }
RAMF r_mtof(float n) { return 440.0f * r_fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
RAMF r_slew(float t) { return 1.0f - r_fm_expf(-((float)NB / SR) / (t * 0.32f > 0.0008f ? t * 0.32f : 0.0008f)); }
RAMF r_ek(float tau) { return r_fm_expf(-1.0f / (tau * SR)); }
RAMF r_hpc(float f) { return 1.0f - r_fm_expf(-6.2831853f * f / SR); }

/* Unison: up to three, the outer two apart by the patch's detune, the middle one true. */
static INL float uni_inc(const patch_t *p, float inc, uint32_t u, uint32_t n) { return n == 1u ? inc : u == 0u ? inc * p->ddn : u + 1u == n ? inc * p->dup : inc; }

/* One band-limited saw (polyBLEP), added to a sum of whole numbers at a sixteenth of full scale: first the plain ramp, in
 * a loop as short as it gets, then the two samples round each wrap put right. */
#define SAW1(k) q += di; w[k] += q >> 4;
static INL uint32_t saw_add(int32_t *a, uint32_t ph, uint32_t di)
{
    const float Q = 134217728.0f;
    int32_t q = (int32_t)(ph ^ 0x80000000u), *w = a, *e = a + NB;
    uint32_t i = 0, k, p = ph;
    float inv;
    if (!di) di = 1u;
    inv = 1.0f / (float)di;
    do { SAW1(0) SAW1(1) SAW1(2) SAW1(3) SAW1(4) SAW1(5) SAW1(6) SAW1(7) w += 8; } while (w != e);
    for (;;) {                                                 /* i: the next sample to look at; p: the phase before it */
        k = (0xFFFFFFFFu - p) / di;                            /* so many samples before the one that wraps */
        if (i + k > NB) break;
        p += k * di; i += k;
        if (i && k) { float t = -(float)(0u - p) * inv; a[i - 1u] -= (int32_t)((t * t + t + t + 1.0f) * Q); }
        if (i == NB) break;
        p += di;
        { float t = (float)p * inv; a[i] -= (int32_t)((t + t - t * t - 1.0f) * Q); }
        i++;
    }
    return ph + di * NB;
}
static PLAT_RAM_CODE void osc_va(voice_t *v, const patch_t *p, float inc0, float lfo, float *buf)
{
    const float K = 1.0f / 134217728.0f;
    int32_t a[NB], b[NB];
    uint32_t n = p->uni, u, i, pwi = 0;
    float ga = (p->saw + p->pul * 0.9f) * p->nrm * K, gp = p->pul * 0.9f * p->nrm, gb = gp * K, tri = p->tri * p->nrm, dc = 0.0f;
    for (i = 0; i < NB; i++) a[i] = b[i] = 0;
    if (gp != 0.0f) { float pw = clampf(p->pw + p->pwm * lfo * 0.42f, 0.06f, 0.94f); pwi = turns(pw); dc = (2.0f * pw - 1.0f) * gp * (float)n; }
    for (u = 0; u < n; u++) {
        float inc = uni_inc(p, inc0, u, n);
        uint32_t ph = v->ph[u], di;
        if (inc > 0.45f) inc = 0.45f;
        di = (uint32_t)(inc * F32);
        if (gp != 0.0f) saw_add(b, ph + pwi, di);
        if (tri != 0.0f) {
            uint32_t q = ph; float gt = tri * 2.0f / 2147483648.0f;
            for (i = 0; i < NB; i++) { int32_t s; q += di; s = (int32_t)(q ^ 0x80000000u); buf[i] += (float)(s < 0 ? ~s : s) * gt; }
            dc -= tri;
        }
        if (ga != 0.0f) v->ph[u] = saw_add(a, ph, di); else v->ph[u] = ph + di * NB;
    }
    if (gp != 0.0f) for (i = 0; i < NB; i++) buf[i] += (float)a[i] * ga - (float)b[i] * gb + dc;
    else if (tri != 0.0f) for (i = 0; i < NB; i++) buf[i] += (float)a[i] * ga + dc;
    else { const int32_t *x = a; float *y = buf, *e = buf + NB; do { y[0] = (float)x[0] * ga; y[1] = (float)x[1] * ga; y[2] = (float)x[2] * ga; y[3] = (float)x[3] * ga; y += 4; x += 4; } while (y != e); }
    if (p->sub > 0.0f) {
        uint32_t ph = v->ph[7], di = (uint32_t)(inc0 * 0.5f * F32); float g = p->sub;
        for (i = 0; i < NB; i++) { ph += di; buf[i] += SUBT[ph >> 24] * g; }
        v->ph[7] = ph;
    }
}

static PLAT_RAM_CODE void osc_fm(voice_t *v, const patch_t *p, float inc, float *buf)
{
    float lv = 0.35f + v->vel * 0.85f, kt = v->kt;
    float i1 = p->i1 * (p->ms1 + (1.0f - p->ms1) * v->e1) * lv * kt * (65536.0f / 6.2831853f);
    float i2 = p->i2 * (p->ms2 + (1.0f - p->ms2) * v->e2) * lv * kt * (65536.0f / 6.2831853f), l2 = p->l2 * v->e3 * 0.8f;
    float dt2 = p->dup;
    uint32_t a = v->ph[0], b = v->ph[1], c = v->ph[2], d = v->ph[3], i;
    uint32_t ia, ib, ic, id;
    ia = (uint32_t)(inc * p->m1 * F32); ib = (uint32_t)(inc * p->c1 * F32);
    ic = (uint32_t)(clampf(inc * p->m2 * dt2, 0.0f, 0.9f) * F32); id = (uint32_t)(inc * p->c2 * dt2 * F32);
    v->e1 *= p->k1; v->e2 *= p->k2; v->e3 *= p->k3;
    if (l2 < 0.002f) for (i = 0; i < NB; i++) { a += ia; b += ib; c += ic; d += id; buf[i] += sinq(b + ((uint32_t)(int32_t)(sint(a) * i1) << 16)) * 0.8f; }
    else for (i = 0; i < NB; i++) {
        a += ia; b += ib; c += ic; d += id;
        buf[i] += sinq(b + ((uint32_t)(int32_t)(sint(a) * i1) << 16)) * 0.8f + sinq(d + ((uint32_t)(int32_t)(sint(c) * i2) << 16)) * l2;
    }
    v->ph[0] = a; v->ph[1] = b; v->ph[2] = c; v->ph[3] = d;
}

static PLAT_RAM_CODE void osc_wt(voice_t *v, const patch_t *p, float inc0, float lfo, float *buf)
{
    uint32_t n = p->uni, u, i, m = 0, bits, shift;
    float top = 0.43f / inc0, mx = clampf(p->mrf + lfo * p->mlf, 0.0f, 1.0f), norm = 1.15f / 8192.0f * p->nrm;
    const int16_t *A, *B;
    int32_t a[NB], b[NB];
    int two;
    if (top < 48.0f) m = top >= 32.0f ? 1 : top >= 16.0f ? 2 : top >= 8.0f ? 3 : top >= 4.0f ? 4 : top >= 2.0f ? 5 : 6;
    A = waves[p->w1] + WOFF[m]; B = waves[p->w2] + WOFF[m]; bits = WBITS[m]; shift = 32 - bits;
    two = A != B && mx > 0.0f;
    for (i = 0; i < NB; i++) a[i] = b[i] = 0;
    for (u = 0; u < n; u++) {
        uint32_t ph = v->ph[u], di = (uint32_t)(uni_inc(p, inc0, u, n) * F32);
        if (!two) {
            int32_t *w = a, *e = a + NB;
#define WT1(k) { const int16_t *q; int32_t x; ph += di; q = A + (ph >> shift); x = q[0]; w[k] += x + (((q[1] - x) * (int32_t)((ph << bits) >> 18)) >> 14); }
            do { WT1(0) WT1(1) WT1(2) WT1(3) w += 4; } while (w != e);
        }
        else for (i = 0; i < NB; i++) {
            uint32_t j; int32_t f;
            ph += di; j = ph >> shift; f = (int32_t)((ph << bits) >> 18);
            a[i] += A[j] + (((A[j + 1] - A[j]) * f) >> 14); b[i] += B[j] + (((B[j + 1] - B[j]) * f) >> 14);
        }
        v->ph[u] = ph;
    }
    if (two) { float g1 = (1.0f - mx) * norm, g2 = mx * norm; for (i = 0; i < NB; i++) buf[i] = (float)a[i] * g1 + (float)b[i] * g2; }
    else for (i = 0; i < NB; i++) buf[i] = (float)a[i] * norm;
    if (p->click > 0.0f && v->t < 0.03f) { float g = p->click * (1.0f - v->t / 0.03f); for (i = 0; i < NB; i++) buf[i] += rnd() * g; }
}

static PLAT_RAM_CODE void osc_pd(voice_t *v, const patch_t *p, float inc0, float lfo, float *buf)
{
    uint32_t n = p->uni, u, i;
    float norm = p->nrm, ratio = p->pr + p->pre * v->fe * (0.4f + v->vel * 0.8f) + p->prl * lfo;
    ratio = clampf(ratio, 1.0f, 0.42f / inc0);
    if (ratio < 1.0f) ratio = 1.0f;
    for (u = 0; u < n; u++) {
        uint32_t ph = v->ph[u], di = (uint32_t)(uni_inc(p, inc0, u, n) * F32);
        uint32_t rq = (uint32_t)(ratio * 4096.0f);
        for (i = 0; i < NB; i++) {
            float w;
            ph += di; w = (float)(ph >> 8) * (1.0f / 16777216.0f);
            buf[i] += (0.55f * sint(ph) + (1.0f - w) * sint((ph >> 12) * rq)) * norm;
        }
        v->ph[u] = ph;
    }
}

static PLAT_RAM_CODE void osc_ks(voice_t *v, const patch_t *p, float *buf)
{
    float *ks, damp = p->damp, g = v->held ? v->kg : v->kg * 0.9995f, z = v->kz, fr;
    int32_t base = (int32_t)v->klen, w = v->kw, i, r;
    if (v->ks < 0) return;
    ks = kspool[v->ks]; fr = v->klen - (float)base;
    r = w - base; while (r < 0) r += KSN;
    if (w >= KSN) w -= KSN;
    if (r >= KSN) r -= KSN;
    for (i = 0; i < NB; i++) {
        float x0 = ks[r], x1 = ks[r ? r - 1 : KSN - 1], y;
        z = (x0 + (x1 - x0) * fr) * (1.0f - damp) + z * damp; y = z * g + 1e-15f;
        ks[w] = y; buf[i] += y * 1.4f;
        if (++w == KSN) w = 0;
        if (++r == KSN) r = 0;
    }
    v->kw = w; v->kz = z;
}

static PLAT_RAM_CODE void osc_reed(voice_t *v, const patch_t *p, float inc, float *buf)
{
    float drive, tine, dc = v->dc, dx = v->dcx, ig;
    uint32_t a = v->ph[0], b = v->ph[1], ia = (uint32_t)(inc * F32), ib, i;
    float hi = inc * 6.27f; if (hi > 0.45f) hi = 0.45f;
    ib = (uint32_t)(hi * F32);
    v->e1 *= v->ke1; v->e2 *= v->ke2;
    drive = p->bark * (0.4f + v->vel) * (0.35f + 0.65f * v->e1); tine = 0.2f * v->e2 * v->vel; ig = 1.0f / (1.0f + 0.55f * drive);
    for (i = 0; i < NB; i++) {
        float s, x, y;
        a += ia; b += ib; s = sinq(a); x = s * drive;
        y = (s + 0.55f * x * s + 0.32f * x * x * s) * ig + tine * sint(b);
        dc = y - dx + 0.996f * dc; dx = y; buf[i] += dc;
    }
    v->ph[0] = a; v->ph[1] = b; v->dc = dc; v->dcx = dx;
}

static PLAT_RAM_CODE void voice_render(voice_t *v, bus_t *o)
{
    const patch_t *p = v->p;
    const float dt = (float)NB / SR;
    float buf[NB], lfo, fade, f0, inc, target, da, a, gl, gr, pan, *bl, *br;
    float mod;
    uint32_t i;
    if (v->st == 0) { v->env += dt / (p->a > 0.0012f ? p->a : 0.0012f); if (v->env >= 1.0f) { v->env = 1.0f; v->st = 1; } }
    else if (v->st == 1) v->env += (p->s - v->env) * p->kd;
    else v->env -= v->env * (v->fast ? 0.166f : v->relmul < 1.0f ? p->krs : p->kr);
    if ((v->st == 2 && v->env < 0.0015f) || (v->st == 1 && p->s <= 0.0f && v->env < 0.0006f)) { voice_free(v); return; }
    if (v->fst == 0) { v->fe += dt / (p->fa > 0.0012f ? p->fa : 0.0012f); if (v->fe >= 1.0f) { v->fe = 1.0f; v->fst = 1; } }
    else if (v->fst == 1) v->fe += (p->fs - v->fe) * p->kfd;
    else v->fe -= v->fe * p->kfr;
    v->t += dt; v->lph += p->lr * dt; if (v->lph >= 1.0f) v->lph -= 1.0f;
    fade = p->ld > 0.0f ? clampf((v->t - p->ld * 0.5f) / p->ld, 0.0f, 1.0f) : 1.0f;
    lfo = sint(turns(v->lph)) * fade;
    v->cp += ((float)v->note - v->cp) * p->kgl;
    mod = lfo * p->lp + (p->eng == E_VA ? v->drift : 0.0f);
    if (p->wow > 0.0f) mod += p->wow * (r_fm_sinf(v->t * 5.1f + v->drift) + 0.6f * r_fm_sinf(v->t * 13.7f + v->drift * 3.0f));
    f0 = v->cp + (float)(p->oct * 12) + o->bend + mod * 0.01f;
    if (p->pe != 0.0f && v->t < p->pd * 9.0f) f0 += p->pe * r_fm_expf(-v->t / p->pd);
    if (f0 != v->pf) { v->pf = f0; v->inc = r_mtof(f0) * (1.0f / SR); }
    inc = v->inc;

    for (i = 0; i < NB; i++) buf[i] = 0.0f;
    switch (p->eng) {
    case E_VA: osc_va(v, p, inc, lfo, buf); break;
    case E_FM: osc_fm(v, p, inc, buf); break;
    case E_WT: osc_wt(v, p, inc, lfo, buf); break;
    case E_KS: osc_ks(v, p, buf); if (v->ks < 0) { voice_free(v); return; } break;
    case E_PD: osc_pd(v, p, inc, lfo, buf); break;
    default: osc_reed(v, p, inc, buf); break;
    }
    if (p->noi > 0.0f) for (i = 0; i < NB; i++) buf[i] += rnd() * p->noi;
    if (p->fold > 0.0f) { float k = (0.16f + p->fold * (0.15f + 0.85f * v->fe) * 0.55f) * 65536.0f; for (i = 0; i < NB; i++) buf[i] = sinq((uint32_t)(int32_t)(buf[i] * k) << 16) * 0.8f; }
    if (p->rm > 0.0f) { uint32_t r = v->ph[6], di = (uint32_t)(clampf(inc * p->rmr, 0.0f, 0.9f) * F32); float d = p->rm * 1.5f, e = 1.0f - p->rm; for (i = 0; i < NB; i++) { r += di; buf[i] *= e + d * sint(r); } v->ph[6] = r; }

    if (p->cut < 17000.0f) {
        float g, a1, a2, s1 = v->f1, s2 = v->f2;
        {
            float oct = p->ef * v->fe + p->lf * lfo + p->vf * (v->vel - 0.7f) * 3.0f + p->kt * (v->cp + (float)(p->oct * 12) - 60.0f) * (1.0f / 12.0f);
            v->fg = g = r_fm_tanf(3.14159265f * clampf(p->cut * r_fm_exp2f(oct), 30.0f, SR * 0.44f) / SR);
            v->fa = 1.0f / (1.0f + g * (g + 2.0f - 1.93f * p->res)); v->fa2 = g * v->fa;
            v->fb1 = 1.0f / (1.0f + g * (g + 1.5f)); v->fb2 = g * v->fb1;
        }
        g = v->fg; a1 = v->fa; a2 = v->fa2;
        if (p->drv > 0.0f) {
            float dr = 1.0f + p->drv * 4.0f, idr = p->idrv;
            for (i = 0; i < NB; i++) buf[i] = sat(buf[i] * dr) * idr;
        }
        if (!p->pol2) {
            float b1 = v->fb1, b2 = v->fb2, t1 = v->f3, t2 = v->f4;
            float *y = buf, *e = buf + NB;
#define LP4(k) { float v1 = a1 * s1 + a2 * (y[k] - s2), v2 = s2 + g * v1, w1, w2; s1 = v1 + v1 - s1; s2 = v2 + v2 - s2; \
                w1 = b1 * t1 + b2 * (v2 - t2); w2 = t2 + g * w1; t1 = w1 + w1 - t1; t2 = w2 + w2 - t2; y[k] = w2; }
            do { LP4(0) LP4(1) LP4(2) LP4(3) y += 4; } while (y != e);
            v->f3 = t1; v->f4 = t2;
        } else {
            float *y = buf, *e = buf + NB;
#define LP2(k) { float v1 = a1 * s1 + a2 * (y[k] - s2), v2 = s2 + g * v1; s1 = v1 + v1 - s1; s2 = v2 + v2 - s2; y[k] = v2; }
            do { LP2(0) LP2(1) LP2(2) LP2(3) y += 4; } while (y != e);
        }
        v->f1 = s1; v->f2 = s2;
    }

    target = v->env * (0.35f + 0.65f * v->vel) * (p->la > 0.0f ? 1.0f - p->la * 0.5f * (1.0f + lfo) : 1.0f) * p->g * o->pg[v->lay ? PART_LAYER : v->part] * 0.3f;
    if (p->tpan > 0.0f || v->t <= dt * 1.5f) { pan = clampf(v->pan + lfo * p->tpan, -1.0f, 1.0f); v->gl = r_fm_sqrtf(0.5f * (1.0f - pan)); v->gr = r_fm_sqrtf(0.5f * (1.0f + pan)); }
    gl = v->gl; gr = v->gr; i = v->lay ? PART_LAYER : v->part; bl = o->v[i][0]; br = o->v[i][1];
    da = (target - v->amp) * (1.0f / NB); a = v->amp; v->amp = target;
    if (!o->on[i]) { o->on[i] = 1; for (i = 0; i < NB; i++) { float x; a += da; x = buf[i] * a; bl[i] = x * gl; br[i] = x * gr; } }
    else {
        const float *y = buf, *e = buf + NB;
#define PAN1(k) { float x; a += da; x = y[k] * a; bl[k] += x * gl; br[k] += x * gr; }
        do { PAN1(0) PAN1(1) PAN1(2) PAN1(3) y += 4; bl += 4; br += 4; } while (y != e);
    }
}

/* A part's voices, mixed: its high-pass, then on to the dry sound, the chorus, the echo and the reverb (half rate: they
 * get every pair of samples averaged). */
static PLAT_RAM_CODE void part_out(bus_t *o, uint32_t k, const patch_t *p)
{
    float *L = o->v[k][0], *R = o->v[k][1], ch = p->ch, dry = 1.0f - ch * 0.5f, dl = p->dl * 0.5f, rv = p->rv * 0.36f * 0.72f;
    uint32_t i, c;
    if (p->hp > 0.0f) for (c = 0; c < 2; c++) { float *b = o->v[k][c], h = o->hp[k][c], g = p->khp; for (i = 0; i < NB; i++) { h += (b[i] - h) * g; b[i] -= h; } o->hp[k][c] = h; }
    for (i = 0; i < NB; i++) { o->d[0][i] += L[i] * dry; o->d[1][i] += R[i] * dry; }
    if (ch > 0.0f) for (i = 0; i < NB; i++) { o->c[0][i] += L[i] * ch; o->c[1][i] += R[i] * ch; }
    if (dl > 0.0f || rv > 0.0f)
        for (i = 0; i < NB / 2; i++) { float x = L[2 * i] + L[2 * i + 1], y = R[2 * i] + R[2 * i + 1]; o->e[0][i] += x * dl; o->e[1][i] += y * dl; o->r[i] += (x + y) * rv; }
}

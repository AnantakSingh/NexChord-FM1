/* NexChord FM1: drawing. Everything is in screen coordinates; the screen goes out in strips.
 * SPDX-License-Identifier: MIT */
#include "font.h"

typedef struct { uint8_t r, g, b; } rgb_t;
static uint32_t skin_i;
static rgb_t skin(uint32_t k) { rgb_t c; const uint8_t *p = SKIN[skin_i][k]; c.r = p[0]; c.g = p[1]; c.b = p[2]; return c; }
static rgb_t mix(rgb_t a, rgb_t b, uint32_t t) { rgb_t c; c.r = (uint8_t)(a.r + ((int32_t)(b.r - a.r) * (int32_t)t >> 8)); c.g = (uint8_t)(a.g + ((int32_t)(b.g - a.g) * (int32_t)t >> 8)); c.b = (uint8_t)(a.b + ((int32_t)(b.b - a.b) * (int32_t)t >> 8)); return c; }
static uint16_t c565(rgb_t c) { return RGB(c.r, c.g, c.b); }
#define INK RGB(27, 23, 20)
#define INK2 RGB(44, 37, 32)
#define INK3 RGB(74, 63, 54)
#define CREAM RGB(255, 238, 219)
#define SAND RGB(196, 172, 146)
#define LAMP RGB(255, 138, 60)
#define RED RGB(240, 82, 56)
static const uint16_t KNOBC[4] = {RGB(255, 150, 92), RGB(255, 200, 94), RGB(120, 204, 184), RGB(140, 184, 224)};

static inline void blend(int32_t x, int32_t y, uint32_t c, uint32_t a)        /* a 0..15 over what is there */
{
    uint16_t *p;
    uint32_t d, r, g, b;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a) return;
    p = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    if (a >= 15u) { *p = swap16(c); return; }
    d = swap16(*p); a += a >> 3;
    r = ((d >> 11) * (16u - a) + (c >> 11) * a) >> 4; g = ((d >> 5 & 63u) * (16u - a) + (c >> 5 & 63u) * a) >> 4; b = ((d & 31u) * (16u - a) + (c & 31u) * a) >> 4;
    *p = swap16(r << 11 | g << 5 | b);
}
static int32_t tx(int32_t x, int32_t y, const face_t *f, const char *s, uint16_t c)
{
    for (; *s; s++) {
        uint32_t i = f->map[(uint8_t)*s & 127u];
        const glyph_t *g;
        if (i == 255u) continue;
        g = &f->g[i];
        if (y + g->y + g->h + cv_oy > cv_y0 && y + g->y + cv_oy < cv_y1) {
            const uint8_t *d = f->d + g->off;
            uint32_t r, k, rb = (g->w + 1u) / 2u;
            for (r = 0; r < g->h; r++, d += rb)
                for (k = 0; k < g->w; k++) blend(x + g->x + (int32_t)k, y + g->y + (int32_t)r, c, k & 1u ? d[k >> 1] >> 4 : d[k >> 1] & 15u);
        }
        x += g->adv;
    }
    return x;
}
static int32_t tw(const face_t *f, const char *s) { int32_t w = 0; for (; *s; s++) { uint32_t i = f->map[(uint8_t)*s & 127u]; if (i != 255u) w += f->g[i].adv; } return w; }
static void txr(int32_t x, int32_t y, const face_t *f, const char *s, uint16_t c) { tx(x - tw(f, s), y, f, s, c); }
static void txc(int32_t x, int32_t y, const face_t *f, const char *s, uint16_t c) { tx(x - tw(f, s) / 2, y, f, s, c); }
static int32_t txs(int32_t x, int32_t y, const face_t *f, const char *s, uint16_t c, int32_t o) { tx(x + o, y + o, f, s, INK); return tx(x, y, f, s, c); }
static void txfit(int32_t x, int32_t y, int32_t w, const face_t *f, const char *s, uint16_t c)   /* cut to a width */
{
    char t[32];
    uint32_t n = 0;
    while (s[n] && n < 31u) { t[n] = s[n]; n++; }
    t[n] = 0;
    while (n && tw(f, t) > w) t[--n] = 0;
    while (n && t[n - 1u] == ' ') t[--n] = 0;
    tx(x, y, f, t, c);
}
static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)       /* a block with softened corners */
{
    if (w < 3 || h < 3) { cv_rect(x, y, w, h, c); return; }
    cv_rect(x + 1, y, w - 2, h, c); cv_rect(x, y + 1, 1, h - 2, c); cv_rect(x + w - 1, y + 1, 1, h - 2, c);
}
static void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, uint32_t a)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1, n = dx > dy ? dx : dy, i;
    for (i = 0; i <= n; i++) blend(n ? x0 + (x1 - x0) * i / n : x0, n ? y0 + (y1 - y0) * i / n : y0, c, a);
}

/* ---- The sky: the app's sunset, dithered down to the panel's colours ---- */
#define HORIZON 116
static uint8_t sunw[96];                                       /* half-widths of the sun by row, for the radius last drawn */
static int32_t sun_r = -1;
static void sky(int32_t sunx, int32_t r, int dim)
{
    static const uint8_t DT[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    rgb_t s1 = skin(0), s2 = skin(1), s3 = skin(2), su = skin(3), su2 = skin(4), ink = {20, 17, 15};
    int32_t y, x, cy = 84;
    if (r > 47) r = 47;
    if (r != sun_r) { sun_r = r; for (y = -r; y < r; y++) sunw[y + r] = (uint8_t)(fm_sqrtf((float)(r * r - y * y)) + 0.5f); }
    for (y = -cv_oy; y < -cv_oy + (int32_t)cv_h; y++) {
        uint16_t *p = cv_px + (uint32_t)(y + cv_oy) * cv_w, q[4], sq[4];
        rgb_t c, sc = {0, 0, 0};
        int32_t half = 0, k;
        uint32_t i;
        if (y < HORIZON) c = y < 66 ? mix(s1, s2, (uint32_t)(y * 256 / 66)) : mix(s2, s3, (uint32_t)((y - 66) * 256 / (HORIZON - 66)));
        else { c = mix(s3, ink, (uint32_t)(150 + (y - HORIZON) * 4 > 256 ? 256 : 150 + (y - HORIZON) * 4)); }
        if (dim) c = mix(c, ink, 178);
        if (r > 0 && y < HORIZON && y >= cy - r && y < cy + r) {
            int32_t below = y - (cy - 6), band = 8;
            half = sunw[y - cy + r];
            if (below >= 0 && below % band < 1 + below / 7) half = 0;   /* the slits, wider going down */
            sc = mix(su2, su, (uint32_t)((y - (cy - r)) * 256 / (r + 30) > 256 ? 256 : (y - (cy - r)) * 256 / (r + 30)));
            if (dim) sc = mix(sc, ink, 178);
        }
        for (i = 0; i < 4u; i++) {
            uint32_t d = DT[y & 3][i];
            #define DQ(v, m) ((v) + ((d * (m)) >> 4) > 255u ? 255u : (v) + ((d * (m)) >> 4))
            q[i] = swap16(RGB(DQ(c.r, 8u), DQ(c.g, 4u), DQ(c.b, 8u))); sq[i] = swap16(RGB(DQ(sc.r, 8u), DQ(sc.g, 4u), DQ(sc.b, 8u)));
        }
        for (x = 0; x < 240; x++) p[x] = q[x & 3];
        if (half) for (k = sunx - half; k < sunx + half; k++) if ((uint32_t)k < 240u) p[k] = sq[k & 3];
    }
    if (!dim) {                                                /* the plain below it, in perspective */
        uint16_t c = c565(mix(s3, su, 90));
        for (x = -7; x <= 7; x++) line(sunx + x * 14, HORIZON, sunx + x * 44, 142, c, 4);
        cv_rect(0, HORIZON, 240, 1, c); line(0, HORIZON + 4, 239, HORIZON + 4, c, 5); line(0, HORIZON + 11, 239, HORIZON + 11, c, 5);
    }
}

/* ---- Dials ---- */
#define DIAL 33
static uint8_t dang[DIAL][DIAL], dcov[DIAL][DIAL];             /* each pixel's place round the arc 0..200, and its cover 0..15 */
static float atan_turn(float y, float x)                       /* angle in turns, 0..1 */
{
    float a = fm_fabsf(x) > fm_fabsf(y) ? y / x : x / y, r = 0.1591549f * a / (1.0f + 0.28f * a * a);
    if (fm_fabsf(x) > fm_fabsf(y)) r = x > 0.0f ? r : r + 0.5f; else r = y > 0.0f ? 0.25f - r : 0.75f - r;
    return r < 0.0f ? r + 1.0f : r;
}
static void dial_init(void)
{
    int32_t x, y;
    for (y = 0; y < DIAL; y++) for (x = 0; x < DIAL; x++) {
        float dx = (float)(x - DIAL / 2), dy = (float)(y - DIAL / 2), d = fm_sqrtf(dx * dx + dy * dy), t, c;
        c = d > 13.5f ? 16.5f - d : d - 10.5f; c = fm_clampf(c, 0.0f, 1.0f);
        t = atan_turn(dx, -dy) + 0.5f; if (t >= 1.0f) t -= 1.0f;               /* 0 at the bottom, clockwise */
        t = (t - 0.13f) / 0.74f;
        dcov[y][x] = t < -0.012f || t > 1.012f ? 0u : (uint8_t)(c * 15.0f + 0.5f);
        dang[y][x] = (uint8_t)(fm_clampf(t, 0.0f, 1.0f) * 200.0f);
    }
}
static void dial(int32_t x, int32_t y, int32_t v, int centre, uint16_t c, uint16_t back)      /* v 0..100; centre: from the middle */
{
    int32_t i, j, a = centre ? (v < 50 ? v * 2 : 100) : 0, b = centre ? (v > 50 ? v * 2 : 100) : v * 2;
    if (centre) { if (a > 97) a = 97; if (b < 103) b = 103; }
    for (j = 0; j < DIAL; j++) for (i = 0; i < DIAL; i++) if (dcov[j][i]) blend(x + i, y + j, v >= 0 && dang[j][i] >= a && dang[j][i] <= b ? c : back, dcov[j][i]);
}

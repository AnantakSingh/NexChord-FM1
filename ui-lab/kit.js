// A 240 x 240 screen drawn the way the FM-1 would: 16-bit colour, bitmap type, flat shapes. It also counts what changed
// between two pictures, which is what the FM-1 would have to send to its panel.
import FONTS from './fonts.js';
export const N = 240, F = {};
for (const k in FONTS) {
  const f = FONTS[k], b = atob(f.d), n = new Uint8Array(b.length * 2);
  for (let i = 0; i < b.length; i++) { const v = b.charCodeAt(i); n[i * 2] = v & 15; n[i * 2 + 1] = v >> 4; }
  F[k] = { ...f, d: n };
}
export const hex = (c) => parseInt(c.slice(1), 16);
export const clamp = (v, a = 0, b = 1) => v < a ? a : v > b ? b : v;
export const lerp = (a, b, t) => a + (b - a) * t;
export const out3 = (t) => 1 - (1 - clamp(t)) ** 3;
export const back = (t) => { t = clamp(t); return 1 + 2.4 * (t - 1) ** 3 + 1.4 * (t - 1) ** 2; };
export const spring = (t) => t <= 0 ? 0 : 1 - Math.exp(-6 * t) * Math.cos(13 * t);
export const hash = (n) => { n = Math.sin(n * 127.1) * 43758.5453; return n - Math.floor(n); };
export const mix = (a, b, t) => { t = clamp(t); let c = 0; for (const s of [16, 8, 0]) c |= Math.round(lerp(a >> s & 255, b >> s & 255, t)) << s; return c; };

export class Screen {
  constructor(w = N, h = N) { this.w = w; this.h = h; this.p = new Int32Array(w * h); this.was = new Int32Array(w * h).fill(-1); this.clip(); }
  clip(x = 0, y = 0, w = this.w, h = this.h) { this.x0 = Math.max(0, x | 0); this.y0 = Math.max(0, y | 0); this.x1 = Math.min(this.w, x + w | 0); this.y1 = Math.min(this.h, y + h | 0); }
  dot(i, c, a) {
    if (a >= 1) { this.p[i] = c; return; }
    const d = this.p[i], k = a * 256 | 0, q = 256 - k;
    this.p[i] = ((d >> 16) * q + (c >> 16) * k >> 8) << 16 | ((d >> 8 & 255) * q + (c >> 8 & 255) * k >> 8) << 8 | (d & 255) * q + (c & 255) * k >> 8;
  }
  rect(x, y, w, h, c, a = 1) {
    x = Math.round(x); y = Math.round(y); w = Math.round(w); h = Math.round(h);
    const x1 = Math.min(this.x1, x + w), y1 = Math.min(this.y1, y + h);
    for (let j = Math.max(this.y0, y); j < y1; j++) for (let i = Math.max(this.x0, x); i < x1; i++) this.dot(j * this.w + i, c, a);
  }
  fade(y0, y1, stops) {                                      // bands of colour from top to bottom
    for (let y = Math.max(this.y0, y0); y < Math.min(this.y1, y1); y++) {
      const t = (y - y0) / (y1 - y0) * (stops.length - 1), k = Math.min(stops.length - 2, t | 0);
      this.rect(0, y, this.w, 1, mix(stops[k], stops[k + 1], t - k));
    }
  }
  shape(x0, y0, x1, y1, c, a, d) {                           // d: the distance to the edge, negative inside
    for (let y = Math.max(this.y0, Math.floor(y0)); y < Math.min(this.y1, Math.ceil(y1) + 1); y++)
      for (let x = Math.max(this.x0, Math.floor(x0)); x < Math.min(this.x1, Math.ceil(x1) + 1); x++) {
        const v = .5 - d(x + .5, y + .5); if (v > 0) this.dot(y * this.w + x, c, v >= 1 ? a : v * a);
      }
  }
  disc(x, y, r, c, a = 1) { if (r > 0) this.shape(x - r, y - r, x + r, y + r, c, a, (u, v) => Math.hypot(u - x, v - y) - r); }
  ring(x, y, r, t, c, a = 1) { this.shape(x - r - t, y - r - t, x + r + t, y + r + t, c, a, (u, v) => Math.abs(Math.hypot(u - x, v - y) - r) - t / 2); }
  arc(x, y, r, t, a0, a1, c) {                               // clockwise from a0 to a1, in turns, 0 at the top
    this.shape(x - r - t, y - r - t, x + r + t, y + r + t, c, 1, (u, v) => { let g = Math.atan2(u - x, y - v) / 6.28319; g -= Math.floor(g - a0); return g > a1 ? 9 : Math.abs(Math.hypot(u - x, v - y) - r) - t / 2; });
  }
  oval(x, y, rx, ry, c, a = 1) { if (rx > .3 && ry > .3) this.shape(x - rx, y - ry, x + rx, y + ry, c, a, (u, v) => (Math.hypot((u - x) / rx, (v - y) / ry) - 1) * Math.min(rx, ry)); }
  round(x, y, w, h, r, c, a = 1) {
    if (w <= 0 || h <= 0) return; r = Math.min(r, w / 2, h / 2); const cx = x + w / 2, cy = y + h / 2, hx = w / 2 - r, hy = h / 2 - r;
    this.shape(x, y, x + w, y + h, c, a, (u, v) => { const p = Math.abs(u - cx) - hx, q = Math.abs(v - cy) - hy; return Math.hypot(Math.max(p, 0), Math.max(q, 0)) + Math.min(Math.max(p, q), 0) - r; });
  }
  line(x0, y0, x1, y1, t, c, a = 1) {
    const dx = x1 - x0, dy = y1 - y0, L = dx * dx + dy * dy || 1, m = t / 2;
    this.shape(Math.min(x0, x1) - m, Math.min(y0, y1) - m, Math.max(x0, x1) + m, Math.max(y0, y1) + m, c, a, (u, v) => { const k = clamp(((u - x0) * dx + (v - y0) * dy) / L); return Math.hypot(u - x0 - k * dx, v - y0 - k * dy) - m; });
  }
  poly(P, c, a = 1) {
    const X = P.map((p) => p[0]), Y = P.map((p) => p[1]), n = P.length;
    this.shape(Math.min(...X), Math.min(...Y), Math.max(...X), Math.max(...Y), c, a, (u, v) => {
      let d = 1e9, s = 1;
      for (let i = 0, j = n - 1; i < n; j = i++) {
        const ex = P[j][0] - P[i][0], ey = P[j][1] - P[i][1], wx = u - P[i][0], wy = v - P[i][1], k = clamp((wx * ex + wy * ey) / (ex * ex + ey * ey || 1));
        d = Math.min(d, (wx - ex * k) ** 2 + (wy - ey * k) ** 2);
        const A = v >= P[i][1], B = v < P[j][1], C = ex * wy > ey * wx; if ((A && B && C) || (!A && !B && !C)) s = -s;
      }
      return s * Math.sqrt(d);
    });
  }
  petal(x, y, ang, len, wid, c, a = 1) {                     // from its root at x,y outwards; ang in turns, 0 at the top
    const s = Math.sin(ang * 6.28319), k = -Math.cos(ang * 6.28319), P = [];
    for (let i = 0; i <= 12; i++) { const t = i / 12, w = Math.sin(Math.PI * t ** .72) * wid / 2; P.push([x + s * len * t - k * w, y + k * len * t + s * w]); }
    for (let i = 11; i > 0; i--) { const t = i / 12, w = Math.sin(Math.PI * t ** .72) * wid / 2; P.push([x + s * len * t + k * w, y + k * len * t - s * w]); }
    this.poly(P, c, a);
  }
  sprite(rows, x, y, k, pal) { rows.forEach((r, j) => { for (let i = 0; i < r.length; i++) if (r[i] !== '.') this.rect(x + i * k, y + j * k, k, k, pal[r[i]]); }); }
  width(f, s, k = 1) { let w = 0; for (const c of String(s)) { const g = F[f].g[c]; if (g) w += g[3] * k; } return w; }
  // al: 0 left, 1 centre, 2 right; w: the most it may take; y is the top of its capitals
  text(f, s, x, y, c, { al = 0, k = 1, w = 999, a = 1 } = {}) {
    const face = F[f]; s = String(s); while (s && this.width(f, s, k) > w) s = s.slice(0, -1).trimEnd();
    x = Math.round(al ? x - this.width(f, s, k) * al / 2 : x); y = Math.round(y);
    for (const ch of s) {
      const g = face.g[ch]; if (!g) continue;
      for (let j = 0; j < g[2]; j++) for (let i = 0; i < g[1]; i++) {
        const v = face.d[g[0] + j * g[1] + i]; if (!v) continue;
        if (k > 1) { this.rect(x + (g[4] + i) * k, y + (g[5] + j) * k, k, k, c, a); continue; }
        const X = x + g[4] + i, Y = y + g[5] + j; if (X >= this.x0 && X < this.x1 && Y >= this.y0 && Y < this.y1) this.dot(Y * this.w + X, c, v / 15 * a);
      }
      x += g[3] * k;
    }
    return x;
  }
  // Puts the picture on a canvas's ImageData; returns how much of the panel changed (0 to 1), counted in 8 x 8 tiles.
  show(img) {
    const { p, was, w, h } = this, o = img.data, tiles = new Uint8Array(Math.ceil(w / 8) * Math.ceil(h / 8)), tw = Math.ceil(w / 8);
    for (let i = 0; i < p.length; i++) {
      const c = p[i], r = c >> 19 & 31, g = c >> 10 & 63, b = c >> 3 & 31, q = r << 11 | g << 5 | b;
      if (q !== was[i]) { was[i] = q; tiles[((i / w | 0) >> 3) * tw + (i % w >> 3)] = 1; const j = i * 4; o[j] = r * 255 / 31; o[j + 1] = g * 255 / 63; o[j + 2] = b * 255 / 31; o[j + 3] = 255; }
    }
    let n = 0; for (const t of tiles) n += t; return n / tiles.length;
  }
}

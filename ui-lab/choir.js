// Choir: every note of the chord is a singer.
import { hex, mix, clamp, lerp, back, spring, hash } from './kit.js';
import { DRUMS, PARTS, FX } from './song.js';
const C = Object.fromEntries(Object.entries({ bg: '#ff6a55', bg2: '#ff8a6b', ink: '#3a1140', cream: '#fff2d9', sun: '#ffc83a', teal: '#12b3a0', pink: '#ffb5cc', blue: '#5a8dff', white: '#ffffff', deep: '#d8432f' }).map(([k, v]) => [k, hex(v)]));
const COL = [C.sun, C.teal, C.pink, C.blue, C.cream];
const blink = (m, i) => { const t = (m.now + i * 1.7) % 4.3; return t < .14 ? .12 : 1; };
// a singer: x is its middle, y its feet
function singer(s, m, x, y, w, h, c, { open = 0, look = 0, up = 0, i = 0, asleep = 0, mad = 0, eyes = 1 } = {}) {
  s.round(x - w / 2, y - h, w, h + 14, w / 2, c); const ey = y - h + w * .46, d = w * .2, r = Math.max(2.4, w * .13);
  if (asleep) { for (const q of [-1, 1]) s.arc(x + q * d, ey, r, 1.8, .3, .7, C.ink); s.oval(x, ey + w * .27, 2.4, 1.8, C.ink); return; }
  for (const q of [-1, 1]) { const b = blink(m, i); s.oval(x + q * d, ey, r, r * b, C.white); if (b > .5) s.disc(x + q * d + look * r * .4, ey - up * r * .4, r * .58, C.ink); if (mad) s.line(x + q * d * 1.9, ey - r * 1.7, x + q * d * .5, ey - r * .8, 2.4, C.ink); }
  const my = ey + w * .3; if (open < .12) s.arc(x, my - w * .1, w * .12, 1.8, .3, .7, C.ink);
  else { s.oval(x, my, w * .1 + open * w * .05, w * .05 + open * w * .15, C.ink); if (open > .45) s.oval(x, my + open * w * .1, w * .07, w * .04, C.deep); }
}
const face = (s, x, y, c, more) => { s.round(x + 1, y + 1, 22, 23, 11, c); for (const q of [-1, 1]) { s.disc(x + 12 + q * 4.5, y + 9, 3, C.white); s.disc(x + 12 + q * 4.5, y + 9, 1.6, C.ink); } more?.(x + 12, y + 16.5); };
const icons = {
  chord: (s, x, y) => face(s, x, y, C.sun, (a, b) => s.oval(a, b, 3, 4, C.ink)),
  beat: (s, x, y) => { s.round(x + 2, y + 9, 20, 14, 4, C.teal); s.oval(x + 12, y + 10, 10, 4, C.cream); s.line(x + 3, y + 1, x + 9, y + 8, 2.2, C.ink); s.line(x + 21, y + 1, x + 15, y + 8, 2.2, C.ink); s.disc(x + 8, y + 17, 1.6, C.ink); s.disc(x + 16, y + 17, 1.6, C.ink); },
  parts: (s, x, y) => { s.round(x, y + 9, 9, 15, 4.5, C.pink); s.round(x + 15, y + 6, 9, 18, 4.5, C.teal); s.round(x + 7, y + 2, 10, 22, 5, C.sun); for (const [a, b] of [[4.5, 14], [19.5, 11], [12, 8]]) { s.disc(x + a - 1.8, y + b, 1.2, C.ink); s.disc(x + a + 1.8, y + b, 1.2, C.ink); } },
  fx: (s, x, y) => { s.round(x + 1, y + 1, 22, 23, 11, C.pink); for (const q of [-1, 1]) { s.ring(x + 12 + q * 4.7, y + 10, 3.3, 1.2, C.ink); s.disc(x + 12 + q * 4.7, y + 10, 1.1, C.ink); } s.line(x + 8, y + 18, x + 12, y + 16, 1.8, C.ink); s.line(x + 12, y + 16, x + 16, y + 18, 1.8, C.ink); },
  sound: (s, x, y) => { face(s, x, y, C.blue, (a, b) => { s.disc(a + 3, b, 2.2, C.ink); }); s.disc(x + 21, y + 21, 2, C.cream); s.line(x + 22.4, y + 21, x + 22.4, y + 14, 1.5, C.cream); },
  songs: (s, x, y) => { s.disc(x + 12, y + 12, 11.5, C.ink); s.disc(x + 12, y + 12, 6, C.sun); s.disc(x + 10, y + 11, 1, C.ink); s.disc(x + 14, y + 11, 1, C.ink); s.arc(x + 12, y + 12.5, 2.4, 1.2, .3, .7, C.ink); } };
function top(s, m, ink = C.ink) {
  if (m.play) s.poly([[10, 6], [19, 11.5], [10, 17]], ink); else s.round(10, 7, 9, 9, 2, ink);
  s.text('choir.s', m.song.name, 26, 7, ink, { w: 120 }); s.text('choir.s', String(m.song.bpm), 206, 7, ink, { al: 2 });
  const b = m.batt; s.disc(222, 11, 8.5, b < 2 ? C.white : C.cream); s.disc(219.4, 9.5, 1.3, C.ink); s.disc(224.6, 9.5, 1.3, C.ink); s.arc(222, b < 2 ? 16.5 : 11.5, 3.2, 1.5, b < 2 ? -.18 : .3, b < 2 ? .18 : .7, C.ink);
}
const EYES = ['Filter', 'Motion', 'Space', 'Pump'];
function home(s, m) {
  s.rect(0, 0, 240, 240, C.bg); s.oval(120, 172, 150, 62, C.bg2); const c = m.cur, n = c.notes.length, w = n > 4 ? 40 : n > 3 ? 44 : 50, x0 = 120 - (n - 1) * (w + 3) / 2;
  const pop = m.rt < 1.2 ? spring(m.rt) : 1; let e = s.text('choir.x', c.name[0], 14, 31, C.ink); s.text('choir.x', c.name[0], 11, 28, C.cream); if (c.name[1]) { s.text('choir.l', c.name[1], e + 3, 30, C.ink); e = s.text('choir.l', c.name[1], e + 1, 28, C.cream); }
  s.text('choir.l', c.q, e + 6, c.name[1] ? 51 : 30, C.ink); s.text('choir.s', m.keyShort, 230, 31, C.ink, { al: 2 });
  c.notes.forEach((v, i) => {
    const t = clamp(m.ct * 3.2 - i * .16), was = m.prev?.notes[i], h1 = 42 + (v % 24) * 1.9, h0 = was === undefined ? 0 : 42 + (was % 24) * 1.9, beat = m.kick * 5, sing = m.amp > .06 ? clamp(m.amp * (.65 + .35 * Math.sin(m.now * (4 + i) + i * 2))) : 0;
    singer(s, m, x0 + i * (w + 3), 163, w + m.kick * 2, Math.max(4, (lerp(h0, h1, back(t)) - beat) * pop), COL[i % 5], { open: sing, up: .7, look: Math.sin(m.now * .8 + i * 2) * .7, i });
  });
  s.rect(0, 162, 240, 78, C.ink); c.spell.forEach((t, i) => s.text('choir.s', t, x0 + i * (w + 3), 166, C.cream, { al: 1 }));
  m.list.forEach((q, i) => { const on = m.ci === i && !m.held, x = 8 + i * 57; s.round(x, 181, 53, 17, 8, on ? C.sun : mix(C.ink, C.bg, .22)); if (on) s.disc(x + 6 + (m.pos % 16) / 16 * 41, 197, 2.6, C.cream); s.text('choir.s', q.name + q.q, x + 26.5, 184, on ? C.ink : C.pink, { al: 1, w: 50 }); });
  EYES.forEach((t, i) => { const x = 34.5 + i * 57, a = (m.dial[i] / 100 * .75 - .375) * 6.2832; s.disc(x, 213, 11, C.white); s.disc(x + Math.sin(a) * 5.6, 213 - Math.cos(a) * 5.6, 4.8, C.ink); s.disc(x + Math.sin(a) * 5.6 + 1.6, 213 - Math.cos(a) * 5.6 - 1.7, 1.3, C.white); s.text('choir.s', t, x, 226, C.pink, { al: 1 }); });
  top(s, m);
}
const head = (s, m, k, t) => { s.round(6, 25, 32, 30, 9, C.white); icons[k](s, 10, 28); s.text('choir.m', t, 46, 33, m.page === 'beat' ? C.cream : C.ink); };
function beat(s, m) {
  s.rect(0, 0, 240, 240, C.ink); top(s, m, C.cream); head(s, m, 'beat', 'Beat'); s.text('choir.s', m.secName, 230, 35, C.pink, { al: 2 });
  m.beat.forEach((r, j) => { const y = 71 + j * 22, e = m.env[j]; s.round(4, y - 10, 232, 20, 10, mix(C.ink, C.pink, .13)); s.clip(4, y - 13, 28, 23); singer(s, { now: m.now }, 17, y + 8 - e * 5, 19, 17, COL[j % 5], { open: e, i: j }); s.clip();
    r.forEach((v, i) => { const now = m.play && m.step === i, x = 40 + i * 12 + (i >> 2) * 1.5; v ? s.disc(x, y, 4.6 + (now ? 1.6 : 0), now ? C.white : COL[j % 5]) : s.disc(x, y, now ? 3 : 1.7, now ? C.cream : mix(C.ink, C.pink, .45)); }); });
}
function parts(s, m) {
  s.rect(0, 0, 240, 240, C.pink); top(s, m); head(s, m, 'parts', 'Parts');
  PARTS.forEach((n, i) => { const x = 26 + i * 47, z = m.mute[i], a = i === 4 ? Math.max(m.kick, m.snare) : m.amp * (.6 + .4 * Math.sin(m.now * 5 + i * 2)); singer(s, m, x, 212, 42, 38 + m.lv[i] * 1.05 - (z ? 0 : m.kick * 4), z ? mix(C.pink, C.ink, .35) : [C.sun, C.blue, C.cream, C.teal, C.bg][i], { open: a, i, asleep: z, look: i < 2 ? .5 : i > 2 ? -.5 : 0 });
    if (z) for (let k = 0; k < 3; k++) { const t = (m.now * .5 + k / 3) % 1; s.text('choir.s', 'z', x + 10 + t * 10, 212 - 48 - m.lv[i] * 1.05 - t * 22, C.ink, { a: 1 - t }); } });
  s.rect(0, 211, 240, 29, C.ink); PARTS.forEach((n, i) => s.text('choir.s', n, 26 + i * 47, 219, m.mute[i] ? mix(C.ink, C.pink, .6) : C.cream, { al: 1, w: 46 }));
}
function fx(s, m) {
  s.rect(0, 0, 240, 240, C.sun); top(s, m); head(s, m, 'fx', 'Effects');
  FX.forEach((n, i) => {
    const x = 6 + (i & 1) * 116, y = 60 + (i >> 1) * 89, v = m.fx[i] / 100, bg = [C.teal, C.blue, C.bg, C.pink][i], cx = x + 56, f = y + 60; s.round(x, y, 112, 84, 14, bg); s.clip(x, y + 2, 112, 58);
    const sing = m.amp * (.7 + .3 * Math.sin(m.now * 5));
    if (i === 0) for (let k = 3; k >= 0; k--) { const q = k ? mix(C.sun, bg, 1 - v * (.95 - k * .22)) : C.sun; if (!k || v > .04) singer(s, m, x + 26 + k * 21, f, 32 - k * 3, 40 - k * 5 + Math.sin(m.now * 6 - k * 1.1) * 2, q, { open: k ? sing * .7 : sing, i: 0, look: .8 }); }
    if (i === 1) { for (let k = 4; k > 0; k--) s.ring(cx, f - 14, 14 + k * 11 + (m.now * 14 % 11), 2.4, C.white, v * (1 - k * .2)); singer(s, m, cx, f, 30, 34, C.cream, { open: sing, i: 2 }); }
    if (i === 2) { const q = v * 2.4; singer(s, m, cx + Math.sin(m.now * 60) * q, f, 46, 44 + Math.sin(m.now * 47) * q, mix(C.sun, C.deep, v * 1.2), { open: .3 + v * .7, mad: v > .25, i: 3 }); if (v > .5) for (const k of [-1, 1]) for (let j = 0; j < 2; j++) { const t = (m.now * 1.6 + j / 2) % 1; s.disc(cx + k * (26 + t * 14), f - 34 - t * 14, 5 * (1 - t) + 1, C.cream, 1 - t); } }
    if (i === 3) { const k = 1 + Math.round(v * 5), g = 40; for (let b = 0; b < g; b += k) for (let a = 0; a < g; a += k) { const u = (a + k / 2 - 20) / 19, w = (b + k / 2 - 20) / 19; if (u * u + Math.max(0, -w) ** 2 > 1 && w < 0 || Math.abs(u) > 1) continue; const eye = Math.abs(Math.abs(u) - .4) < .2 && Math.abs(w + .2) < .22, mo = Math.abs(u) < .28 && Math.abs(w - .45) < .1 + sing * .2; s.rect(cx - 20 + a, f - 40 + b, k, k, eye || mo ? C.ink : C.teal); } }
    s.clip(); s.rect(x, f, 112, 10, C.ink); s.round(x, f, 112, 24, 12, C.ink); s.text('choir.s', n, x + 11, f + 7, C.cream); s.round(x + 66, f + 9, 37, 6, 3, mix(C.ink, bg, .4)); s.round(x + 66, f + 9, 6 + 31 * v, 6, 3, bg);
  });
}
export default { id: 'choir', name: 'Choir', ground: '#ff6a55', ink: '#3a1140', accent: '#ffc83a', onAccent: '#3a1140', css: '900 1em "Grandstander", "Trebuchet MS", sans-serif',
  idea: 'Every note in the chord is a singer. High notes stand tall, everyone breathes with the beat, and muted parts fall asleep.',
  mood: 'The funniest one, and the easiest to love in a video.', faces: [['Grandstander', 'Everything, in one friendly hand']], fonts: ['choir.s', 'choir.m', 'choir.l', 'choir.x'],
  colours: ['#ff6a55', '#3a1140', '#ffc83a', '#12b3a0', '#ffb5cc', '#5a8dff'], moves: ['Singers stretch or duck to the next chord', 'Mouths follow the sound, heads dip on the kick', 'Knobs are eyes that look where they point'],
  icons, iconInk: C.ink, iconGround: C.bg, popup(s, m) { s.round(10, 60, 220, 60, 20, C.ink); s.poly([[60, 118], [84, 118], [62, 134]], C.ink); s.text('choir.m', m.pop.a, 26, 74, C.cream); s.text('choir.s', m.pop.b, 26, 99, C.sun); }, pages: { home, beat, parts, fx } };

// Skyline: the song is a city at dusk. Chords are buildings, notes and drum hits are lit windows.
import { hex, mix, clamp, lerp, back, out3, hash } from './kit.js';
import { DRUMS, PARTS, FX } from './song.js';
const C = Object.fromEntries(Object.entries({ night: '#1d1033', plum: '#4a1d55', rose: '#c24a6e', peach: '#ffab7d', sun: '#ffe1a8', wall: '#150b26', wall2: '#2b1840', win: '#ffd27a', cool: '#8fe8d0', dim: '#4d2f5e', text: '#fff1e2', soft: '#e0b4bd', red: '#ff4b55' }).map(([k, v]) => [k, hex(v)]));
const sky = (s, y1 = 178) => s.fade(0, y1, [C.night, C.plum, C.rose, C.peach]);
const windows = (s, x, y, w, h, lit, seed, on = C.win) => { const n = Math.floor((w - 3) / 6), m = Math.floor((h - 4) / 8), g = Math.round((w - n * 6 + 2) / 2); for (let j = 0; j < m; j++) for (let i = 0; i < n; i++) { const q = lit(i, j, n, m, hash(seed + i * 7 + j * 31)); s.rect(x + g + i * 6, y + 5 + j * 8, 4, 5, q === true ? on : q ? mix(C.dim, on, q) : C.dim); } };
const icons = {
  chord: (s, x, y, c) => { s.rect(x + 2, y + 9, 5, 13, c); s.rect(x + 9, y + 2, 6, 20, c); s.rect(x + 17, y + 6, 5, 16, c); s.rect(x + 11, y, 2, 2, c); },
  beat: (s, x, y, c) => { for (let j = 0; j < 3; j++) for (let i = 0; i < 4; i++) if ((i + j * 3) % 4 !== 1) s.rect(x + 1 + i * 6, y + 3 + j * 7, 4, 5, c); },
  parts: (s, x, y, c) => { [14, 9, 18, 6].forEach((h, i) => { s.rect(x + 1 + i * 6, y + 22 - h, 4, h, c); }); s.rect(x, y + 22, 24, 1, c); },
  fx: (s, x, y, c) => { s.poly([[x + 4, y + 22], [x + 9, y + 22], [x + 23, y + 5], [x + 14, y + 1]], c, .55); s.rect(x + 3, y + 19, 8, 4, c); s.disc(x + 7, y + 18, 3, c); },
  sound: (s, x, y, c) => { s.rect(x + 11, y + 8, 2, 14, c); s.line(x + 12, y + 9, x + 6, y + 22, 1.6, c); s.line(x + 12, y + 9, x + 18, y + 22, 1.6, c); s.disc(x + 12, y + 7, 2.4, c); s.arc(x + 12, y + 7, 6, 1.7, .12, .38, c); s.arc(x + 12, y + 7, 6, 1.7, .62, .88, c); s.arc(x + 12, y + 7, 10, 1.7, .14, .36, c); s.arc(x + 12, y + 7, 10, 1.7, .64, .86, c); },
  songs: (s, x, y, c) => { s.rect(x + 3, y + 4, 18, 18, c); for (let j = 0; j < 3; j++) for (let i = 0; i < 3; i++) s.rect(x + 5 + i * 5, y + 7 + j * 5, 3, 3, C.wall); s.rect(x + 6, y + 1, 12, 3, c); } };
function top(s, m, title) {
  if (m.play) s.poly([[9, 6], [17, 11], [9, 16]], C.win); else s.rect(9, 7, 8, 8, C.soft);
  s.text('sky.s', title ?? m.song.name, 23, 6, C.text, { w: 118 }); s.text('sky.s', m.song.bpm + '  ' + m.keyShort, 207, 6, C.soft, { al: 2 });
  s.rect(213, 6, 18, 10, C.soft); s.rect(214, 7, 16, 8, C.night); s.rect(231, 9, 2, 4, C.soft); for (let i = 0; i < m.batt; i++) s.rect(215 + i * 5, 8, 4, 6, m.batt < 2 ? C.red : C.win);
}
function name(s, m, x, y) {
  const c = m.cur, t = out3(m.ct * 5), dy = (1 - t) * 10; let e = s.text('sky.x', c.name[0], x, y + dy, C.text);
  if (c.name[1]) e = s.text('sky.l', c.name[1], e + 1, y + 2 + dy, C.text);
  const q = s.width('sky.l', c.q); s.text('sky.l', c.q, e + 4, y + (c.name[1] ? 34 : 2) + dy, C.win); return e + 4 + q;
}
function home(s, m) {
  sky(s); const base = 180, run = m.pos / 64, sx = lerp(206, 150, run), sy = lerp(74, 112, run);
  s.disc(sx, sy, 33 + m.kick * 3, mix(C.peach, C.sun, .35)); s.disc(sx, sy, 27 + m.kick * 3, C.sun);
  for (let i = 0; i < 20; i++) s.rect(i * 12, 140 - hash(i + m.n * 9) * 26, 12, 50, mix(C.rose, C.plum, .55));   // the far town
  name(s, m, 10, 32); top(s, m);
  m.list.forEach((c, i) => {
    const w = 54, x = 9 + i * 56, on = m.ci === i && !m.held, grow = back(clamp(m.rt * 2.2 - i * .3)), h = (33 + (c.root * 5 % 12) * 1.4) * (m.rt < 2 ? grow : 1), y = base - h, p = m.pos % 16 / 16;
    s.rect(x, y, w, h + 1, on ? C.wall2 : C.wall); s.rect(x + (i % 2 ? 8 : 26), y - 9, 16, 9, on ? C.wall2 : C.wall);
    windows(s, x, y, w, h - 1, (a, b, n, r, q) => on && m.play ? (a + (r - 1 - b) * n) / (n * r) < p ? true : q < .2 ? .35 : 0 : q < .16 ? .55 : 0, i * 13 + m.n * 40);
    if (i === 1 || i === 3) { const u = x + (i % 2 ? 16 : 34); s.rect(u, y - 16, 1, 8, C.wall); s.disc(u + .5, y - 17, 1.6 + m.snare * 1.6, mix(C.plum, C.red, .3 + m.snare)); }
  });
  s.rect(0, base, 240, 60, C.wall);
  m.list.forEach((c, i) => { const on = m.ci === i && !m.held; if (on) s.rect(9 + i * 56, 182, 54, 15, C.win); s.text('sky.s', c.name + c.q, 36 + i * 56, 184, on ? C.wall : C.soft, { al: 1, w: 52 }); });
  s.text('sky.s', m.cur.spell.join('  '), 11, 110, C.text);
  ['Filter', 'Motion', 'Space', 'Pump'].forEach((n, i) => { const x = 9 + i * 56; s.text('sky.s', n, x + 1, 205, C.soft); for (let k = 0; k < 16; k++) s.rect(x + 1 + (k >> 1) * 6.5, 221 + (k & 1) * 7, 5, 5, k < Math.round(m.dial[i] * .16) ? C.win : C.dim); });
  if (m.rt < .5) s.rect(0, 22, 240, 158, C.night, 1 - m.rt * 2);
}
const head = (s, m, k, t, r) => { icons[k](s, 10, 27, C.win); s.text('sky.m', t, 42, 31, C.text); if (r) s.text('sky.s', r, 230, 35, C.soft, { al: 2 }); };
function beat(s, m) {
  sky(s, 240); top(s, m); head(s, m, 'beat', 'Beat', m.secName);
  s.rect(4, 62, 232, 178, C.wall); s.rect(116, 55, 40, 8, C.wall); s.rect(148, 42, 1, 14, C.wall); s.disc(148.5, 41, 1.7 + m.snare * 1.5, C.red);
  m.beat.forEach((r, j) => { const y = 70 + j * 21; s.text('sky.s', DRUMS[j], 11, y + 2, m.env[j] > .3 ? C.text : C.soft); r.forEach((v, i) => { const now = m.play && m.step === i, x = 55 + i * 11 + (i >> 2) * 1.5; s.rect(x, y, 8, 14, v ? (now ? C.text : C.win) : now ? mix(C.dim, C.cool, .45) : C.wall2); }); });
}
function parts(s, m) {
  sky(s, 240); top(s, m); head(s, m, 'parts', 'Parts', m.mute.some((v) => v) ? 'dark = muted' : '');
  PARTS.forEach((n, i) => { const x = 7 + i * 46, h = 18 + m.lv[i] * 1.22, y = 214 - h, off = m.mute[i], a = i === 4 ? Math.max(m.kick, m.snare) : m.amp; s.rect(x, y, 42, h, C.wall); s.rect(x + 13, y - 7, 16, 7, C.wall); windows(s, x, y, 42, h, (u, v, c, r, q) => off ? 0 : (r - v) / r < .25 + a * .8 * (.6 + q * .5) ? true : q < .1 ? .4 : 0, i * 5, i === 4 ? C.cool : C.win); });
  s.rect(0, 214, 240, 26, C.wall); PARTS.forEach((n, i) => s.text('sky.s', n, 28 + i * 46, 220, m.mute[i] ? mix(C.dim, C.soft, .4) : C.text, { al: 1, w: 44 }));
}
function fx(s, m) {
  sky(s, 240); top(s, m); head(s, m, 'fx', 'Effects'); const w = m.now;
  FX.forEach((n, i) => {
    const x = 6 + (i & 1) * 116, y = 60 + (i >> 1) * 90, v = m.fx[i] / 100, cx = x + 56, g = y + 57; s.rect(x, y, 112, 84, C.night); s.clip(x, y, 112, 57);
    if (i === 0) for (let k = 4; k >= 0; k--) s.disc(x + 22 + k * 19 * (.4 + v * .7), y + 26 + Math.sin(w * 1.5 - k * .7) * 4, 12 - k * 1.2, mix(C.sun, C.night, k ? .35 + k * .15 + (1 - v) * .3 : 0));
    if (i === 1) { for (const q of [-1, 1]) { const a = Math.sin(w * .6 + q) * .3, r = 10 + v * 22; s.poly([[cx + q * 24 - 2, g], [cx + q * 24 + a * 60 - r, y - 6], [cx + q * 24 + a * 60 + r, y - 6], [cx + q * 24 + 2, g]], C.cool, .3 + v * .3); } s.rect(cx - 32, g - 10, 16, 10, C.dim); s.rect(cx + 16, g - 10, 16, 10, C.dim); }
    if (i === 2) { s.rect(cx - 30, g - 18, 60, 18, C.dim); for (const q of [-18, 0, 18]) { const h = 6 + v * 26 * (.75 + .25 * Math.sin(w * 11 + q)) + m.kick * 4; s.rect(cx + q - 4, g - 26, 8, 10, C.dim); s.petal(cx + q, g - 25, Math.sin(w * 7 + q) * .02, h, 11, C.red); s.petal(cx + q, g - 25, 0, h * .55, 6, C.win); } }
    if (i === 3) for (let b = 0; b < 6; b++) for (let a = 0; a < 7; a++) { const q = hash(a * 3 + b * 17), d = q < v ? 1 : 0; s.rect(cx - 28 + a * 8 + d * (q * 30 - 10 + Math.sin(w * 2 + a) * 2), g - 8 - b * 8 - d * q * 8, 7, 7, d ? C.rose : b % 2 && a % 2 ? C.win : C.dim); }
    s.clip(); s.rect(x, g, 112, 27, C.wall); s.text('sky.s', n, x + 7, g + 8, C.text); for (let k = 0; k < 8; k++) s.rect(x + 56 + k * 6.3, g + 9, 5, 9, k < Math.round(v * 8) ? C.win : C.dim);
  });
}
export default { id: 'skyline', name: 'Skyline', ground: '#1d1033', ink: '#fff1e2', accent: '#ffd27a', onAccent: '#1d1033', css: '800 1em "Big Shoulders", "Arial Narrow", sans-serif',
  idea: 'Your song is a city at dusk. Each chord is a building whose windows light up as it plays, and the sun crosses the sky once a loop.',
  mood: 'Closest to the look you have now, with more drama.', faces: [['Big Shoulders', 'Tall signs and chord names'], ['Barlow Semi Condensed', 'Small labels']], fonts: ['sky.s', 'sky.m', 'sky.l', 'sky.x'],
  colours: ['#1d1033', '#4a1d55', '#c24a6e', '#ffab7d', '#ffd27a', '#8fe8d0'], moves: ['Windows fill floor by floor with the bar', 'The sun swells with the kick, roof lights blink on the snare', 'A new song goes dark, then new towers rise'],
  icons, iconInk: C.win, iconGround: C.wall, popup(s, m) { s.rect(0, 62, 240, 58, C.wall); s.rect(0, 62, 240, 2, C.win); s.text('sky.m', m.pop.a, 14, 76, C.text); s.text('sky.s', m.pop.b, 14, 101, C.soft); }, pages: { home, beat, parts, fx } };

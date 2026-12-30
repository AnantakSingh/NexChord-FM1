// Bloom: a chord opens as a flower, each petal pointing at its note on a clock of twelve.
import { hex, mix, clamp, lerp, spring, out3, hash } from './kit.js';
import { DRUMS, PARTS, FX } from './song.js';
const C = Object.fromEntries(Object.entries({ bg: '#0d3b30', bed: '#082820', leaf: '#4fb56a', deep: '#1f6a4c', pink: '#ff86ab', rose: '#e0417a', gold: '#ffbf2e', cream: '#fff4dc', lilac: '#b9a2ff', sky: '#8fd9ff', soft: '#a9d1b4', bug: '#ff4a36', ink: '#06211a' }).map(([k, v]) => [k, hex(v)]));
const PET = [C.gold, C.pink, C.rose, C.lilac, C.sky];
const TAU = 6.28319;
const leaf = (s, x, y, a, l, c = C.leaf) => { s.petal(x, y, a, l, l * .52, c); s.line(x, y, x + Math.sin(a * TAU) * l * .8, y - Math.cos(a * TAU) * l * .8, 1, mix(c, C.bg, .35)); };
const daisy = (s, x, y, r, n, c, mid = C.gold, turn = 0) => { for (let i = 0; i < n; i++) s.petal(x, y, i / n + turn, r, r * 2.4 / n + r * .18, c); s.disc(x, y, r * .3, mid); };
const icons = {
  chord: (s, x, y) => { for (const [i, a] of [0, .25, .58].entries()) s.petal(x + 12, y + 12, a, 12, 9, PET[i]); s.disc(x + 12, y + 12, 3.4, C.cream); },
  beat: (s, x, y) => { for (const [a, b, r] of [[5, 18, 4], [13, 15, 4], [20, 9, 4]]) { s.line(x + a, y + b, x + a, y + 24, 1.6, C.leaf); daisy(s, x + a, y + b - 4, r + 1.4, 5, C.pink); } },
  parts: (s, x, y) => { for (const [a, h, c] of [[4, 9, C.sky], [12, 18, C.gold], [20, 13, C.pink]]) { s.line(x + a, y + 23, x + a, y + 23 - h, 1.8, C.leaf); s.disc(x + a, y + 23 - h, 4, c); s.disc(x + a, y + 23 - h, 1.4, C.ink); } },
  fx: (s, x, y) => { s.petal(x + 12, y + 18, 0, 18, 17, C.sky); s.oval(x + 9, y + 13, 1.8, 3, C.cream); s.arc(x + 12, y + 14, 11, 1.6, .34, .66, C.leaf); },
  sound: (s, x, y) => { s.poly([[x + 1, y + 23], [x + 8, y + 9], [x + 20, y + 1], [x + 23, y + 11], [x + 13, y + 17]], C.pink); s.oval(x + 20, y + 6, 3, 5.4, C.rose); s.line(x + 1, y + 23, x + 6, y + 16, 2.4, C.leaf); },
  songs: (s, x, y) => { s.round(x + 3, y + 3, 18, 20, 2, C.cream); s.rect(x + 3, y + 3, 18, 4, C.rose); daisy(s, x + 12, y + 15, 5.4, 5, C.pink); } };
function top(s, m) {
  if (m.play) s.petal(9, 12, .25, 11, 10, C.leaf); else s.disc(13, 12, 4, C.soft); s.text('bloom.s', m.song.name, 26, 7, C.cream, { w: 120 }); s.text('bloom.s', String(m.song.bpm), 207, 7, C.soft, { al: 2 });
  for (let i = 0; i < 3; i++) s.petal(224, 19, (i - 1) * .15, 13, 7, i < m.batt ? m.batt < 2 ? C.bug : C.leaf : C.deep);
}
function flower(s, m, x, y, R) {
  const c = m.cur, sway = Math.sin(m.now * .9) * .008; s.line(x, y, x + 8, y + 82, 3.4, C.leaf); leaf(s, x + 4, y + 66, .17, 22); leaf(s, x + 5, y + 74, .84, 18, C.deep);
  for (let i = 0; i < 12; i++) { const on = c.pcs.includes(i); if (!on) s.disc(x + Math.sin(i / 12 * TAU) * (R - 6), y - Math.cos(i / 12 * TAU) * (R - 6), 1.6, C.deep); }
  if (m.prev && m.ct < 1.1) m.prev.pcs.forEach((p, i) => { if (!c.pcs.includes(p)) { const t = m.ct, a = p / 12, r = 16 + t * 8; s.petal(x + Math.sin(a * TAU) * r + Math.sin(t * 7 + i) * 7, y - Math.cos(a * TAU) * r + t * t * 92, a + t * .3, 26 * (1 - t * .4), 15, PET[i % 5], 1 - t * .85); } });
  c.pcs.map((p, i) => [p, i]).reverse().forEach(([p, i]) => { const keep = m.prev?.pcs.includes(p) ? 1 : 0, g = m.rt < 1.6 ? spring(m.rt - .35 - i * .09) : keep ? 1 : spring(m.ct * .9 - i * .05), l = (R - 4 + m.amp * 5 + m.kick * 3) * g * (i ? .93 : 1.04); if (l < 2) return; const a = p / 12 + sway, col = PET[i % 5]; s.petal(x, y, a, l, 27, col); s.petal(x, y, a, l * .62, 10, mix(col, C.cream, .42)); });
  s.disc(x, y, 11 + m.kick * 3, C.cream); s.disc(x, y, 7.4 + m.kick * 2, C.gold); for (let i = 0; i < 5; i++) s.disc(x + Math.sin(i / 5 * TAU + m.now) * 4, y - Math.cos(i / 5 * TAU + m.now) * 4, 1, C.rose);
}
function home(s, m) {
  s.rect(0, 0, 240, 240, C.bg); s.oval(196, 196, 120, 60, mix(C.bg, C.deep, .35)); const c = m.cur; flower(s, m, 174, 86, 56);
  for (let k = 0; k < 5; k++) { const t = (m.now * .16 + k * .2) % 1; s.disc(174 + Math.sin(t * 9 + k * 2) * 30 + (k - 2) * 12, 96 - t * 78, 1.2 + m.hat, C.gold, Math.sin(t * 3.14)); }
  s.text('bloom.s', m.keyShort, 232, 28, C.soft, { al: 2 }); let e = s.text('bloom.x', c.name[0], 10, 36, C.cream); if (c.name[1]) s.text('bloom.x', c.name[1], e, 36, C.cream); s.text('bloom.l', c.q || 'major', 11, 91, PET[1]);
  let x = 12; c.spell.forEach((n, i) => { x = s.text('bloom.s', n, x, 124, PET[i % 5]) + 6; });
  // the vine, with a ladybird on it
  const V = (u) => 159 + Math.sin(u * .075 + m.n) * 4, far = m.rt < 1.4 ? out3(m.rt * .8) * 240 : 240; for (let u = 0; u < far; u += 8) s.line(u, V(u), u + 8, V(u + 8), 3, C.leaf);
  m.list.forEach((q, i) => { const cx = 32 + i * 59, on = m.ci === i && !m.held, g = on ? 1 : i < m.ci ? .62 : .3; if (cx < far) { s.line(cx, V(cx), cx, V(cx) - 7, 2, C.leaf); if (g > .5) daisy(s, cx, V(cx) - 9, 6 + g * 4 + (on ? m.kick * 1.5 : 0), 6, on ? C.pink : mix(C.pink, C.bg, .4)); else { s.oval(cx, V(cx) - 11, 4, 5.5, C.leaf); s.petal(cx, V(cx) - 12, 0, 7, 5, C.pink); } } s.text('bloom.s', q.name + q.q, cx, 170, on ? C.cream : C.soft, { al: 1, w: 58 }); });
  if (m.play) { const u = 32 + (m.pos / 16) * 59 - 6, y = V(u) - 4, h = m.hat; s.oval(u + 5, y, 3, 3, C.ink); s.oval(u, y - 1 - h, 6, 4.6, C.bug); s.line(u, y - 5, u, y + 2, 1, C.ink); s.disc(u - 3, y - 1, 1, C.ink); s.disc(u + 2.6, y - 2, 1, C.ink); }
  s.rect(0, 190, 240, 50, C.bed);
  ['Filter', 'Motion', 'Space', 'Pump'].forEach((n, i) => { const px = 30 + i * 60, h = 5 + m.dial[i] * .19, y = 221; s.line(px, y, px, y - h, 2, C.leaf); for (let k = 0; k < 4; k++) { const v = clamp(m.dial[i] / 25 - k); if (v > .08) for (const q of [1, -1]) leaf(s, px, y - 3 - k * 5, q * .17, 4 + 8 * v, k % 2 ? C.leaf : mix(C.leaf, C.gold, .3)); } if (m.dial[i] > 92) s.disc(px, y - h, 3, C.pink); s.text('bloom.s', n, px, 225, C.soft, { al: 1 }); });
  top(s, m);
  if (m.rt < 1.2) for (let k = 0; k < 14; k++) { const t = m.rt * 1.1, a = hash(k), q = 20 + t * 150 * (.5 + hash(k + 5)); if (t < 1) { const px = 174 - q * (.5 + a * .8), py = 86 - 30 * Math.sin(t * 4 + k) + (a - .5) * 120; s.line(px, py, px + 5, py + 4, 1.2, C.cream, 1 - t); for (let j = -1; j < 2; j++) s.line(px, py, px - 4 + j * 2, py - 4 - j, 1, C.cream, 1 - t); } }
}
const head = (s, m, k, t) => { icons[k](s, 10, 27); s.text('bloom.m', t, 43, 32, C.cream); };
function beat(s, m) {
  s.rect(0, 0, 240, 240, C.bg); top(s, m); head(s, m, 'beat', 'Beat'); s.text('bloom.s', m.secName, 230, 35, C.soft, { al: 2 }); const X = (i) => 60 + i * 11 + (i >> 2) * 1.5;
  if (m.play) s.round(X(m.step) - 6, 60, 12, 180, 6, C.deep);
  m.beat.forEach((r, j) => { const y = 71 + j * 22; s.text('bloom.s', DRUMS[j], 10, y - 5, m.env[j] > .3 ? C.cream : C.soft); r.forEach((v, i) => { const now = m.play && m.step === i; if (v) daisy(s, X(i), y, now ? 7.6 : 5.6, 5, now ? C.cream : PET[(j + 1) % 5], j === 7 ? C.rose : C.gold); else s.disc(X(i), y, 1.4, now ? C.leaf : mix(C.deep, C.leaf, .3)); }); });
}
function parts(s, m) {
  s.rect(0, 0, 240, 240, C.bg); s.oval(120, 226, 170, 48, C.deep); top(s, m); head(s, m, 'parts', 'Parts');
  PARTS.forEach((n, i) => { const x = 27 + i * 46.5, h = 14 + m.lv[i] * 1.05, off = m.mute[i], a = i === 4 ? m.kick : m.amp, sw = Math.sin(m.now * 1.1 + i) * 3, y = 210 - h, r = 14 + a * 3; s.line(x, 212, x + sw, y, 3, off ? mix(C.leaf, C.bg, .45) : C.leaf);
    for (let k = 1; k < h / 26; k++) leaf(s, x + sw * k * 26 / h, 212 - k * 26, k % 2 ? .17 : .83, 15, off ? C.deep : C.leaf);
    if (off) { s.arc(x + sw + 6, y + 2, 6, 3, .75, 1.25, mix(C.leaf, C.bg, .45)); s.petal(x + sw + 12, y + 2, .5, 16, 12, mix(PET[3], C.bg, .45)); } else daisy(s, x + sw, y, r + 3, [6, 4, 8, 5, 10][i], PET[[1, 0, 4, 3, 2][i]], i === 1 ? C.rose : C.gold, sw * .004); });
  s.rect(0, 212, 240, 28, C.bed); PARTS.forEach((n, i) => s.text('bloom.s', n, 27 + i * 46.5, 220, m.mute[i] ? mix(C.bed, C.soft, .55) : C.cream, { al: 1, w: 46 }));
}
function fx(s, m) {
  s.rect(0, 0, 240, 240, C.bg); top(s, m); head(s, m, 'fx', 'Weather'); const w = m.now;
  FX.forEach((n, i) => { const x = 6 + (i & 1) * 116, y = 60 + (i >> 1) * 90, v = m.fx[i] / 100, cx = x + 56, f = y + 58, bg = [hex('#1d5f86'), hex('#6b5aa8'), hex('#b8402f'), C.deep][i]; s.round(x, y, 112, 84, 12, bg); s.clip(x, y, 112, 58);
    if (i === 0) { for (let k = 0; k < 4; k++) { const t = (w * .45 + k / 4) % 1; s.arc(cx, y + 40, 8 + t * 62 * (.35 + v), 2, .62, 1.38, mix(bg, C.sky, (1 - t) * clamp(v * 2))); s.arc(cx, y + 40, 8 + t * 62 * (.35 + v), 2, .38, .62, mix(bg, C.sky, (1 - t) * clamp(v * 2))); } const d = (w * .45 * 4) % 1; s.petal(cx, y + 6 + d * 32, 0, 13, 9, C.cream); s.disc(cx, y + 6 + d * 32, 4.2, C.cream); }
    if (i === 1) { daisy(s, cx, y + 26, 15, 7, C.pink); s.line(cx, y + 30, cx, f, 2.4, C.leaf); for (let k = 0; k < 4; k++) { const mx = ((w * (6 + k * 3) + k * 47) % 170) - 30; s.round(x + mx - 26, y + 12 + k * 11, 70, 8, 4, C.cream, v * .75); } }
    if (i === 2) { const r = 11 + v * 7 + m.kick * 2; for (let k = 0; k < 12; k++) { const a = k / 12 + w * .03, q = r + 5 + v * 15 * (.7 + .3 * Math.sin(w * 8 + k * 2)); s.line(cx + Math.sin(a * TAU) * (r + 3), y + 30 - Math.cos(a * TAU) * (r + 3), cx + Math.sin(a * TAU) * q, y + 30 - Math.cos(a * TAU) * q, 3, C.gold); } s.disc(cx, y + 30, r, C.gold); s.disc(cx, y + 30, r * .6, mix(C.gold, C.cream, .5)); }
    if (i === 3) { leaf(s, cx - 26, y + 50, .16, 64, C.leaf); const bites = Math.round(v * 14); for (let k = 0; k < bites; k++) s.disc(cx - 14 + hash(k + 3) * 38, y + 10 + hash(k + 9) * 32, 3 + hash(k) * 3, bg); const u = cx - 26 + ((w * 9) % 60); s.round(u - 9, y + 45 - (Math.sin(w * 7) > 0 ? 2 : 0), 18, 7, 3.5, C.gold); s.disc(u + 9, y + 46, 4, C.gold); s.disc(u + 10.5, y + 45, 1, C.ink); }
    s.clip(); s.rect(x, f, 112, 12, C.bed); s.round(x, f, 112, 26, 12, C.bed); s.text('bloom.s', n, x + 11, f + 8, C.cream); for (let k = 0; k < 5; k++) s.petal(x + 65 + k * 9, f + 19, .06, 11, 6, k < Math.round(v * 5) ? C.leaf : C.deep); });
}
export default { id: 'bloom', name: 'Bloom', ground: '#0d3b30', ink: '#fff4dc', accent: '#ff86ab', onAccent: '#06211a', css: '400 1em "Yeseva One", Georgia, serif',
  idea: 'Every chord opens as a flower. Each petal points to its note on a clock of twelve, so chords that share notes keep their petals.',
  mood: 'The prettiest, and it quietly teaches you harmony.', faces: [['Yeseva One', 'Chord names and titles'], ['Alegreya Sans', 'Labels']], fonts: ['bloom.s', 'bloom.m', 'bloom.l', 'bloom.x'],
  colours: ['#0d3b30', '#4fb56a', '#ff86ab', '#e0417a', '#ffbf2e', '#b9a2ff', '#8fd9ff'], moves: ['Shared notes stay, the others fall as petals', 'A ladybird walks the vine to show where you are', 'A new song blows the seeds away and grows again'],
  icons, iconInk: C.cream, iconGround: C.bed, popup(s, m) { s.round(8, 60, 224, 58, 18, C.cream); daisy(s, 34, 88, 13, 6, C.pink); s.text('bloom.m', m.pop.a, 58, 73, C.ink); s.text('bloom.s', m.pop.b, 58, 96, C.rose); }, pages: { home, beat, parts, fx } };

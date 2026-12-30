// Runner: a pixel game that plays itself while you play chords. Every shape sits on a 2-pixel grid.
import { hex, mix, clamp, lerp, hash } from './kit.js';
import { DRUMS, PARTS, FX } from './song.js';
const WORLDS = [['#6fd6ff', '#2a2152', '#fff7d6', '#ff5470', '#ffd23f', '#3fbf6f', '#a7ebff'], ['#ffb3a7', '#3b1f4a', '#fffbe8', '#e8364f', '#ffe066', '#7a5bd0', '#ffd3c4'], ['#2f3b8f', '#141433', '#f2f6ff', '#ff6b6b', '#ffd23f', '#22b8a6', '#4354b8'], ['#ffd76e', '#4a2433', '#fffdf0', '#f0503c', '#ffffff', '#2fa88a', '#ffe6a3']]
  .map((w) => { const [sky, ink, cream, hot, gold, grass, cloud] = w.map(hex); return { sky, ink, cream, hot, gold, grass, cloud }; });
const R = (s, x, y, w, h, c) => s.rect(Math.round(x / 2) * 2, Math.round(y / 2) * 2, w, h, c);
const HEAD = ['...hhhhh....', '..hhhhhhh...', '.ghhssssh...', '.gghskskh...', '.gghsssss...', '...ssmss....'], BODY = ['..bbbbbb....', '.sbbwbbbs...', '.sbbbbbbs...'];
const MAN = { a: [...HEAD, ...BODY, '..kkkkk.....', '.kkk.kkk....', 'kk.....kk...'], b: [...HEAD, ...BODY, '..kkkk......', '...kkk......', '...kk.......'], jump: [...HEAD, 's.bbbbbb.s..', '.sbbwbbbs...', '..bbbbbb....', '..kkkkkk....', '.kk...kk....', '............'], stand: [...HEAD, ...BODY, '..kkkkk.....', '..kk.kk.....', '..kk.kk.....'] };
const pal = (W) => ({ h: W.hot, s: hex('#ffd9b0'), k: W.ink, m: hex('#b8453a'), b: W.gold, w: W.cream, g: W.ink });
const man = (s, W, f, x, y) => s.sprite(MAN[f], Math.round(x / 2) * 2, Math.round(y / 2) * 2, 2, pal(W));
const COIN = ['.kkk.', 'kggwk', 'kgggk', 'kgggk', '.kkk.'];
const ART = {
  chord: ['....kkkk....', '....kwwk....', '....kwwk....', '..kkkwwkkk..', '..kggwwggk..', '..kggwwggk..', 'kkkggwwggkkk', 'khhggwwgghhk', 'khhggwwgghhk', 'khhggwwgghhk', 'kkkkkkkkkkkk', '............'],
  beat: ['.k........k.', '..k......k..', '...k....k...', '.kkkkkkkkkk.', 'kwwwwwwwwwwk', 'kkkkkkkkkkkk', 'khghhghhghhk', 'khhghhghhghk', 'khghhghhghhk', '.kkkkkkkkkk.', '............', '............'],
  parts: ['............', '.kkk....kkk.', 'kgggk..khhhk', 'kgkgkkkkhkhk', 'kgggkwwkhhhk', '.kkkwwwwkkk.', '..kwkwwkwk..', '..kwwwwwwk..', '..kwkkkkwk..', '...kwwwwk...', '....kkkk....', '............'],
  fx: ['....kkkk....', '....kwwk....', '.....kk.....', '....kwwk....', '...kwwwwk...', '..kwwwwwwk..', '.khhhwhhhhk.', '.khhhhhhghk.', '.khghhhhhhk.', '.khhhhghhhk.', '..kkkkkkkk..', '............'],
  sound: ['............', '....kkkkkkk.', '....kgggggk.', '....kkkkkkk.', '....k.....k.', '....k.....k.', '....k.....k.', '.kkkk..kkkk.', 'khhhk.khhhk.', 'khhhk.khhhk.', '.kkk...kkk..', '............'],
  songs: ['............', 'kkkkkkkkkkk.', 'khhhhhhhhhhk', 'khwwwwwwwhhk', 'khwkkwkkwhhk', 'khwwwwwwwhhk', 'khhhhhhhhhhk', 'khhkkkkkkhhk', 'khhkggkkkhhk', 'khhkggkkkhhk', 'kkkkkkkkkkkk', '............'] };
const icons = Object.fromEntries(Object.entries(ART).map(([k, a]) => [k, (s, x, y, c, W = WORLDS[0]) => s.sprite(a, x, y, 2, { k: W.ink, w: W.cream, g: W.gold, h: W.hot })]));
const HEART = ['.kk.kk.', 'khhkhhk', 'khhhhhk', 'khhhhhk', '.khhhk.', '..khk..', '...k...'];
function top(s, m, W) {
  s.rect(0, 0, 240, 22, W.ink); s.text('run.s', m.song.name.toUpperCase(), 8, 6, W.cream, { w: 118 }); s.text('run.s', m.song.bpm + ' BPM', 182, 6, W.gold, { al: 2 });
  for (let i = 0; i < 3; i++) s.sprite(HEART, 190 + i * 15, 4, 2, i < m.batt ? { k: W.ink, h: W.hot } : { k: W.ink, h: mix(W.ink, W.cream, .25) });
}
const world = (m) => WORLDS[m.n % 4];
const bar = (s, W, x, y, w, v, c) => { s.rect(x, y, w, 12, W.ink); const n = (w - 4) / 6 | 0; for (let i = 0; i < n; i++) s.rect(x + 3 + i * 6, y + 3, 4, 6, i < Math.round(v * n) ? c : mix(W.ink, W.cream, .2)); };
const ascii = (t) => t.replace('♯', '#').replace('♭', 'b');          // (the pixel face has its own signs)
const high = (c) => 164 - (c.root * 5 % 12 >> 1) * 6;
function home(s, m) {
  const W = world(m), per = 144, run = m.pos / 16 * per, man_x = 52; s.rect(0, 0, 240, 192, W.sky);
  for (let i = 0; i < 4; i++) { const x = ((i * 74 - run * .1) % 296 + 296) % 296 - 44, y = 96 + (i * 37 % 26); R(s, x, y, 40, 8, W.cloud); R(s, x + 8, y - 6, 20, 6, W.cloud); }
  for (let i = 0; i < 7; i++) { const x = ((i * 48 - run * .3) % 336 + 336) % 336 - 60, h = 18 + hash(i) * 24; for (let k = 0; k < 4; k++) R(s, x + k * 6, 192 - h * (k + 1) / 4, 60 - k * 12, h / 4 + 2, mix(W.sky, W.ink, .22)); }
  // platforms, one a chord
  const at = (k) => { const L = m.secs[(m.si + Math.floor(k / 4) + 2) % 2]; return L[(k % 4 + 4) % 4]; }, p = m.pos / 16, i0 = Math.floor(p);
  for (let k = i0 - 1; k < i0 + 3; k++) {
    const c = at(k), x = man_x + 10 + k * per - run, y = high(c), here = k === i0 && !m.held; if (x > 240 || x + per < 0) continue;
    R(s, x, y, per - 26, 192 - y, W.ink); R(s, x, y, per - 26, 6, W.grass); for (let g = 0; g < 9; g++) R(s, x + 4 + g * 13, y + 6, 6, 2 + (g * 7 % 3) * 2, W.grass);
    s.clip(x, y, per - 30, 80); s.text('run.s', ascii(c.name + c.q), Math.max(x + 10, 8), y + 14, here ? W.gold : W.cream); s.clip();
    c.notes.forEach((_, j) => { const cx = x + 26 + j * 17, got = cx < man_x + 18; const f = Math.sin(m.now * 6 + j) > 0 ? 0 : 2; if (!got) s.sprite(COIN, Math.round(cx / 2) * 2, y - 24 - f - Math.round(Math.sin((j + .5) / c.notes.length * 3.14) * 5) * 2, 2, { k: W.ink, g: W.gold, w: W.cream }); });
  }
  const f = p - i0, y0 = high(at(i0)), y1 = high(at(i0 + 1)), J = .80; let y = y0, fr = m.play ? ((m.pos * 1 | 0) % 2 ? 'a' : 'b') : 'stand';
  if (f > J) { const t = (f - J) / (1 - J); y = lerp(y0, y1, t) - Math.sin(t * 3.14) * 34; fr = 'jump'; } else if (m.play && m.snare > .5) y -= 4;
  if (!m.play && m.now % 1 < .5) y -= 0; man(s, W, m.held ? 'jump' : fr, man_x, y - 24 - (m.held ? 14 + Math.sin(m.now * 9) * 3 : 0));
  // the chord
  const c = m.cur, dy = m.ct < .12 ? -4 : 0; const T = (t, x, yy, k, col) => { s.text('run.t', t, x + k, yy + k, W.ink, { k }); return s.text('run.t', t, x, yy, col, { k }); };
  let e = T(c.name[0], 10, 32 + dy, 3, W.cream); if (c.name[1]) { const q = c.name[1] === '♯' ? ['..k.k', 'kkkkk', '.k.k.', 'kkkkk', 'k.k..'] : ['k....', 'k....', 'kkk..', 'k..k.', 'kkk..']; s.sprite(q, e + 3, 35 + dy, 3, { k: W.ink }); s.sprite(q, e, 32 + dy, 3, { k: W.cream }); e += 18; }
  T(c.q, e + 4, 32 + dy, 2, W.gold); s.text('run.s', c.spell.map(ascii).join(' '), 232, 74, W.ink, { al: 2 });
  s.rect(0, 192, 240, 48, W.ink); ['FILTER', 'MOTION', 'SPACE', 'PUMP'].forEach((n, i) => { const x = 6 + i * 58; s.text('run.s', n, x + 2, 200, W.cream); bar(s, { ...W, ink: mix(W.ink, 0, .4) }, x, 218, 52, m.dial[i] / 100, [W.gold, W.hot, W.grass, W.cream][i]); });
  top(s, m, W);
  if (m.rt < 1.5) { const r = m.rt < .9 ? 0 : (m.rt - .9) * 420, q = 8; for (let b = 0; b < 240; b += q) for (let a = 0; a < 240; a += q) if (Math.hypot(a + 4 - 64, b + 4 - 130) > r) s.rect(a, b, q, q, W.ink); if (m.rt < .9) { s.text('run.t', 'WORLD ' + (m.n + 1), 120, 86, W.gold, { al: 1, k: 2 }); s.text('run.s', m.song.name.toUpperCase(), 120, 132, W.cream, { al: 1 }); man(s, W, 'stand', 108, 156); } }
}
const head = (s, m, W, k, t) => { icons[k](s, 8, 28, 0, W); s.text('run.t', t, 40, 32, W.ink); };
function beat(s, m) {
  const W = world(m), X = (i) => 54 + i * 11 + (i >> 2) * 2; s.rect(0, 0, 240, 240, W.sky); top(s, m, W); head(s, m, W, 'beat', 'BEAT');
  s.rect(0, 84, 240, 156, W.ink); s.rect(50, 80, 190, 6, W.grass); if (m.play) man(s, W, m.kick > .35 ? 'jump' : m.step % 2 ? 'a' : 'b', X(m.pos % 16) - 8, 56 - m.kick * 10); else man(s, W, 'stand', X(0) - 8, 56);
  m.beat.forEach((r, j) => { const y = 92 + j * 18; s.text('run.s', DRUMS[j].toUpperCase(), 6, y + 2, m.env[j] > .3 ? W.gold : W.cream); r.forEach((v, i) => { const now = m.play && m.step === i, x = X(i); if (v) { s.rect(x, y, 10, 14, now ? W.cream : W.gold); s.rect(x, y + 10, 10, 4, now ? W.gold : W.hot); s.rect(x + 2, y + 2, 2, 2, W.cream); } else s.rect(x + 2, y + 4, 6, 6, now ? W.grass : mix(W.ink, W.cream, .14)); }); });
}
function parts(s, m) {
  const W = world(m); s.rect(0, 0, 240, 240, W.sky); top(s, m, W); head(s, m, W, 'parts', 'PARTY');
  PARTS.forEach((n, i) => { const y = 60 + i * 36, off = m.mute[i], a = i === 4 ? m.kick : m.amp; s.rect(6, y, 228, 32, off ? mix(W.sky, W.ink, .35) : W.cream); s.rect(6, y + 30, 228, 4, W.ink); const P2 = { ...pal(W), h: [W.hot, W.grass, W.gold, W.ink, W.hot][i], b: [W.gold, W.hot, W.grass, W.cream, W.ink][i] }; const bob = !off && a > .7 ? 2 : 0; s.clip(8, y, 30, 30); s.sprite(off ? MAN.stand : a > .5 ? MAN.a : MAN.b, 11, y + 5 - bob, 2, off ? { ...P2, h: W.ink, b: W.ink, s: W.ink, w: W.ink, m: W.ink } : P2); s.clip();
    s.text('run.s', n.toUpperCase(), 44, y + 11, W.ink); if (off) s.text('run.s', 'ASLEEP', 224, y + 11, W.ink, { al: 2 }); else { bar(s, W, 104, y + 9, 94, m.lv[i] / 100, [W.gold, W.hot, W.grass, W.cream, W.gold][i]); s.text('run.s', String(m.lv[i]), 228, y + 11, W.ink, { al: 2 }); } });
}
const FLASK = ['..kkkk..', '..kwwk..', '..k..k..', '.k....k.', 'k......k', 'k......k', 'k......k', 'k......k', 'k......k', '.kkkkkk.'];
function fx(s, m) {
  const W = world(m); s.rect(0, 0, 240, 240, W.sky); top(s, m, W); head(s, m, W, 'fx', 'POTIONS');
  FX.forEach((n, i) => { const x = 6 + (i & 1) * 116, y = 60 + (i >> 1) * 90, v = m.fx[i] / 100, c = [W.grass, hex('#5aa9ff'), W.hot, hex('#9b6bff')][i], w = m.now * (1 + v); s.rect(x, y, 112, 82, W.cream); s.rect(x, y + 80, 112, 4, W.ink);
    const f = Math.round(v * 6), bx = x + 8, by = y + 10; for (let r = 0; r < f; r++) { const j = 8 - r, wide = j === 3 ? 4 : 6, off = j === 3 ? 2 : 1; s.rect(bx + off * 5, by + j * 5, wide * 5, 5, c); } if (f) s.rect(bx + 5 + ((w * 2 | 0) % 5) * 5, by + (9 - f) * 5, 5, 3, W.cream);
    for (let k = 0; k < 3; k++) { const t = (w * .7 + k / 3) % 1; if (v > .05) s.rect(bx + 10 + k * 8, Math.round((by + 40 - t * f * 5) / 2) * 2, 4, 4, W.cream); if (v > .5) s.rect(bx + 14 + (k % 2) * 8, Math.round((by - 2 - t * 10) / 2) * 2, 4, 4, c); } s.sprite(FLASK, bx, by, 5, { k: W.ink, w: W.hot });
    s.text('run.s', n.toUpperCase(), x + 56, y + 14, W.ink); s.text('run.t', String(m.fx[i]), x + 56, y + 30, W.ink, { k: 2 }); });
}
export default { id: 'runner', name: 'Runner', ground: '#6fd6ff', ink: '#2a2152', accent: '#ff5470', onAccent: '#1c1238', css: '400 1.12em "Jersey 15", "Courier New", monospace',
  idea: 'A platform game that runs on your song. Every chord is a platform, its notes are coins, and each new song is a new world.',
  mood: 'The most like a toy, and the one people will stop to watch.', faces: [['Jersey 15', 'Titles and chord names'], ['Jersey 10', 'Labels']], fonts: ['run.s', 'run.t'],
  colours: ['#6fd6ff', '#2a2152', '#fff7d6', '#ff5470', '#ffd23f', '#3fbf6f'], moves: ['The runner jumps on every chord change', 'Hold a chord and they float', 'A new song opens on a title card and new colours'],
  icons, iconInk: WORLDS[0].ink, iconGround: WORLDS[0].cream, popup(s, m) { const W = world(m); s.rect(14, 60, 212, 60, W.ink); s.rect(18, 64, 204, 52, W.cream); s.text('run.t', m.pop.a.toUpperCase(), 28, 72, W.ink); s.text('run.s', m.pop.b.toUpperCase(), 28, 98, W.hot); }, pages: { home, beat, parts, fx } };

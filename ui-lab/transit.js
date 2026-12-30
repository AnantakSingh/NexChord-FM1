// Transit: the progression is a metro line; the music is the train.
import { hex, mix, clamp, lerp, out3 } from './kit.js';
import { DRUMS, PARTS, FX } from './song.js';
const C = Object.fromEntries(Object.entries({ paper: '#ffffff', ink: '#12161f', grey: '#8b919c', pale: '#e6e8ec', red: '#e4002b', blue: '#0057d9', green: '#00a651', gold: '#ffb600', violet: '#8a2be2' }).map(([k, v]) => [k, hex(v)]));
const LINE = [C.red, C.blue], PCOL = [C.red, C.blue, C.gold, C.violet, C.green];
const P = C.paper;
const sign = (draw) => (s, x, y, c) => { s.round(x, y, 24, 24, 5, c); draw(s, x + 12, y + 12); };
const icons = {
  chord: sign((s, x, y) => { s.line(x - 7, y + 5, x + 7, y + 5, 2.6, P); for (const [a, h] of [[-6, 6], [0, 11], [6, 8]]) { s.line(x + a, y + 5, x + a, y + 5 - h, 2, P); s.disc(x + a, y + 5 - h, 2.8, P); } }),
  beat: sign((s, x, y) => { s.ring(x, y, 7.5, 2.2, P); s.line(x, y, x, y - 5, 2, P); s.line(x, y, x + 4, y + 2, 2, P); }),
  parts: sign((s, x, y) => { for (const [a, b] of [[-5.5, 4], [0, 8], [5.5, 1]]) { s.line(x - 8, y + a, x + b, y + a, 2.6, P); s.disc(x + b, y + a, 2.7, P); } }),
  fx: sign((s, x, y) => { s.poly([[x, y - 9], [x + 9, y + 7], [x - 9, y + 7]], P); }),
  sound: sign((s, x, y) => { s.rect(x - 8, y - 3, 4, 6, P); s.poly([[x - 5, y - 3], [x + 1, y - 7.5], [x + 1, y + 7.5], [x - 5, y + 3]], P); s.arc(x, y, 5.2, 2, .1, .4, P); s.arc(x, y, 9, 2, .12, .38, P); }),
  songs: sign((s, x, y) => { s.round(x - 7, y - 8, 14, 13, 4, P); s.rect(x - 4.5, y - 5, 9, 5, hex('#12161f')); s.disc(x - 4, y + 2.6, 1.2, hex('#12161f')); s.disc(x + 4, y + 2.6, 1.2, hex('#12161f')); s.line(x - 4, y + 6, x - 7, y + 9, 1.8, P); s.line(x + 4, y + 6, x + 7, y + 9, 1.8, P); }) };
const batt = (s, m, x, y, c, bg) => { s.round(x, y, 19, 11, 3, c); s.rect(x + 19, y + 3, 2, 5, c); s.rect(x + 2, y + 2, 15, 7, bg); s.rect(x + 3, y + 3, Math.round(13 * clamp(m.batt / 3, .12)), 5, m.batt < 2 ? C.gold : c); };
function top(s, m, col, t) {
  s.rect(0, 0, 240, 34, col); s.disc(19, 17, 11, P); s.text('line.m', m.secName[0], 19.5, 11, col, { al: 1 });
  s.text('line.m', t ?? m.song.name, 34, 11, P, { w: 175 }); batt(s, m, 211, 11, P, col);
}
const track = [[-10, 151], [52, 151], [66, 165], [176, 165], [190, 151], [262, 151]];
function home(s, m) {
  const col = LINE[m.si], next = LINE[m.si ^ 1], c = m.cur; s.rect(0, 0, 240, 240, P);
  const t = out3(m.ct * 4); s.clip(0, 34, 240, 90);                     // the board: this chord slides up, like a sign changing
  s.text('line.s', m.held ? 'You are playing' : m.play ? 'Now at' : 'Waiting at', 12, 43, C.grey);
  s.clip(0, 58, 160, 62); const y = 63 + (1 - t) * 40; let e = s.text('line.x', c.name[0], 11, y, C.ink); if (c.name[1]) e = s.text('line.x', c.name[1], e, y, C.ink); s.text('line.l', c.q, e + 4, y, col); s.clip();
  s.text('line.s', c.spell.join('  '), 12, 112, C.ink);
  const nx = m.list[(m.ci + 1) & 3]; s.rect(162, 43, 1, 62, C.pale); s.text('line.s', 'Next', 172, 43, C.grey); s.text('line.m', nx.name + nx.q, 172, 60, C.ink, { w: 66 }); const left = m.play ? 16 - (m.pos % 16 | 0) : 16; s.text('line.s', Math.ceil(left / 4) + (left > 4 ? ' beats' : ' beat'), 172, 79, C.grey); for (let i = 0; i < 4; i++) s.round(172 + i * 13, 96, 10, 4, 2, i < Math.ceil(left / 4) ? col : C.pale);
  // the map
  const pale = mix(P, next, .25); s.line(176, 165, 200, 189, 5, pale); s.line(200, 189, 250, 189, 5, pale);
  const show = m.rt < 1.4 ? out3(m.rt * .8) * 260 : 260; s.clip(0, 122, show, 76);
  for (let i = 1; i < track.length; i++) s.line(...track[i - 1], ...track[i], 8, col);
  const base = [24, 81, 140, 209];
  m.list.forEach((q, i) => { const x = base[i] + 5, [, yy] = [0, i === 0 || i === 3 ? 151 : 165], on = m.ci === i && !m.held; s.disc(x, yy, on ? 9 + m.kick * 2 : 7.5, C.ink); s.disc(x, yy, on ? 6 + m.kick * 2 : 4.6, P); s.text('line.s', q.name + q.q, clamp(x, 26, 212), yy + 13, on ? C.ink : C.grey, { al: 1, w: 58 }); });
  if (m.play) {                                                          // the train leaves on the last beat
    const p = m.pos / 16, i = p | 0, f = p - i, go = clamp((f - .72) / .28), g = go * go * (3 - 2 * go), a = base[i] + 5, b = i < 3 ? base[i + 1] + 5 : 260, x = lerp(a, b, g), yy = x < 52 ? 151 : x < 66 ? 151 + x - 52 : x < 176 ? 165 : x < 190 ? 165 - (x - 176) : 151;
    s.round(x - 17, yy - 24 - m.kick, 34, 15, 5, C.ink); for (let k = 0; k < 3; k++) s.round(x - 13 + k * 9.5, yy - 21 - m.kick, 7, 6, 1.5, m.hat > .3 && (m.step >> 1) % 3 === k ? C.gold : P); s.line(x - 10, yy - 9, x - 7, yy - 9, 2, C.ink); s.line(x + 7, yy - 9, x + 10, yy - 9, 2, C.ink);
  }
  s.clip(); s.rect(0, 198, 240, 42, C.ink);
  ['Filter', 'Motion', 'Space', 'Pump'].forEach((n, i) => { const x = 11 + i * 57; s.text('line.s', n, x, 206, P); s.line(x + 2, 229, x + 44, 229, 3, C.grey); s.line(x + 2, 229, x + 2 + 42 * m.dial[i] / 100, 229, 3, P); s.disc(x + 2 + 42 * m.dial[i] / 100, 229, 5, P); s.disc(x + 2 + 42 * m.dial[i] / 100, 229, 2.6, PCOL[i]); });
  top(s, m, col);
  if (m.rt < .75) { const g = m.rt < .3 ? 1 : 1 - out3((m.rt - .3) * 2.4); for (const q of [0, 1]) { const x = q ? 240 - 120 * g : 120 * g - 120; s.rect(x, 0, 120, 240, C.ink); s.round(x + 30, 40, 60, 110, 10, mix(C.ink, C.grey, .35)); s.rect(q ? x : x + 116, 0, 4, 240, C.gold); } if (g > .9) s.text('line.m', 'All change', 120, 180, P, { al: 1 }); }
}
function beat(s, m) {
  const col = LINE[m.si]; s.rect(0, 0, 240, 240, P); top(s, m, col, 'Beat'); s.text('line.s', m.song.bpm + ' BPM', 203, 13, P, { al: 2 });
  const X = (i) => 62 + i * 11 + (i >> 2) * 1.5; if (m.play) s.round(X(m.step) - 6, 40, 12, 196, 6, C.pale);
  m.beat.forEach((r, j) => { const y = 52 + j * 24, c = [C.red, C.blue, C.blue, C.gold, C.gold, C.violet, C.green, C.green][j]; s.text('line.s', DRUMS[j], 10, y - 4, C.ink); s.line(X(0), y, X(15), y, 3, c, .35); r.forEach((v, i) => { const now = m.play && m.step === i, z = now ? 1 + m.env[j] * 2 : 0; if (v) { s.disc(X(i), y, 5 + z, now ? C.ink : c); s.disc(X(i), y, 2.4 + z, P); } else s.disc(X(i), y, 1.8, c); }); });
}
function parts(s, m) {
  const col = LINE[m.si]; s.rect(0, 0, 240, 240, P); top(s, m, col, 'Parts');
  PARTS.forEach((n, i) => { const y = 72 + i * 38, e = 24 + m.lv[i] * 1.72, off = m.mute[i], c = PCOL[i], a = i === 4 ? m.kick : m.amp;
    s.text('line.s', n, 12, y - 21, off ? C.grey : C.ink); s.text('line.s', off ? 'Closed' : String(m.lv[i]), 228, y - 21, off ? C.grey : C.ink, { al: 2 });
    if (off) for (let x = 16; x < e; x += 11) s.line(x, y, Math.min(e, x + 5), y, 6, C.pale); else { s.line(16, y, e, y, 8, c); const x = 34 + (.5 + .5 * Math.sin(m.now * (.5 + i * .13) + i)) * (e - 62); if (e > 74) { s.round(x - 12, y - 7 - a * 2, 26, 13, 4, C.ink); for (let k = 0; k < 3; k++) s.rect(x - 9 + k * 7, y - 4 - a * 2, 5, 5, P); } }
    s.disc(e, y, 9, off ? C.grey : C.ink); s.disc(e, y, 5.4, P); });
}
const SAY = [['Direct', 'Calls twice', 'Calls often', 'Calls forever'], ['At the door', 'In the hall', 'In the tunnel', 'Under the sea'], ['Good service', 'Running warm', 'Running hot', 'Sparks on track'], ['Clear view', 'Dusty glass', 'Bumpy ride', 'Broken tiles']];
function fx(s, m) {
  const col = LINE[m.si]; s.rect(0, 0, 240, 240, P); top(s, m, col, 'Effects');
  FX.forEach((n, i) => {
    const y = 38 + i * 50, v = m.fx[i] / 100, c = PCOL[i]; s.rect(0, y + 49, 240, 1, C.pale); s.round(10, y + 5, 40, 40, 7, c); s.clip(10, y + 5, 40, 40); const x = 30, q = y + 25;
    if (i === 0) for (let k = 0; k < 4; k++) s.line(18 + k * 8, q - 11 + k * 2.4, 18 + k * 8, q + 11 - k * 2.4, 3.4, P, k ? clamp(v * 1.5 - k * .2) * (.6 + .4 * Math.sin(m.now * 6 - k)) : 1);
    if (i === 1) { for (let k = 0; k < 4; k++) s.arc(x, y + 45, 7 + k * 8, 2.6, .75, 1.25, mix(c, P, k ? clamp(v * 1.7 - k * .28) : 1)); }
    if (i === 2) { const u = Math.round(1 + v * 4), pt = []; for (let k = 0; k <= 8; k++) pt.push([14 + k * 4, q + (k % 2 ? 1 : -1) * (3 + v * 11) * (.8 + .2 * Math.sin(m.now * 13 + k * u))]); for (let k = 1; k < 9; k++) s.line(...pt[k - 1], ...pt[k], 2.8, P); }
    if (i === 3) { const g = 4 + Math.round(v * 3) * 2; for (let b = 0; b < 40; b += g) for (let a = 0; a < 40; a += g) if (Math.hypot(a + g / 2 - 20, b + g / 2 - 20) < 14) s.rect(10 + a, y + 5 + b, g - 1, g - 1, P); }
    s.clip(); s.text('line.m', n, 60, y + 8, C.ink); s.text('line.s', SAY[i][Math.min(3, v * 4 | 0)], 60, y + 30, C.grey); s.text('line.l', String(m.fx[i]), 228, y + 14, C.ink, { al: 2 });
  });
}
export default { id: 'transit', name: 'Transit', ground: '#ffffff', ink: '#12161f', accent: '#e4002b', onAccent: '#ffffff', css: '900 1em Overpass, "Helvetica Neue", sans-serif',
  idea: 'Your progression is a metro line. The train waits at the chord you hear, then leaves for the next one on the last beat.',
  mood: 'The clearest one: it always says what is playing and what comes next.', faces: [['Overpass', 'The lettering of road signs']], fonts: ['line.s', 'line.m', 'line.l', 'line.x'],
  colours: ['#ffffff', '#12161f', '#e4002b', '#0057d9', '#ffb600', '#00a651', '#8a2be2'], moves: ['The train pulls out on the beat before a change', 'Verse and chorus are two lines in two colours', 'A new song closes the doors, then opens on a new map'],
  icons, iconInk: C.ink, iconGround: C.paper, popup(s, m) { s.rect(0, 60, 240, 58, C.ink); s.rect(0, 60, 8, 58, C.gold); s.text('line.m', m.pop.a, 20, 73, P); s.text('line.s', m.pop.b, 20, 95, C.pale); }, pages: { home, beat, parts, fx } };

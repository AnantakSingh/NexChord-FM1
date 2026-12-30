import { Screen, F, hex, clamp } from './kit.js';
import { Song, FX, PARTS, SECTIONS } from './song.js';
import skyline from './skyline.js';
import choir from './choir.js';
import runner from './runner.js';
import transit from './transit.js';
import bloom from './bloom.js';
const LOOKS = [skyline, choir, runner, transit, bloom], PAGES = [['home', 'Chords'], ['beat', 'Beat'], ['parts', 'Parts'], ['fx', 'Effects']], ICONS = [['chord', 'Chords'], ['beat', 'Beat'], ['parts', 'Parts'], ['fx', 'Effects'], ['sound', 'Sounds'], ['songs', 'Songs']];
const $ = (id) => document.getElementById(id), m = new Song(0); let look = choir, page = 'home', audio = null, low = false;
if (matchMedia('(prefers-reduced-motion: reduce)').matches) m.play = false;

// A canvas that shows one page of one look
class View {
  constructor(canvas, of) { this.c = canvas; this.g = canvas.getContext('2d'); this.s = new Screen(); this.img = this.g.createImageData(240, 240); this.of = of; this.seen = true; eye.observe(canvas); views.set(canvas, this); }
  draw() { const [v, p] = this.of(); m.secName = SECTIONS[m.si]; m.page = p; this.s.clip(); v.pages[p](this.s, m); this.s.clip(); if (m.pop && m.now < m.pop.until) v.popup(this.s, m); const f = this.s.show(this.img); this.g.putImageData(this.img, 0, 0); return f; }
}
const views = new Map(), eye = new IntersectionObserver((l) => l.forEach((e) => { views.get(e.target).seen = e.isIntersecting; }), { rootMargin: '200px' });

$('pick').innerHTML = LOOKS.map((v) => `<button id="look-${v.id}"><canvas width="240" height="240" aria-hidden="true"></canvas><span>${v.name}</span></button>`).join('');
$('pages').innerHTML = PAGES.map(([k, n]) => `<button class="b" id="page-${k}">${n}</button>`).join('');
$('four').innerHTML = PAGES.map(([, n]) => `<figure><canvas width="240" height="240" role="img" aria-label="${n} page"></canvas><figcaption>${n}</figcaption></figure>`).join('');
$('names').innerHTML = ICONS.map(([, n]) => `<span>${n}</span>`).join('');
$('keys').innerHTML = [1, 2, 3, 4, 5, 6, 7].map((i) => `<button id="key-${i}"></button>`).join('');
$('knobs').innerHTML = [0, 1, 2, 3].map((i) => `<label for="knob-${i}"><span></span><input type="range" id="knob-${i}" min="0" max="100"></label>`).join('');
const big = new View($('big'), () => [look, page]);
const small = [...LOOKS.map((v) => new View($('look-' + v.id).firstChild, () => [v, 'home'])), ...PAGES.map(([k], i) => new View($('four').children[i].firstChild, () => [look, k]))];

const dials = () => page === 'fx' ? [FX, m.fx] : page === 'parts' ? [PARTS, m.lv] : [['Filter', 'Motion', 'Space', 'Pump'], m.dial];
function knobs() { const [n, v] = dials(); for (let i = 0; i < 4; i++) { const e = $('knob-' + i); e.value = v[i]; e.previousElementSibling.textContent = n[i]; } }
function keys() { m.keys.forEach((c, i) => { $('key-' + (i + 1)).textContent = c.name + c.q; }); }
function show(id) {
  look = LOOKS.find((v) => v.id === id) ?? choir; const st = document.documentElement.style;
  for (const [k, v] of Object.entries({ ground: look.ground, ink: look.ink, accent: look.accent, on: look.onAccent, head: look.css })) st.setProperty('--' + k, v);
  LOOKS.forEach((v) => $('look-' + v.id).setAttribute('aria-pressed', v === look)); $('name').textContent = look.name; $('idea').textContent = look.idea; $('mood').textContent = look.mood;
  $('moves').innerHTML = look.moves.map((t) => `<li>${t}</li>`).join(''); $('cols').innerHTML = look.colours.map((c) => `<i style="background:${c}"></i>`).join('');
  $('faces').innerHTML = look.faces.map(([f, t]) => `<p class="face" style="font-family:'${f}',sans-serif;font-weight:${{ 'Big Shoulders': 800, Grandstander: 900, Overpass: 900, 'Barlow Semi Condensed': 600, 'Alegreya Sans': 700 }[f] ?? 400}">Midnight Weekend<small>${f}. ${t}.</small></p>`).join('');
  $('size').textContent = `As FM-1 bitmaps: ${Math.round(look.fonts.reduce((n, f) => n + F[f].size, 0) / 1024)} KB of its flash memory. All of it is free to use (SIL Open Font License).`;
  const s = new Screen(228, 38), c = $('icons'), g = c.getContext('2d'), img = g.createImageData(228, 38); s.rect(0, 0, 228, 38, look.iconGround); ICONS.forEach(([k], i) => look.icons[k](s, 7 + i * 38, 7, look.iconInk)); s.show(img); g.putImageData(img, 0, 0); loads.length = 0; small.slice(5).forEach((v) => v.draw());
}
const loads = [];
function turn(p) { page = p; m.pageAt = m.now; PAGES.forEach(([k]) => $('page-' + k).setAttribute('aria-pressed', k === p)); loads.length = 0; knobs(); }
const say = (a, b) => { m.pop = { a, b, until: m.now + 1.5 }; };
const playing = () => { $('play').textContent = m.play ? 'Playing' : 'Stopped'; $('play').setAttribute('aria-pressed', m.play); };

// A plain stand-in sound, so the screens have something to follow
function sound() {
  const x = new AudioContext(), out = new DynamicsCompressorNode(x), wet = new GainNode(x, { gain: .3 }), d = new DelayNode(x, { delayTime: .34, maxDelayTime: 1 }), fb = new GainNode(x, { gain: .4 }), lp = new BiquadFilterNode(x, { type: 'lowpass', Q: .8 }), noise = new AudioBuffer({ length: 22050, sampleRate: 44100 });
  noise.getChannelData(0).forEach((_, i, a) => { a[i] = Math.random() * 2 - 1; }); lp.connect(out); lp.connect(wet); wet.connect(d); d.connect(fb); fb.connect(d); d.connect(out); out.connect(x.destination); let last = [];
  return { x, chord(c) {
    const t = x.currentTime; for (const [g, o] of last) { g.gain.cancelScheduledValues(t); g.gain.setTargetAtTime(0, t, .09); o.forEach((q) => q.stop(t + .7)); } last = []; if (!c) return;
    lp.frequency.setTargetAtTime(250 + (m.dial[0] / 100) ** 2 * 7000, t, .03); wet.gain.value = m.fx[0] / 130;
    [[c.root - 12, .14, 'triangle', 1], ...c.notes.map((n) => [n, .05, 'sawtooth', 0])].forEach(([n, v, type, part]) => { v *= m.mute[part] ? 0 : m.lv[part] / 70; const g = new GainNode(x, { gain: 0 }), o = [-5, 5].map((dt) => new OscillatorNode(x, { type, frequency: 130.81 * 2 ** (((n + 60) % 12 + Math.floor(n / 12) * 12) / 12), detune: dt })); g.gain.setTargetAtTime(v, t, .02); g.gain.setTargetAtTime(v * .55, t + .15, .6); o.forEach((q) => { q.connect(g); q.start(); }); g.connect(lp); last.push([g, o]); });
  }, drum(i) {
    const t = x.currentTime, v = m.lv[4] / 100, g = new GainNode(x); g.connect(out);
    if (i === 0 || i === 5) { const o = new OscillatorNode(x); o.frequency.setValueAtTime(i ? 220 : 150, t); o.frequency.exponentialRampToValueAtTime(i ? 110 : 46, t + .09); g.gain.setValueAtTime(v * .8, t); g.gain.setTargetAtTime(0, t + .03, .09); o.connect(g); o.start(); o.stop(t + .6); return; }
    const n = new AudioBufferSourceNode(x, { buffer: noise }), f = new BiquadFilterNode(x, { type: i < 3 ? 'bandpass' : 'highpass', frequency: [0, 1800, 1500, 8000, 7000, 0, 3500, 6000][i] }); g.gain.setValueAtTime(v * [0, .5, .4, .14, .16, 0, .2, .08][i], t); g.gain.setTargetAtTime(0, t + .01, [0, .06, .07, .018, .09, 0, .01, .02][i]); n.connect(f); f.connect(g); n.start(t, Math.random() * .1, .5);
  } };
}
m.on = (what, v) => { if (audio?.on && !document.hidden) audio[what](v); };

$('pick').addEventListener('click', (e) => { const b = e.target.closest('button'); if (b) { const id = b.id.slice(5); show(id); try { history.replaceState(null, '', '#' + id); } catch { /* (the picture changes all the same) */ } } });
$('pages').addEventListener('click', (e) => { if (e.target.id) turn(e.target.id.slice(5)); });
$('four').addEventListener('click', (e) => { const i = [...$('four').children].indexOf(e.target.closest('figure')); if (i >= 0) { turn(PAGES[i][0]); $('stage').scrollIntoView({ block: 'nearest' }); } });
$('roll').onclick = () => { m.roll(); m.pop = null; keys(); m.play = true; playing(); };
$('play').onclick = () => { m.toggle(); if (!m.play) audio?.chord(null); playing(); };
$('save').onclick = () => say('Saved', m.song.name);
$('batt').onclick = (e) => { low = !low; m.batt = low ? 1 : 3; e.target.setAttribute('aria-pressed', low); if (low) say('Battery low', 'Plug in USB soon'); };
$('sound').onclick = (e) => { audio ??= sound(); audio.on = !audio.on; audio.x.resume(); if (audio.on) { if (m.play || m.held) audio.chord(m.cur); } else audio.chord(null); e.target.textContent = audio.on ? 'Sound on' : 'Sound off'; e.target.setAttribute('aria-pressed', audio.on); };
$('knobs').addEventListener('input', (e) => { dials()[1][+e.target.id.slice(5)] = +e.target.value; });
const down = (i) => { m.press(i); $('key-' + (i + 1)).classList.add('on'); }, up = () => { document.querySelectorAll('#keys .on').forEach((b) => b.classList.remove('on')); if (m.held) { m.release(); if (!m.play) audio?.chord(null); } };
$('keys').addEventListener('pointerdown', (e) => { const b = e.target.closest('button'); if (b) { up(); down(+b.id.slice(4) - 1); } });
for (const k of ['pointerup', 'pointercancel', 'blur']) addEventListener(k, up);
$('keys').addEventListener('keydown', (e) => { if ((e.key === 'Enter' || e.key === ' ') && !e.repeat && e.target.id) { e.preventDefault(); up(); down(+e.target.id.slice(4) - 1); } });
addEventListener('keydown', (e) => { if (e.repeat || e.ctrlKey || e.metaKey || e.altKey) return; if (e.key >= '1' && e.key <= '7') { up(); down(+e.key - 1); } });
addEventListener('keyup', (e) => { if ((e.key >= '1' && e.key <= '7') || e.key === 'Enter' || e.key === ' ') up(); });
addEventListener('hashchange', () => show(location.hash.slice(1)));

let was = performance.now(), due = 0, next = 0, told = 0;
function frame(t) {
  requestAnimationFrame(frame); m.tick(Math.min(.1, (t - was) / 1000)); was = t; const t0 = performance.now();
  if (t >= due) { due = Math.max(due + 40, t - 40); if (big.seen) { loads.push(big.draw()); if (loads.length > 100) loads.shift(); } }
  for (let i = 0; i < small.length && performance.now() - t0 < 7; i++) { const v = small[next = (next + 1) % small.length]; if (v.seen) v.draw(); }   // the rest as time allows
  if (t - told > 500 && loads.length > 12) { told = t; const l = loads.slice(3), a = l.reduce((x, y) => x + y, 0) / l.length; $('load').firstChild.style.width = clamp(a) * 100 + '%'; $('cost').textContent = `Yes. About ${Math.max(1, Math.round(a * 100))}% of the screen changes from one picture to the next, so sending it takes about ${(a * 21).toFixed(1)} of the 40 milliseconds there are.`; }
}
globalThis.lab = { m, turn, show, loads }; m.tick(0); show(location.hash.slice(1) || 'choir'); turn('home'); keys(); playing(); requestAnimationFrame(frame);

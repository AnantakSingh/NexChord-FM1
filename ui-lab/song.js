// The song all the screens show: chords, a beat, five parts, and a clock.
const SHARP = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'], FLAT = ['C', 'D♭', 'D', 'E♭', 'E', 'F', 'G♭', 'G', 'A♭', 'A', 'B♭', 'B'];
const IV = { '': [0, 4, 7], m: [0, 3, 7], 7: [0, 4, 7, 10], m7: [0, 3, 7, 10], maj7: [0, 4, 7, 11], 9: [0, 4, 7, 10, 14], m9: [0, 3, 7, 10, 14], maj9: [0, 4, 7, 11, 14], dim: [0, 3, 6], sus4: [0, 5, 7], 13: [0, 4, 10, 14, 21], m11: [0, 3, 7, 10, 17], 6: [0, 4, 7, 9] };
const MAJ = [[0, 'maj7'], [2, 'm7'], [4, 'm7'], [5, 'maj7'], [7, '7'], [9, 'm7'], [11, 'dim']], MIN = [[0, 'm7'], [2, 'dim'], [3, 'maj7'], [5, 'm7'], [7, 'm7'], [8, 'maj7'], [10, '7']];
export const DRUMS = ['Kick', 'Snare', 'Clap', 'Hat', 'Open', 'Tom', 'Rim', 'Shake'], PARTS = ['Chords', 'Bass', 'Lead', 'Layer', 'Drums'], SECTIONS = ['Verse', 'Chorus'], FX = ['Echo', 'Reverb', 'Drive', 'Crush'];
const b = (...r) => r.map((s) => [...s].map((c) => c === 'x'));
const BEATS = [
  b('x......x..x.....', '....x.......x...', '................', 'x.x.x.x.x.x.x.x.', '..............x.', '................', '.......x........', '..x...x...x...x.'),
  b('x...x...x...x...', '................', '....x.......x...', '..x...x...x...x.', '......x.......x.', '................', '...x......x.....', 'xxxxxxxxxxxxxxxx'),
  b('x.....x.x.......', '....x.......x..x', '............x...', 'x.xxx.x.x.xxx.x.', '................', '..........x..x..', '................', '................')];
const SONGS = [
  { name: 'Midnight Weekend', bpm: 81, key: 8, minor: 1, sound: 'Aurora', beat: 0, secs: [[[8, 'm9'], [4, 'maj9'], [11, '6'], [6, '7']], [[1, 'm7'], [6, '9'], [11, 'maj7'], [4, 'maj7']]] },
  { name: 'Paper Lanterns', bpm: 96, key: 5, minor: 0, flat: 1, sound: 'Soft Tines', beat: 2, secs: [[[5, 'maj9'], [2, 'm7'], [10, 'maj7'], [0, '13']], [[7, 'm9'], [0, '7'], [9, 'm7'], [2, 'm7']]] },
  { name: 'Glass Harbor', bpm: 118, key: 2, minor: 1, flat: 1, sound: 'Glass Pluck', beat: 1, secs: [[[2, 'm9'], [10, 'maj7'], [5, 'maj7'], [0, '6']], [[7, 'm7'], [9, 'm7'], [10, 'maj9'], [0, 'sus4']]] },
  { name: 'Slow Satellite', bpm: 72, key: 9, minor: 0, sound: 'Warm Choir', beat: 0, secs: [[[9, 'maj9'], [6, 'm11'], [2, 'maj7'], [4, '9']], [[11, 'm9'], [4, '13'], [1, 'm7'], [6, 'm7']]] }];

export class Song {
  constructor(n = 0) {
    this.now = 0; this.play = true; this.lv = [78, 64, 52, 34, 70]; this.mute = [0, 0, 0, 1, 0]; this.dial = [62, 35, 48, 30]; this.fx = [45, 60, 22, 12];
    this.batt = 3; this.pop = null; this.n = n - 1; this.on = () => {}; this.prev = null; this.pageAt = -9; this.roll(); this.rollAt = -9; this.chordAt = -.4;
  }
  names(pc) { return (this.song.flat ? FLAT : SHARP)[(pc % 12 + 12) % 12]; }
  chord([root, q]) { return { root, q, name: this.names(root), notes: IV[q].map((i) => root + i), pcs: IV[q].map((i) => (root + i) % 12), spell: IV[q].map((i) => this.names(root + i)) }; }
  roll() {
    this.n = (this.n + 1) % SONGS.length; const s = this.song = SONGS[this.n];
    this.key = this.names(s.key) + (s.minor ? ' minor' : ' major'); this.keyShort = this.names(s.key) + (s.minor ? ' min' : ' maj'); this.beat = BEATS[s.beat].map((r) => r.slice());
    this.secs = s.secs.map((c) => c.map((x, i) => ({ ...this.chord(x), at: i * 16, len: 16 }))); this.keys = (s.minor ? MIN : MAJ).map(([d, q]) => this.chord([(s.key + d) % 12, q]));
    this.pos = 0; this.si = 0; this.held = null; this.last = -1; this.hit = {}; this.set(this.secs[0][0]); this.rollAt = this.now;
  }
  set(c) { this.prev = this.cur; this.cur = c; this.chordAt = this.now; this.on('chord', c); }
  press(i) { this.held = this.keys[i]; this.set(this.held); }
  release() { if (!this.held) return; this.held = null; this.freeAt = this.now; if (this.play) this.set(this.list[this.ci]); }
  toggle() { this.play = !this.play; if (this.play) { this.pos = 0; this.last = -1; if (!this.held) this.set(this.list[0]); } }
  get list() { return this.secs[this.si]; }
  get ci() { return Math.min(3, this.pos / 16 | 0); }
  get step() { return (this.pos | 0) % 16; }
  tick(dt) {
    this.now += dt;
    if (this.play) {
      this.pos += dt * this.song.bpm / 15; if (this.pos >= 64) { this.pos -= 64; this.si ^= 1; }
      const st = this.pos | 0;
      if (st !== this.last) { this.last = st; this.beat.forEach((r, i) => { if (r[st % 16]) { this.hit[i] = this.now; if (!this.mute[4]) this.on('drum', i); } }); if (st % 16 === 0 && !this.held) this.set(this.list[this.ci]); }
    }
    const e = (i, t) => this.hit[i] === undefined ? 0 : Math.exp(-(this.now - this.hit[i]) / t);
    this.ct = this.now - this.chordAt; this.rt = this.now - this.rollAt; this.pt = this.now - this.pageAt; this.env = DRUMS.map((_, i) => e(i, .11));
    this.kick = this.env[0]; this.snare = Math.max(this.env[1], this.env[2]); this.hat = this.env[3]; const live = this.held || this.play;
    this.amp = live ? .55 + .45 * Math.exp(-this.ct * 1.4) : Math.max(0, .5 - (this.now - Math.max(this.chordAt, this.freeAt ?? 0)) * .5);
  }
}

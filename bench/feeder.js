// Plays what engine-worker.js makes (see there): blocks of samples in a queue, and a word back on how much was used.
class Feeder extends AudioWorkletProcessor {
  constructor() {
    super();
    this.q = []; this.at = 0; this.used = 0; this.dry = false; this.on = false; this.n = 0; this.last = [0, 0];
    this.port.onmessage = ({ data: { port } }) => { this.out = port; port.onmessage = (e) => { this.q.push(e.data); }; };
  }
  process(_, [[L, R]]) {
    let i = 0;
    while (i < L.length && this.q.length) {
      const { l, r } = this.q[0], n = Math.min(L.length - i, l.length - this.at);
      L.set(l.subarray(this.at, this.at + n), i); R?.set(r.subarray(this.at, this.at + n), i);
      i += n; this.at += n; this.used += n;
      if (this.at === l.length) { this.q.shift(); this.at = 0; }
    }
    if (i) { this.last = [L[i - 1], R ? R[i - 1] : 0]; this.on = true; }
    if (i < L.length && this.on) {      // nothing left: fade from the last sample instead of a click
      this.dry = true;
      for (let k = i, g = 1; k < L.length; k++) { g *= 0.95; L[k] = this.last[0] * g; if (R) R[k] = this.last[1] * g; }
      this.last = [0, 0];
    }
    if (++this.n % 2 === 0 && this.out) { this.out.postMessage({ used: this.used, dry: this.dry }); this.dry = false; }
    return true;
  }
}
registerProcessor("feeder", Feeder);

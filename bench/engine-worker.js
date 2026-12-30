// The emulator away from the sound: worklet.js's own processor, run here in a worker, a little ahead of what is heard.
// The browser's audio thread must be done every 3 ms, whatever happens; here a slow moment only eats into the buffer.
// feeder.js plays what this makes and says how much it has used. The buffer grows when it ever runs dry, and shrinks
// again when all is calm.
let made;
self.sampleRate = 44100;
self.AudioWorkletProcessor = class { constructor() { this.port = { postMessage: (m, t) => self.postMessage(m, t || []), onmessage: null }; } };
self.registerProcessor = (_, C) => { made = C; };
if (!self.joined) importScripts("worklet.js");           // (joined: app.js has put it in front of this file)
const Q = 128, BATCH = 2, MOST = 6144;
let total = 0, fm1, out, sent = 0, used = 0, floor = 1024, want = 1024, dry = 0, calm = 0, busy = false;

function fill() {
  if (!out || busy) return;
  busy = true;
  // (a few at a time, so that a key pressed meanwhile is not kept waiting)
  for (let n = 0; n < 6 && sent - used < want; n++) {
    const l = new Float32Array(Q * BATCH), r = new Float32Array(Q * BATCH);
    for (let i = 0; i < BATCH; i++) fm1.process([], [[l.subarray(i * Q, i * Q + Q), r.subarray(i * Q, i * Q + Q)]]);
    sent += Q * BATCH;
    out.postMessage({ l, r }, [l.buffer, r.buffer]);
  }
  busy = false;
  if (sent - used < want) more.port2.postMessage(0);
}
const more = new MessageChannel();
more.port1.onmessage = fill;

const WARM = 44100 * 3;                 // the first seconds, while the emulator learns the firmware's code: a long buffer
let since = -1;                         // when this firmware's sound began, in samples heard
function heard({ data: m }) {
  used = m.used;
  if (!fm1.playing) { since = -1; want = 3072; }
  else if (since < 0) since = used;
  else if (used - since < WARM) want = 3072;
  else if (used - since < WARM + 512) { want = floor; calm = used; since -= 512; }
  else if (m.dry) { total++; want = Math.min(MOST, want + 512); if (++dry > 3) floor = Math.min(want, 3072); calm = used; }
  else if (used - calm > 44100 * 3) { calm = used; want = Math.max(floor, want - 256); if (want === floor) dry = 0; }
  fill();
}

const waiting = [];
self.onmessage = (e) => {
  const m = e.data;
  if (m.type === "sound") {
    fm1 = new made();
    floor = want = m.buffer;
    out = m.port;
    out.onmessage = heard;
    for (const w of waiting.splice(0)) fm1.port.onmessage({ data: w });
    fill();
  } else if (m.type === "buffer?") self.postMessage({ type: "buffer", want, total });
  else if (fm1) fm1.port.onmessage({ data: m });
  else waiting.push(m);
};
self.postMessage({ type: "here" });

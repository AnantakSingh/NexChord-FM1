// The hardware check: a firmware run away from the sound, timed as an FM-1 is (fm1-emu's strict mode: measured
// instruction costs, flash cache misses, misaligned accesses fault, the screen's transfers take their time),
// while every control is worked. It is slower than real time, so nothing is heard.
import { jitImports } from "./jit.js";

const FRAMES = 128, MS = 44.1 / FRAMES;
onmessage = async ({ data: { wasm, bytes, sectors, chip } }) => {
  try { postMessage({ done: await check(wasm, new Uint8Array(bytes), sectors && new Uint8Array(sectors), chip) }); }
  catch (e) { postMessage({ error: String(e.message || e) }); }
};

async function check(wasm, bytes, sectors, chip) {
  let x;
  x = (await WebAssembly.instantiate(wasm, { env: jitImports(() => x) })).instance.exports;
  x.fm1_strict(1);
  x.fm1_flash_part(chip === "new" ? 1 : 0);
  x.fm1_ahead(1024);
  const copy = (b) => { const p = x.fm1_alloc(b.length); new Uint8Array(x.memory.buffer, p, b.length).set(b); return p; };
  if (x.fm1_boot_fwsc(copy(bytes), bytes.length, 0, 0, 240) !== 0) throw new Error("this file is not an FM-1 update package");
  if (sectors?.length) x.fm1_flash_restore(copy(sectors), sectors.length);
  const TOTAL = 8300;
  let ran = 0, peak = 0, sum = 0, n = 0, audioAt = 0;
  const run = (ms) => {
    for (let i = Math.max(1, Math.round(ms * MS)); i > 0; i--) {
      const have = x.fm1_render(FRAMES, 5e6);
      if (have && !audioAt) audioAt = x.fm1_ms();
      for (const v of new Float32Array(x.memory.buffer, x.fm1_out_l(), FRAMES)) { peak = Math.max(peak, Math.abs(v)); sum += v * v; n++; }
      ran += FRAMES / 44.1;
      if (i % 16 === 0) postMessage({ at: Math.min(0.99, ran / TOTAL) });
      if (x.fm1_halted()) return;
    }
  };
  const stages = [];
  const stage = (name, fn) => {
    if (x.fm1_halted()) { stages.push({ name, ok: null }); return; }
    const s0 = x.fm1_starved();
    peak = sum = n = 0;
    postMessage({ name });
    fn();
    stages.push({ name, ok: !x.fm1_halted(), gaps: x.fm1_starved() - s0, peak, level: Math.sqrt(sum / Math.max(1, n)) });
  };
  const key = (id, d) => x.fm1_key(id, d);
  let lit = 0;
  stage("Boot", () => {
    run(3200);
    for (const v of new Uint16Array(x.memory.buffer, x.fm1_lcd(), 57600)) if (v) lit++;
  });
  stages[0].gaps = 0;                       // (before the sound starts there is nothing to miss)
  stage("Hold a chord", () => { for (const k of [21, 25, 28]) key(k, 1); run(900); for (const k of [21, 25, 28]) key(k, 0); run(100); });
  stage("Press every button", () => { for (let b = 0; b < 14; b++) { key(b, 1); run(55); key(b, 0); run(55); } });
  stage("Turn every knob", () => { for (let e = 0; e < 7; e++) for (const d of [1, 1, -1, -1]) { x.fm1_enc(e, d); run(22); } });
  stage("Eight keys at once", () => { const ks = [14, 18, 21, 25, 28, 32, 35, 39]; for (const k of ks) { key(k, 1); run(12); } run(1100); for (const k of ks) key(k, 0); });
  stage("Play fast", () => { for (let i = 0; i < 12; i++) { const k = 14 + (i * 7) % 27; key(k, 1); run(40); key(k, 0); run(20); } });
  let why = "";
  if (x.fm1_halted()) { const m = new Uint8Array(x.memory.buffer); for (let p = x.fm1_halt_text(); m[p]; p++) why += String.fromCharCode(m[p]); }
  return { stages, why, screen: lit > 200, audioAt, core1: !!x.fm1_pc(1), ms: x.fm1_ms() };
}

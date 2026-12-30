// The FM-1 test bench: the page around the emulator. The machine itself runs in worklet.js (fm1-emu, in the audio
// thread); device3d.js draws the instrument and takes its input; check-worker.js does the hardware check.
import { SaveStore, packageHash, changedSectors, packSectors, exportSave, importSave, MAX_PACKAGE } from "./persistence.js";
import { device3d, ENCODERS } from "./device3d.js";

const $ = (id) => document.getElementById(id);
const el = (tag, text, cls) => { const e = document.createElement(tag); if (text != null) e.textContent = text; if (cls) e.className = cls; return e; };
const kept = (k, v) => { try { return v === undefined ? localStorage.getItem("bench." + k) : localStorage.setItem("bench." + k, v); } catch { return null; } };
const store = new SaveStore();
const CLOCKS = [60, 80, 100, 120, 160, 200, 240];
const CONTROL = ["OCT−", "OCT+", "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"];
const ENC = ["SELECT", "ALGORITHM", "KNOB 1", "KNOB 2", "KNOB 3", "KNOB 4", "PRESETS", "MASTER"];

let list = [], fw = null, mine = [];
let wasm, ctx, node, engine, gain, dev;
let seq = 0, session = null, booting = false, powered = false;
const down = new Uint8Array(41), latched = new Uint8Array(41), clicks = new Int32Array(8);
let pot = Number(kept("pot") ?? 800), leds = null, last = null;

let msgTimer = 0;
function say(text, ms = 4500) {
  $("msg").textContent = text;
  $("msg").hidden = !text;
  clearTimeout(msgTimer);
  if (text && ms) msgTimer = setTimeout(() => { $("msg").hidden = true; }, ms);
}

// ------------------------------------------------------------ the controls
const send = (m) => engine?.postMessage(m);
function key(id, on, latch) {
  if (on && latched[id]) { latched[id] = 0; down[id] = 0; send({ type: "key", id, down: false }); return; }
  if (!on && latch) { latched[id] = 1; return; }      // right click or Shift: held until it is pressed again
  if (!on && latched[id]) return;
  if (!!down[id] === !!on) return;
  down[id] = on ? 1 : 0;
  send({ type: "key", id, down: !!on });
}
function turn(enc, n) {
  clicks[enc] += n;
  for (let i = Math.abs(n); i > 0; i--) send({ type: "enc", enc, clicks: Math.sign(n) });
  tip(enc);
}
function setPot(d) {
  pot = Math.min(1023, Math.max(0, pot + d));
  kept("pot", Math.round(pot));
  send({ type: "pot", value: Math.round(pot) });
  tip(7);
}
let tipTimer = 0;
function tip(id) {
  const w = dev.where(id);
  $("tip").textContent = id === 7 ? `MASTER ${Math.round(pot / 10.23)}%` : `${ENC[id]} ${clicks[id] > 0 ? "+" : ""}${clicks[id]}`;
  $("tip").style.left = `${Math.min(innerWidth - 80, Math.max(80, w.x))}px`;
  $("tip").style.top = `${Math.max(40, w.y - w.h / 2 - 12)}px`;
  $("tip").hidden = false;
  clearTimeout(tipTimer);
  tipTimer = setTimeout(() => { $("tip").hidden = true; }, 900);
}
function letGo() { for (let i = 0; i < 41; i++) if (down[i]) { down[i] = 0; send({ type: "key", id: i, down: false }); } latched.fill(0); }

const PIANO = "awsedftgyhujkolp;'";
const KEYS = { z: 0, x: 1, 1: 2, 2: 3, 3: 4, 4: 5, 5: 6, 6: 7, 7: 8, 8: 9, 9: 10, 0: 11, " ": 12, r: 13 };
const TURN = { ArrowLeft: [0, -1], ArrowRight: [0, 1], ArrowDown: [6, -1], ArrowUp: [6, 1], "[": [1, -1], "]": [1, 1],
  F1: [2, -1], F2: [2, 1], F3: [3, -1], F4: [3, 1], F5: [4, -1], F6: [4, 1], F7: [5, -1], F8: [5, 1] };
const typed = new Map();
addEventListener("keydown", (e) => {
  if (e.key === "Escape") { if (!$("panel").hidden) panel(null); else letGo(); return; }
  if (e.metaKey || e.ctrlKey || e.altKey || /^(INPUT|SELECT|TEXTAREA)$/.test(e.target.tagName)) return;
  if (e.key === " " && e.target.tagName === "BUTTON") return;
  if (TURN[e.key]) { e.preventDefault(); turn(...TURN[e.key]); return; }
  const k = e.key.toLowerCase(), i = PIANO.indexOf(k), id = i >= 0 ? 21 + i : KEYS[k];
  if (id === undefined || e.repeat) return;
  e.preventDefault();
  typed.set(e.code, id);
  key(id, true);
});
addEventListener("keyup", (e) => { const id = typed.get(e.code); if (id !== undefined) { typed.delete(e.code); key(id, false); } });
addEventListener("blur", () => { for (const id of typed.values()) key(id, false); typed.clear(); });

// ------------------------------------------------------------ the machine
// a worker that has said it is there
const worker = (url) => new Promise((ok, no) => {
  const w = new Worker(url), timer = setTimeout(() => no(new Error("the emulator's worker did not start")), 8000);
  w.onerror = (e) => { clearTimeout(timer); w.terminate(); no(new Error(e.message || "the emulator's worker did not load")); };
  w.onmessage = () => { clearTimeout(timer); ok(w); };
});
async function powerOn() {
  if (powered) return;
  powered = true;
  $("on").hidden = true;
  try {
    ctx = new AudioContext({ sampleRate: 44100, latencyHint: "interactive" });
    ctx.resume();
    // where a worklet or a worker may not come from this address: the same file, as a blob
    const text = async (f) => (await fetch(f)).text(), blob = (code) => URL.createObjectURL(new Blob([code], { type: "text/javascript" }));
    try { await ctx.audioWorklet.addModule("feeder.js"); } catch { await ctx.audioWorklet.addModule(blob(await text("feeder.js"))); }
    node = new AudioWorkletNode(ctx, "feeder", { numberOfInputs: 0, outputChannelCount: [2] });
    const pipe = new MessageChannel();
    node.port.postMessage({ port: pipe.port1 }, [pipe.port1]);
    engine = await worker("engine-worker.js").catch(async () => {
      const w = await text("engine-worker.js"), at = w.indexOf("if (!self.joined)");
      return worker(blob(w.slice(0, at) + await text("worklet.js") + "\nself.joined = true;\n" + w.slice(at)));
    });
    engine.onmessage = (e) => heard(e.data);
    engine.onerror = (e) => heard({ type: "error", seq: session?.seq, message: e.message || "the emulator's worker did not load" });
    engine.postMessage({ type: "sound", port: pipe.port2, buffer: kept("latency") === "playback" ? 3072 : 1024 }, [pipe.port2]);
    gain = new GainNode(ctx, { gain: Number(kept("vol") ?? 0.8) });
    node.connect(gain).connect(ctx.destination);
    await boot();
  } catch (e) {
    powered = false;
    $("on").hidden = false;
    say(`The sound could not start: ${e.message}`, 0);
  }
}
// iOS stops the sound when the page is left; a touch brings it back
for (const t of ["pointerdown", "keydown"]) addEventListener(t, () => { if (ctx && ctx.state !== "running") ctx.resume(); }, true);

const waiting = new Map();
function snapshot(pause) {
  return new Promise((done) => {
    const request = Math.random();
    const timer = setTimeout(() => { waiting.delete(request); done(); }, 2500);
    waiting.set(request, () => { clearTimeout(timer); done(); });
    send({ type: "snapshot", seq: session.seq, request, pause });
  });
}
async function bytesOf(f) {
  if (f.bytes) return f.bytes;
  if (f.hash) return (await store.load(f.hash)).package;
  const r = await fetch(f.file);
  if (!r.ok) throw new Error(`its file did not load (${r.status})`);
  return (f.bytes = Uint8Array.from(atob((await r.json()).base64), (c) => c.charCodeAt(0)));
}
const hinted = new Set();
let bootDone = null;
async function boot({ reset = false, record = null } = {}) {
  if (!powered || !fw || booting) return;
  booting = true;
  letGo();
  const f = fw, mhz = Math.max(Number(kept("mhz") || 120), f.minMhz || 0);
  $("fby").textContent = "Starting up";
  try {
    if (session) await snapshot(true);
    await session?.saving;
    const bytes = await bytesOf(f), hash = await packageHash(bytes);
    let old = null;
    try { old = await store.load(hash); } catch { /* no storage here: it starts fresh */ }
    const sectors = reset ? [] : record?.sectors ?? old?.sectors ?? [];
    const next = { seq: ++seq, f, mhz, base: null, sectors, revision: old?.revision || 0, force: !!(reset || record || f.own),
      record: { version: 1, hash, name: f.name, byo: !!f.own, package: bytes, url: f.repo || null, sectors, revision: old?.revision || 0 } };
    await new Promise((ok, no) => {
      const timer = setTimeout(() => { send({ type: "cancel-boot" }); no(new Error("it did not start in 30 seconds")); }, 30000);
      bootDone = { ok: () => { clearTimeout(timer); ok(); }, no: (e) => { clearTimeout(timer); no(e); } };
      session = next;
      last = null;
      send({ type: "boot", seq: next.seq, wasm: wasm.slice(0), package: bytes.slice().buffer, sectors: packSectors(sectors).buffer, mhz, chip: kept("flash") === "new" ? "uc25hq80" : "" });
    });
    send({ type: "pot", value: Math.round(pot) });
    clicks.fill(0);
    title();
    renderList();
    if (f.hint && !hinted.has(f.id)) { hinted.add(f.id); say(f.hint); }
    if (next.force) keep(next);
  } catch (e) {
    session = null;
    dev.dark();
    $("fby").textContent = "Did not start";
    say(`${f.name} can't run here: ${e.message}`, 0);
  }
  bootDone = null;
  booting = false;
  if (fw !== f) boot();                    // another was picked meanwhile
}
function keep(s) {
  s.saving = (s.saving || Promise.resolve()).then(async () => {
    s.record.sectors = s.sectors;
    s.record.revision = s.revision;
    try { s.revision = await store.save({ ...s.record }, "bench." + (s.f.id || s.record.hash)); s.lost = ""; }
    catch (e) { if (!s.lost) say(`This browser could not keep your save: ${e.message}`); s.lost = e.message; }
  });
  return s.saving;
}
// (an instruction the emulator has not learned is its own gap: said apart from a crash)
const gap = (why) => /UnknownInstruction|Unimplemented/i.test(why || "");
const whyText = (name, why) => gap(why) ? `${name} uses a processor instruction this emulator doesn't know yet, so it can't run here. That says nothing about how it runs on a real FM-1.`
  : `${name} crashed: ${why || "the processor stopped"}`;
function heard(m) {
  if (m.type === "buffer") { buffer = m; return; }
  if (m.type === "error") {
    if (bootDone) bootDone.no(new Error(m.message.replace(/^boot: (Error: )?/, "")));
    else say(`The emulator stopped: ${m.message}`, 0);
    return;
  }
  if (!session || m.seq !== session.seq) return;
  if (m.type === "booted") { session.base = m.base; session.flash = m.flash; bootDone?.ok(); }
  else if (m.type === "snapshot") {
    if (m.flash && session.base) {
      const sectors = changedSectors(session.base, m.flash);
      const same = sectors.length === session.sectors.length && sectors.every((s, i) => s.at === session.sectors[i].at && s.data.every((v, k) => v === session.sectors[i].data[k]));
      session.flash = m.flash;
      session.sectors = sectors;
      if (!same) keep(session);
      if (open === "chip") flashMap();
    }
    waiting.get(m.request)?.();
    waiting.delete(m.request);
  } else if (m.type === "frame") {
    if (m.lcd) { dev.lcd(m.lcd); lens(); }
    leds = m.leds;
    if (m.halted && !last?.halted) say(whyText(session.f.name, m.why), 0);
    pace(m);
    last = m;
    if (open === "chip") figures(m);
  }
}
// how well this device keeps up: said once when it does not
let slow = 0, load = 0, buffer = null;
function pace(m) {
  if (!m.quanta || !m.playing) return;
  load = load * 0.9 + 0.1 * m.busy / (m.quanta * m.frames / 44.1);
  slow = load > 0.95 ? slow + 1 : 0;
  if (slow === 90) say(session.mhz > 80 ? "This device can't quite keep up. Under Chip, choose a lower processor speed." : "This device can't quite keep up, so the sound may break up.", 9000);
}

// ------------------------------------------------------------ choosing a firmware
function title() {
  $("fname").textContent = fw.name;
  $("fby").textContent = [fw.version, fw.by && `by ${fw.by}`].filter(Boolean).join(" ") || "Your own file";
  $("guide").hidden = !fw.guide;
  $("gtitle").textContent = `Playing ${fw.name}`;
  $("grows").replaceChildren(...(fw.guide || []).map(([a, b]) => { const r = el("tr"); r.append(el("td", a), el("td", b)); return r; }));
}
function pick(f, go = true) {
  fw = f;
  kept("fw", f.id || f.hash || "");
  title();
  renderList();
  if (dev) renderLabels();
  $("checkout").replaceChildren();
  if (!go) return;
  if (innerWidth < 900) panel(null);
  if (powered) boot(); else powerOn();
}
const kindOf = (f) => [f.name, f.by, f.about, f.licence, f.kind].flat().join(" ").toLowerCase();
let many = 60;
function renderList() {
  const words = $("find").value.toLowerCase().split(/\s+/).filter(Boolean);
  const all = [...mine, ...list.filter((f) => f.file), ...list.filter((f) => !f.file)].filter((f) => { const t = kindOf(f); return words.every((w) => t.includes(w)); });
  $("list").replaceChildren(...all.slice(0, many).map((f) => {
    const li = el("li", null, f === fw ? "sel" : ""), top = el("div", null, "top"), who = el("div");
    who.append(el("b", f.name), el("br"), el("small", [f.version, f.by, f.licence].filter(Boolean).join(", ")));
    top.append(who);
    if (f.file || f.own) {
      const b = el("button", f === fw && powered ? "Restart" : "Run", f === fw ? "key" : "key hot");
      b.type = "button";
      b.onclick = () => pick(f);
      top.append(b);
    }
    li.append(top);
    if (f.about) li.append(el("p", f.about));
    if (f.guide) {
      const row = el("div", null, "row"), g = el("button", "How to play", "key");
      g.type = "button";
      g.onclick = () => { if (fw !== f) pick(f, false); panel("help"); };
      row.append(g);
      if (downloads) {
        const d = el("button", "Save the .fwsc", "key");
        d.type = "button";
        d.onclick = async () => { try { const b = await bytesOf(f); await downloads.save({ filename: `NexChord-FM1-${f.version}.fwsc`, data: new Blob([b]) }); } catch (e) { if (e?.message) say(`Not saved: ${e.message}`); } };
        row.append(d);
      }
      li.append(row);
    }
    if (!f.own) {
      const p = el("p"), link = (text, url) => { const a = el("a", text); a.href = url; a.target = "_blank"; a.rel = "noopener"; return a; };
      if (!f.file) p.append(link("Download", f.get), ", then open the file here. ");
      if (/^https:/.test(f.repo)) p.append(link("Source code", f.repo));
      li.append(p);
    }
    return li;
  }));
  if (!all.length) $("list").append(el("li", "Nothing matches. Try fewer words, or open a .fwsc file."));
  $("more").hidden = all.length <= many;
}
async function openFile(file) {
  if (!file) return;
  if (file.size > MAX_PACKAGE) return say("That file is too large to be FM-1 firmware.");
  const bytes = new Uint8Array(await file.arrayBuffer());
  const f = { own: true, name: file.name.replace(/(\.fwsc|\.bin)+$/i, ""), bytes, hash: await packageHash(bytes), about: "", by: "" };
  mine = [f, ...mine.filter((m) => m.hash !== f.hash)];
  pick(f);
}

// ------------------------------------------------------------ the panel, and what is in it
let open = null;
const TITLES = { fw: "Firmware", check: "Hardware check", chip: "Inside the chip", help: "Help" };
function panel(name) {
  open = name === open ? null : name;
  $("panel").hidden = !open;
  $("stage").classList.toggle("open", !!open);
  for (const b of document.querySelectorAll("#tools [data-panel]")) b.setAttribute("aria-expanded", b.dataset.panel === open);
  for (const p of document.querySelectorAll("[data-p]")) p.hidden = p.dataset.p !== open;
  if (open) $("ptitle").textContent = TITLES[open];
  if (open === "chip") { flashMap(); if (last) figures(last); else $("figs").replaceChildren(el("p", "Switch the FM-1 on to see it work.")); }
  layout();
}
function figures(m) {
  const mhz = session.mhz, rows = [["Core 0 is at", "0x" + m.pc[0].toString(16)], ["Core 1", m.pc[1] ? "0x" + m.pc[1].toString(16) : "not used"],
    ["Clock", `${mhz} MHz`], ["Run so far", `${(m.ms / 1000).toFixed(1)} s, ${m.minsns.toLocaleString()} million steps`],
    ["Lit keys and buttons", String([...m.leds].filter((v) => v > 0.02).length)], ["Load on this device", `${Math.round(load * 100)}%`], ["Sound buffer", buffer ? `${Math.round(buffer.want / 44.1)} ms` : ""], ["Fast mode", m.jit?.regions ? "on" : "off"]];
  send({ type: "buffer?" });
  if ($("figs").children.length !== rows.length) $("figs").replaceChildren(...rows.map(([k]) => { const d = el("div", null, "fig"); d.append(el("span", k), el("b")); return d; }));
  rows.forEach(([, v], i) => { $("figs").children[i].lastChild.textContent = v; });
}
function flashMap() {
  const s = session, changed = new Set(s?.sectors.map((x) => x.at / 4096));
  $("map").replaceChildren(...Array.from({ length: 256 }, (_, i) => {
    let used = false;
    if (s?.base) { const at = i * 4096; for (let k = at; k < at + 4096; k += 16) if (s.base[k] !== 255) { used = true; break; } }
    return el("i", null, changed.has(i) ? "new" : used ? "used" : "");
  }));
}
const MARK = { ok: '<svg viewBox="0 0 20 20" fill="none" stroke="#0b7a5f" stroke-width="3"><path d="M3 11l5 5 9-12"/></svg>', bad: '<svg viewBox="0 0 20 20" fill="none" stroke="#c62a0b" stroke-width="3"><path d="M4 4l12 12M16 4L4 16"/></svg>', off: '<svg viewBox="0 0 20 20" stroke="#789" stroke-width="3"><path d="M4 10h12"/></svg>' };
let checker = null;
async function check() {
  if (checker) { checker.terminate(); checker = null; checkIdle(); return; }
  const f = fw, out = $("checkout");
  const bytes = await bytesOf(f);
  out.replaceChildren(el("p", "Starting"));
  $("checkbar").hidden = false;
  $("checkbar").value = 0;
  $("checkgo").textContent = "Stop the check";
  checker = new Worker("check-worker.js", { type: "module" });
  checker.onerror = (e) => finish({ error: e.message || "the check could not start" });
  checker.onmessage = (e) => { const m = e.data; if (m.at) $("checkbar").value = m.at; if (m.name) out.replaceChildren(el("p", m.name)); if (m.done || m.error) finish(m); };
  checker.postMessage({ wasm: wasm.slice(0), bytes: bytes.slice().buffer, chip: kept("flash") });
  function finish(m) {
    checker?.terminate();
    checker = null;
    checkIdle();
    if (m.error) return out.replaceChildren(el("p", `The check could not run: ${m.error}`));
    const r = m.done, gaps = r.stages.reduce((n, s) => n + (s.gaps || 0), 0), good = !r.why && r.screen && r.audioAt;
    const v = el("p", !good ? (gap(r.why) ? `${f.name} can't be checked here` : r.why ? `${f.name} crashed` : !r.audioAt ? `${f.name} never started its sound` : `${f.name} left the screen empty`) : gaps ? `${f.name} runs, but its sound breaks up` : `${f.name} passed`, "verdict");
    v.dataset.good = good && !gaps;
    out.replaceChildren(v, ...(r.why ? [el("p", whyText(f.name, r.why))] : []), ...r.stages.map((s) => {
      const d = el("div", null, "stage"), i = el("span");
      i.innerHTML = s.ok === null ? MARK.off : s.ok && !s.gaps ? MARK.ok : MARK.bad;
      d.append(i, el("span", s.name), el("span", s.ok === null ? "not reached" : !s.ok ? "crashed" : s.gaps ? `${s.gaps} late blocks` : s.peak > 0.0005 ? `peak ${Math.round(20 * Math.log10(s.peak))} dB` : "silent", "dim"));
      return d;
    }));
  }
}
function checkIdle() { $("checkbar").hidden = true; $("checkgo").textContent = "Check this firmware"; }

// ------------------------------------------------------------ labels, the big screen, the layout
const NAMES = Object.fromEntries([...ENC.map((n, i) => [i, n]), ...CONTROL.map((n, i) => [100 + i, n])]);
const TYPED = { 100: "Z", 101: "X", 112: "Space", 113: "R", 0: "← →", 6: "↑ ↓", 1: "[ ]", 2: "F1 F2", 3: "F3 F4", 4: "F5 F6", 5: "F7 F8" };
for (let i = 2; i < 12; i++) TYPED[100 + i] = String((i - 1) % 10);
[...PIANO].forEach((k, i) => { TYPED[121 + i] = k.toUpperCase(); });
let labelsOn = false;
function renderLabels() {
  const box = $("labels");
  box.hidden = !labelsOn;
  if (!labelsOn) return;
  const words = fw?.labels || TYPED;
  if (box.dataset.for !== (fw?.id || "") || !box.children.length) {
    box.dataset.for = fw?.id || "";
    box.replaceChildren(...Object.entries(words).map(([id, text]) => { const i = el("i", text); i.dataset.id = id; i.title = NAMES[id] || ""; return i; }));
  }
  const small = dev.where(100).w < 34;
  for (const i of box.children) {
    const w = dev.where(Number(i.dataset.id));
    i.style.left = `${w.x}px`;
    i.style.top = `${w.y + (Number(i.dataset.id) >= 114 ? w.h * 0.28 : 0)}px`;
    i.style.fontSize = small ? "9px" : "";
    i.style.transform = dev.sideways ? "translate(-50%,-50%) rotate(90deg)" : "";
  }
}
let lensOn = false;
const lensCtx = $("lens").getContext("2d");
const lens = () => { if (lensOn) lensCtx.drawImage(dev.lcdCanvas, 0, 0); };
function layout() {
  if (!dev) return;
  const W = innerWidth, H = innerHeight, wide = W >= 900, tall = H > W * 1.25;
  const sheet = open && !wide ? $("panel").offsetHeight : 0;
  // an upright phone has room above the instrument: its screen, large
  lensOn = tall && !dev.sideways && !sheet;
  $("lens").hidden = !lensOn;
  const top = 84, size = Math.min(W - 64, H - top - 100 - W * 0.66 - 24, 340);
  if (lensOn) Object.assign($("lens").style, { width: `${size}px`, height: `${size}px`, left: `${(W - size) / 2}px`, top: `${top}px` });
  setTimeout(() => {                        // the switch sits on the screen it lights
    const at = lensOn ? { x: W / 2, y: top + size / 2 } : dev.where(8);
    $("on").style.left = `${at.x}px`;
    $("on").style.top = `${at.y}px`;
  });
  dev.pad({ top: lensOn ? top + size + 8 : 76, bottom: sheet || 78, left: 8, right: open && wide ? 428 : 8 });
  lens();
}
addEventListener("resize", layout);

// ------------------------------------------------------------ the page's own buttons
$("on").onclick = powerOn;
$("now").onclick = () => panel("fw");
$("close").onclick = () => panel(open);
$("checkgo").onclick = check;
$("open").onclick = () => $("file").click();
$("file").onchange = (e) => { openFile(e.target.files[0]); e.target.value = ""; };
$("find").oninput = () => { many = 60; renderList(); };
$("more").onclick = () => { many += 120; renderList(); };
for (const b of document.querySelectorAll("[data-panel]")) b.onclick = () => panel(b.dataset.panel);
for (const b of document.querySelectorAll("[data-view]")) b.onclick = () => dev.view(b.dataset.view);
$("sideways").onclick = () => { dev.view("sideways"); $("sideways").setAttribute("aria-pressed", dev.sideways); $("labels").replaceChildren(); layout(); renderLabels(); };
$("labelsbtn").onclick = () => { labelsOn = !labelsOn; $("labelsbtn").setAttribute("aria-pressed", labelsOn); renderLabels(); };
$("reboot").onclick = () => (powered ? boot() : powerOn());
let sure = 0;
$("wipe").onclick = () => {
  if (Date.now() - sure > 4000) { sure = Date.now(); $("wipe").textContent = "Erase my saves?"; setTimeout(() => { $("wipe").textContent = "Factory flash"; }, 4000); return; }
  sure = 0;
  $("wipe").textContent = "Factory flash";
  boot({ reset: true });
};
$("restore").onclick = () => $("rfile").click();
$("rfile").onchange = async (e) => {
  const file = e.target.files[0];
  e.target.value = "";
  if (!file) return;
  try {
    const r = await importSave(await file.text(), async (hash) => { for (const f of [fw, ...mine, ...list.filter((x) => x.file)]) { const b = await bytesOf(f); if (await packageHash(b) === hash) return b; } return null; });
    if (!session || r.hash !== session.record.hash) return say(`That backup belongs to ${r.name}. Run that firmware first, then restore it.`);
    await boot({ record: r });
    say("Backup restored");
  } catch (err) { say(`That backup can't be used: ${err.message}`); }
};
$("backup").onclick = async () => {
  if (!session) return say("Switch the FM-1 on first.");
  await snapshot(false);
  try { await downloads.save({ filename: `${session.f.name}-flash.json`, data: exportSave({ ...session.record, sectors: session.sectors, byo: true }) }); } catch { /* declined */ }
};
let downloads = null;
self.claude?.use?.("downloads").then((d) => { downloads = d; $("backup").hidden = !d; renderList(); });
$("mhz").append(...CLOCKS.map((c) => new Option(`${c} MHz`, c)));
$("mhz").value = kept("mhz") || 120;
$("mhz").onchange = (e) => { kept("mhz", e.target.value); boot(); };
$("flash").value = kept("flash") || "old";
$("flash").onchange = (e) => { kept("flash", e.target.value); boot(); };
$("latency").value = kept("latency") || "interactive";
$("latency").onchange = async (e) => {
  kept("latency", e.target.value);
  if (!powered) return;
  if (session) await snapshot(true);
  engine.terminate();
  await ctx.close();
  session = null; node = engine = null; powered = false;
  powerOn();
};
$("vol").value = kept("vol") ?? 0.8;
$("vol").oninput = (e) => { kept("vol", e.target.value); if (gain) gain.gain.setTargetAtTime(Number(e.target.value), ctx.currentTime, 0.02); };
let drags = 0;
addEventListener("dragenter", (e) => { e.preventDefault(); drags++; $("drop").hidden = false; });
addEventListener("dragleave", () => { if (--drags <= 0) { drags = 0; $("drop").hidden = true; } });
addEventListener("dragover", (e) => e.preventDefault());
addEventListener("drop", (e) => { e.preventDefault(); drags = 0; $("drop").hidden = true; openFile(e.dataTransfer.files[0]); });
$("keys").replaceChildren(...[
  ["Press", "Touch or click a key or button. Several fingers at once work."],
  ["Turn a knob", "Drag it up or right for more, down or left for less, or scroll over it."],
  ["Hold a button", "Right-click it, or Shift-click, and it stays down until you click it again. Esc lets everything go."],
  ["Move the view", "Drag the empty space to tilt, pinch or scroll to zoom. Double-tap the empty space to reset."],
  ["On a phone", "Choose Sideways, then turn the phone, for bigger keys."],
  ["Keyboard", "A to ' are the keys from C4. Z and X are OCT− and OCT+. 1 to 0 are FX to SEQ. Space is PLAY and R is REC. Arrows turn SELECT and PRESETS, [ ] ALGORITHM, F1 to F8 the four knobs."],
].map(([a, b]) => { const r = el("tr"); r.append(el("td", a), el("td", b)); return r; }));

// ------------------------------------------------------------ start
async function load_(url, name) {
  const r = await fetch(url);
  if (!r.ok) throw new Error(`${name} did not load (${r.status})`);
  const parts = [], reader = r.body.getReader();
  let n = 0;
  for (;;) {
    const { done, value } = await reader.read();
    if (done) break;
    parts.push(value);
    n += value.length;
    $("fby").textContent = `Loading the emulator, ${(n / 1048576).toFixed(1)} MB`;
  }
  return new Blob(parts).arrayBuffer();
}
try {
  const [w, l, d] = await Promise.all([load_("fm1_web.wasm", "The emulator"), fetch("firmwares.json").then((r) => r.json()),
    device3d($("c"), { key, turn, pot: setPot, grab() {}, view: () => { if (labelsOn && dev) renderLabels(); } })]);
  wasm = w; list = l; dev = d;
  $("find").placeholder = `Search ${list.length} open firmwares`;
  try {
    mine = (await store.list()).filter((s) => s.byo).map((s) => ({ own: true, name: s.name, hash: s.hash, about: "", by: "" }));
  } catch { /* no storage here */ }
  const was = kept("fw");
  pick([...mine, ...list].find((f) => (f.id || f.hash) === was && (f.file || f.own)) || list.find((f) => f.first) || list.find((f) => f.id === "clipper"), false);
  layout();
  $("on").disabled = false;
  $("on").textContent = "Switch on";
  (function draw() { requestAnimationFrame(draw); dev.draw(down, leds, clicks, pot); })();
} catch (e) {
  $("fby").textContent = "Could not load";
  $("on").hidden = true;
  say(/WebGL/i.test(e.message) ? "This browser can't draw 3D (WebGL is off), so the FM-1 can't be shown." : e.message, 0);
}
self.bench = { state: () => ({ buffer, ctx, gain, session, last, fw, powered, load, down }), dev };      // for tests

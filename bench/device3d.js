// The FM-1 in 3D. The model (fm1.glb, in fm1-model.json) and the way its parts map to the matrix ids come from fm1-emu
// (MIT, (c) 2026 Joakim Eriksson); the camera, the sideways view, the labels and the input are this page's.
import * as THREE from "three";
import { GLTFLoader } from "./lib/GLTFLoader.js";
import { RoomEnvironment } from "./lib/RoomEnvironment.js";

// Control numbers: 0..6 an encoder (the chip's numbering), 7 the MASTER pot, 100 + matrix id a button or key.
export const ENCODERS = ["select", "algorithm", "knob1", "knob2", "knob3", "knob4", "presets"];
export const BUTTONS = ["oct_down", "oct_up", "fx", "sel", "env", "lfo", "edit", "glo", "home", "save", "arp", "seq", "play_stop", "rec"];
const WHITES = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26];
const BLACKS = [1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25];
const AMBER = new THREE.Color(0xf2a33a), GREEN = new THREE.Color(0x62d36e);
const clamp = (v, a, b) => Math.min(b, Math.max(a, v));

export async function device3d(canvas, on) {
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: true });
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.0;
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;
  renderer.shadowMap.autoUpdate = false;    // drawn again only when a part has moved, not each time the screen changes
  renderer.shadowMap.needsUpdate = true;
  const file = await (await fetch("fm1-model.json")).json();         // fm1.glb, as base64
  const root = (await new GLTFLoader().parseAsync(Uint8Array.from(atob(file.base64), (c) => c.charCodeAt(0)).buffer, "")).scene;
  const scene = new THREE.Scene();
  scene.add(root);

  const pmrem = new THREE.PMREMGenerator(renderer);
  scene.environment = pmrem.fromScene(new RoomEnvironment(), 0.04).texture;
  scene.environmentIntensity = 0.55;
  pmrem.dispose();
  root.traverse((o) => { if (o.isMesh) { o.castShadow = o.name !== "lcd"; o.receiveShadow = true; } });
  const light = (hex, power, x, y, z) => { const l = new THREE.DirectionalLight(hex, power); l.position.set(x, y, z); scene.add(l); return l; };
  const sun = light(0xfff0dd, 2.6, -0.2, 0.26, 0.4);
  sun.castShadow = true;
  Object.assign(sun.shadow.camera, { left: -0.26, right: 0.26, top: 0.26, bottom: -0.26, near: 0.01, far: 1.2 });
  sun.shadow.mapSize.set(2048, 2048);
  sun.shadow.bias = -0.00015;
  sun.shadow.normalBias = 0.00015;
  sun.shadow.radius = 5;
  light(0xd4f5ee, 0.8, 0.25, -0.05, 0.3);
  light(0xffffff, 1.2, 0.1, 0.32, 0.08);

  const box = new THREE.Box3().setFromObject(root);
  const size = box.getSize(new THREE.Vector3()), mid = box.getCenter(new THREE.Vector3());
  // the desk it lies on: only its shadow shows, over the page's own colour
  const desk = new THREE.Mesh(new THREE.PlaneGeometry(3, 3), new THREE.ShadowMaterial({ color: 0x0b3a34, opacity: 0.42 }));
  desk.position.set(mid.x, mid.y, box.min.z - 0.0005);
  desk.receiveShadow = true;
  scene.add(desk);

  // ---- the parts
  const parts = new Map(), byId = new Map();
  const grabs = [];
  const own = (o) => (o.material = o.material.clone());
  const part = (name, id) => {
    const node = root.getObjectByName(name);
    if (!node) throw new Error(`the 3D model has no ${name}`);
    const b = new THREE.Box3().setFromObject(node);
    const p = { node, rest: node.position.z, rot: node.rotation.z, at: b.getCenter(new THREE.Vector3()).setZ(b.max.z), w: b.max.x - b.min.x, h: b.max.y - b.min.y };
    parts.set(node, id);
    byId.set(id, p);
    return p;
  };
  const knob = (name, id) => {
    const p = part(name, id);
    // a wider, unseen ring to take hold of, for fingers
    const g = new THREE.Mesh(new THREE.CylinderGeometry(p.w * 0.72, p.w * 0.72, 0.012, 16), new THREE.MeshBasicMaterial({ visible: false }));
    g.rotation.x = Math.PI / 2;
    g.position.copy(p.at).setZ(p.at.z - 0.004);
    scene.add(g);
    parts.set(g, id);
    grabs.push(g);
  };
  ENCODERS.forEach((n, i) => knob(`knob_${n}`, i));
  knob("knob_master", 7);
  BUTTONS.forEach((n, id) => {
    const p = part(`button_${n}`, 100 + id);
    p.mat = own(root.getObjectByName(`button_${n}_top`) || p.node);
    p.mat.emissive = id === 12 ? GREEN : AMBER;
    p.mat.emissiveIntensity = 0;
  });
  const key = (name, id) => {
    const p = part(name, 100 + id);
    p.led = own(root.getObjectByName(`${name}_led`));
    p.ledOff = p.led.color.clone();
    p.led.emissive = AMBER;
    p.led.emissiveIntensity = 0;
  };
  WHITES.forEach((n, i) => key(`key_lower_${String(i).padStart(2, "0")}`, 14 + n));
  BLACKS.forEach((n, i) => key(`key_upper_${String(i).padStart(2, "0")}`, 14 + n));

  part("lcd", 8);
  parts.delete(root.getObjectByName("lcd"));     // (known for where it is; not a control)

  // ---- the screen, pixel for pixel
  const lcdCanvas = document.createElement("canvas");
  lcdCanvas.width = lcdCanvas.height = 240;
  const lcdCtx = lcdCanvas.getContext("2d", { willReadFrequently: true });
  lcdCtx.fillStyle = "#050607";
  lcdCtx.fillRect(0, 0, 240, 240);
  const lcdImg = lcdCtx.createImageData(240, 240), lcdPx = new Uint32Array(lcdImg.data.buffer);
  const lcdTex = new THREE.CanvasTexture(lcdCanvas);
  Object.assign(lcdTex, { flipY: false, magFilter: THREE.LinearFilter, minFilter: THREE.LinearMipmapLinearFilter, generateMipmaps: true, colorSpace: THREE.SRGBColorSpace, anisotropy: 8 });
  root.getObjectByName("lcd").material = new THREE.MeshBasicMaterial({ map: lcdTex, toneMapped: false });
  const rgba = Uint32Array.from({ length: 65536 }, (_, p) => {
    const r = Math.round((p >> 11) * 255 / 31), g = Math.round(((p >> 5) & 63) * 255 / 63), b = Math.round((p & 31) * 255 / 31);
    return (0xff000000 | (b << 16) | (g << 8) | r) >>> 0;
  });

  // ---- the camera
  const camera = new THREE.PerspectiveCamera(26, 1, 0.005, 6);
  const fov = THREE.MathUtils.degToRad(camera.fov);
  const HOME = { tilt: 0.42, turn: 0, zoom: 1, x: mid.x, y: mid.y };
  let cam = { ...HOME }, sideways = false, dirty = true, pad = { top: 0, right: 0, bottom: 0, left: 0 };
  function fitDist() {
    // the free part of the canvas (the page's bars and panel cover the rest)
    const w = Math.max(80, canvas.clientWidth - pad.left - pad.right), h = Math.max(80, canvas.clientHeight - pad.top - pad.bottom);
    // (tilted, it is less tall; the near edge comes closer, so wider)
    const tall = size.y * Math.cos(HOME.tilt) + size.z * Math.sin(HOME.tilt);
    const [sx, sy] = sideways ? [size.y, size.x] : [size.x * 1.03, tall];
    const per = 2 * Math.tan(fov / 2) / canvas.clientHeight;      // world units a pixel, at distance 1
    return Math.max(sx * 1.07 / (w * per), sy * 1.07 / (h * per)) + size.z;
  }
  function place() {
    cam.tilt = clamp(cam.tilt, -0.15, 1.35);
    cam.turn = clamp(cam.turn, -1.2, 1.2);
    cam.zoom = clamp(cam.zoom, 0.22, 1.6);
    cam.x = clamp(cam.x, box.min.x, box.max.x);
    cam.y = clamp(cam.y, box.min.y, box.max.y);
    const d = fitDist() * cam.zoom, c = Math.cos(cam.tilt);
    camera.position.set(cam.x + d * Math.sin(cam.turn) * c, cam.y - d * Math.sin(cam.tilt), d * Math.cos(cam.turn) * c);
    camera.up.set(0, 1, 0);
    camera.lookAt(cam.x, cam.y, 0);
    if (sideways) camera.rotateZ(Math.PI / 2);
    // centre on the free part
    const W = canvas.clientWidth, H = canvas.clientHeight;
    camera.setViewOffset(W, H, (pad.right - pad.left) / 2, (pad.bottom - pad.top) / 2, W, H);
    camera.updateMatrixWorld();
    dirty = true;
    on.view?.();
  }
  let moving = 0;
  function glide(to) {
    cancelAnimationFrame(moving);
    const from = { ...cam }, t0 = performance.now(), ms = matchMedia("(prefers-reduced-motion: reduce)").matches ? 1 : 420;
    const step = (t) => {
      const k = clamp((t - t0) / ms, 0, 1), e = 1 - (1 - k) ** 3;
      for (const n in to) cam[n] = from[n] + (to[n] - from[n]) * e;
      place();
      if (k < 1) moving = requestAnimationFrame(step);
    };
    moving = requestAnimationFrame(step);
  }

  // ---- what is under a point
  const ray = new THREE.Raycaster();
  const aim = (cx, cy) => {
    const r = canvas.getBoundingClientRect();
    ray.setFromCamera(new THREE.Vector2(((cx - r.left) / r.width) * 2 - 1, -((cy - r.top) / r.height) * 2 + 1), camera);
  };
  function hit(cx, cy) {
    aim(cx, cy);
    for (const h of ray.intersectObjects([root, ...grabs], true)) {
      for (let o = h.object; o; o = o.parent) if (parts.has(o)) return parts.get(o);
      if (/^enclosure|^lcd/.test(h.object.name)) return -1;
    }
    return -1;
  }
  const face = new THREE.Plane(new THREE.Vector3(0, 0, 1), 0);
  const onFace = (cx, cy) => { aim(cx, cy); return ray.ray.intersectPlane(face, new THREE.Vector3()); };
  function zoomAt(cx, cy, factor) {
    const p = onFace(cx, cy), z0 = cam.zoom;
    cam.zoom = clamp(cam.zoom * factor, 0.22, 1.6);
    const f = 1 - cam.zoom / z0;
    if (p) { cam.x += (p.x - cam.x) * f; cam.y += (p.y - cam.y) * f; }
    place();
  }
  // a movement on the glass, as the synth's own right / up (the sideways view is turned a quarter)
  const local = (dx, dy) => (sideways ? [dy, -dx] : [dx, dy]);

  // ---- the pointer: keys and buttons, knobs, and the empty space, which moves the view
  const held = new Map();
  const STEP = 13;                        // pixels of drag per encoder click
  canvas.addEventListener("pointerdown", (e) => {
    if (e.button > 2) return;
    e.preventDefault();
    canvas.focus({ preventScroll: true });
    canvas.setPointerCapture(e.pointerId);
    const id = held.size && [...held.values()].some((h) => h.id < 0) ? -1 : hit(e.clientX, e.clientY);
    const h = { id, x: e.clientX, y: e.clientY, rest: 0, right: e.button === 2 || e.shiftKey };
    held.set(e.pointerId, h);
    cancelAnimationFrame(moving);
    if (id >= 100) on.key(id - 100, true, h.right);
    else if (id >= 0) on.grab(id, true);
  });
  canvas.addEventListener("pointermove", (e) => {
    const h = held.get(e.pointerId);
    if (!h) { if (e.pointerType === "mouse") canvas.style.cursor = hit(e.clientX, e.clientY) >= 0 ? "pointer" : "grab"; return; }
    const dx = e.clientX - h.x, dy = e.clientY - h.y;
    if (h.id >= 114) {                    // sliding along the keys plays them
      const id = hit(e.clientX, e.clientY);
      if (id >= 114 && id !== h.id) { on.key(h.id - 100, false); on.key(id - 100, true); h.id = id; }
      return;
    }
    if (h.id >= 100) return;
    const [lx, ly] = local(dx, dy);
    if (h.id >= 0) {
      h.rest += lx - ly;                  // right or up: clockwise
      if (h.id === 7) { on.pot(h.rest * 4); h.rest = 0; }
      else { const n = Math.trunc(h.rest / STEP); if (n) { h.rest -= n * STEP; on.turn(h.id, n); } }
    } else {
      const others = [...held.entries()].filter(([k, o]) => k !== e.pointerId && o.id < 0);
      if (others.length) {                // two fingers: pinch, and move
        const o = others[0][1];
        const was = Math.hypot(h.x - o.x, h.y - o.y), is = Math.hypot(e.clientX - o.x, e.clientY - o.y);
        if (was > 8 && is > 8) zoomAt((e.clientX + o.x) / 2, (e.clientY + o.y) / 2, was / is);
        pan(lx / 2, ly / 2);
      } else if (h.right) pan(lx, ly);
      else { cam.turn -= lx * 0.005; cam.tilt += -ly * 0.005; place(); }
    }
    h.x = e.clientX; h.y = e.clientY;
  });
  function pan(lx, ly) {
    const span = fitDist() * cam.zoom * Math.tan(fov / 2) * 2 / canvas.clientHeight;
    cam.x -= lx * span; cam.y += ly * span;
    place();
  }
  const up = (e) => {
    const h = held.get(e.pointerId);
    if (!h) return;
    held.delete(e.pointerId);
    if (h.id >= 100) on.key(h.id - 100, false, h.right);
    else if (h.id >= 0) on.grab(h.id, false);
  };
  canvas.addEventListener("pointerup", up);
  canvas.addEventListener("pointercancel", up);
  canvas.addEventListener("contextmenu", (e) => e.preventDefault());
  let wheel = 0;
  canvas.addEventListener("wheel", (e) => {
    e.preventDefault();
    const id = hit(e.clientX, e.clientY);
    if (id >= 0 && id <= 7) {
      wheel -= e.deltaMode ? e.deltaY * 33 : e.deltaY;
      if (id === 7) { on.pot(wheel * 0.5); wheel = 0; return; }
      const n = Math.trunc(wheel / 50);
      if (n) { wheel -= n * 50; on.turn(id, clamp(n, -4, 4)); }
    } else zoomAt(e.clientX, e.clientY, Math.exp(clamp(e.deltaY, -120, 120) * 0.0015));
  }, { passive: false });
  canvas.addEventListener("dblclick", (e) => { if (hit(e.clientX, e.clientY) < 0) glide(HOME); });

  // ---- drawing
  // How sharp and how often: eased when this device can't keep up, so the picture never costs the sound its time
  let sharp = 2, gap = 16, at = 0, drawn = 0, judged = 0;
  function resize() {
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (!w || !h) return;
    renderer.setPixelRatio(Math.min(sharp, devicePixelRatio || 1));
    renderer.setSize(w, h, false);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    place();
  }
  const sized = new ResizeObserver(resize);
  sized.observe(canvas);
  resize();
  const shown = new Map();
  const changed = (k, v) => shown.get(k) !== v && (shown.set(k, v), true);
  const v3 = new THREE.Vector3();
  return {
    lcdCanvas,
    lcd(px) {
      for (let i = 0; i < 57600; i++) lcdPx[i] = rgba[px[i]];
      lcdCtx.putImageData(lcdImg, 0, 0);
      lcdTex.needsUpdate = true;
      dirty = true;
    },
    dark() { lcdCtx.fillStyle = "#050607"; lcdCtx.fillRect(0, 0, 240, 240); lcdTex.needsUpdate = true; dirty = true; },
    draw(down, leds, clicks, pot) {
      for (const [id, p] of byId) {
        if (id === 8) continue;
        if (id <= 7) {
          const a = id === 7 ? (-135 + 270 * pot / 1023) * Math.PI / 180 : clicks[id] * 18 * Math.PI / 180;
          if (changed(id, a)) { p.node.rotation.z = p.rot - a; dirty = renderer.shadowMap.needsUpdate = true; }
          continue;
        }
        const m = id - 100, led = clamp((leds?.[m] || 0), 0, 1);
        if (!changed(id, (down[m] ? 2 : 0) + led)) continue;
        if (changed("at" + id, !!down[m])) renderer.shadowMap.needsUpdate = true;
        p.node.position.z = p.rest - (down[m] ? (p.led ? 0.0007 : 0.001) : 0);
        const glow = Math.sqrt(led);
        if (p.led) { p.led.color.copy(p.ledOff).lerp(AMBER, glow); p.led.emissiveIntensity = glow * 2.2; }
        else p.mat.emissiveIntensity = glow * 1.1;
        dirty = true;
      }
      const t = performance.now(), d = t - at;
      at = t;
      if (d < 250) gap += (d - gap) * 0.05;   // (a longer gap: the page was away)
      if (gap > 24 && t - judged > 1500 && t > 3000 && sharp > 0.75) { judged = t; gap = 16; sharp = sharp > 1.5 ? 1.5 : sharp > 1 ? 1 : 0.75; resize(); }
      if (dirty && t - drawn > (sharp < 1.5 ? 30 : 12)) { drawn = t; renderer.render(scene, camera); dirty = false; }
    },
    // where a control is on the page (its middle, and its size in pixels)
    where(id) {
      const p = byId.get(id);
      if (!p) return null;
      v3.copy(p.at).project(camera);
      const W = canvas.clientWidth, H = canvas.clientHeight;
      const per = H / (2 * Math.tan(fov / 2) * fitDist() * cam.zoom);
      const [w, h] = sideways ? [p.h, p.w] : [p.w, p.h];
      return { x: (v3.x + 1) / 2 * W, y: (1 - v3.y) / 2 * H, w: w * per, h: h * per };
    },
    pad(p) { pad = { ...pad, ...p }; place(); },
    get sideways() { return sideways; },
    view(name) {
      if (name === "sideways") { sideways = !sideways; cam = { ...HOME, tilt: sideways ? 0.12 : HOME.tilt }; place(); }
      else if (name === "keys") glide({ tilt: 0.3, turn: 0, zoom: sideways ? 0.75 : 0.62, x: mid.x, y: box.min.y + size.y * 0.24 });
      else if (name === "screen") glide({ tilt: 0.1, turn: 0, zoom: 0.55, x: mid.x + size.x * 0.12, y: box.min.y + size.y * 0.68 });
      else glide({ ...HOME, tilt: sideways ? 0.12 : HOME.tilt });
    },
  };
}

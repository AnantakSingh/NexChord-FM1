// Makes firmwares.json (the page's list) and fw/ from the FM-1 Firmware Hub's catalogue and the packages
// downloaded from it (as base64 in JSON: the page's host serves no raw binaries but WebAssembly): node catalog.mjs HUB_CATALOG FM1EMU_FIRMWARES WANT_IDS PACKAGES_DIR
import { readFileSync, writeFileSync } from "node:fs";
const [hubF, emuF, wantF, dir] = process.argv.slice(2);
const hub = JSON.parse(readFileSync(hubF)).firmwares, emu = JSON.parse(readFileSync(emuF)).firmwares;
const want = new Set(JSON.parse(readFileSync(wantF))), byHub = new Map(emu.map((f) => [f.hub || f.id, f]));
const open = /^(A?GPL|LGPL|MPL|MIT|Apache|CC0|BSD|ISC|Unlicense)/;
const list = hub.filter((f) => f.pkg && open.test(f.lic || "")).sort((a, b) => (b.stars || 0) - (a.stars || 0)).map((f) => {
  const file = f.pkg.split("/").pop(), e = byHub.get(f.id), o = { id: f.id, name: f.name, by: f.author, about: f.what, licence: f.lic,
    version: file.slice(f.id.length + 1).replace(/\.fwsc$/, ""), kind: f.kind || "", repo: f.repo ? `https://github.com/${f.repo}` : f.site || "",
    get: "https://thefirmwarehub.com/" + f.pkg };
  if (e?.minMhz) o.minMhz = e.minMhz;
  if (want.has(f.id)) { o.file = `fw/${f.id}.json`; writeFileSync(o.file, JSON.stringify({ package: file, base64: readFileSync(`${dir}/${file}`).toString("base64") })); }
  return o;
});
writeFileSync("firmwares.json", "[\n" + list.map((f) => JSON.stringify(f)).join(",\n") + "\n]\n");
console.log(list.length, "firmwares,", list.filter((f) => f.file).length, "built in");

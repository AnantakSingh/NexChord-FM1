// Puts NexChord FM1 first in firmwares.json: node nexchord.mjs ../dist/NexChord-FM1-1.0.fwsc 1.0
import { readFileSync, writeFileSync } from "node:fs";
const [pkg, version] = process.argv.slice(2), W = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26], K = [1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25];
const labels = { 0: "Style", 1: "Voicing", 2: "Dial 1", 3: "Dial 2", 4: "Dial 3", 5: "Dial 4", 6: "Sound", 7: "Vol",
  100: "Oct −", 101: "Oct +", 102: "FX", 103: "New", 104: "Shape", 105: "Move", 106: "Parts", 107: "Key", 108: "Home", 109: "Songs", 110: "Hands", 111: "Steps", 112: "Play", 113: "Rec" };
const chords = ["1", "2", "3", "4", "5", "6", "7"], blacks = ["flip", "7", "maj7", "9", "sus", "kick", "snare", "hat", "open", "clap", "tom"];
W.forEach((k, i) => { labels[114 + k] = i < 7 ? chords[i] : i === 7 ? "low" : i === 15 ? "high" : "♪"; });
K.forEach((k, i) => { labels[114 + k] = blacks[i]; });
const guide = [
  ["SEL", "Press it: a whole new song, playing. Turn SELECT first to choose from 30 styles. Hold it and press a white key to roll only the sounds, chords, groove, beat, melody or space. Hold it with OCT − to undo."],
  ["White keys 1 to 7", "The seven chords of the key. No wrong ones."],
  ["Black keys above them", "Hold one to colour the chord: minor/major, 7, maj7, 9, sus4. Two together give dim, aug, 6 and add9."],
  ["White keys 8 to 16", "Strings tuned to the chord that is sounding, so any of them fits."],
  ["Black keys above those", "Kick, snare, hat, open hat, clap, tom."],
  ["ALGORITHM, PRESETS", "ALGORITHM moves the chord up and down through its voicings. PRESETS changes the sound of the part chosen with EDIT."],
  ["Four knobs", "Always the four dials at the bottom of the screen."],
  ["FX", "Tap for the effects page. Hold it and the white keys play stutters, sinks, rises, crush, echo, wash and tape stop."],
  ["ENV, LFO, EDIT", "The sound's shape, its movement, and which part (chords, bass, lead, layer, drums) you are changing."],
  ["ARP", "How the chords are played: block, strums, harp, arpeggio or 115 written phrases, and what the bass does."],
  ["SEQ", "Tap through the beat (the 16 white keys are its 16 steps), the chords and the melody. Hold it for verse, chorus, break, intro, whole song, copy and mutes."],
  ["REC", "Starts four clicks, then loops while you add chords, strings and drums. Hold it to clear one of them."],
  ["SAVE", "Tap, then a white key loads one of 16 songs. Hold SAVE and press a white key to store one."],
  ["GLO", "Key, scale and tempo. Again for MIDI, touch, click and spread."],
];
const f = { id: "nexchord-fm1", name: "NexChord FM1", by: "NexChord", about: "The chord app as FM-1 firmware: seven keys play the chords of your key, the rest are strings and drums, and SEL writes a new song.", licence: "MIT, on fm1-base (MPL-2.0)",
  version, kind: "chords", repo: "https://github.com/AnantakSingh/NexChord", first: true, minMhz: 200, file: "fw/nexchord-fm1.json", hint: "Press SEL for a new song. Labels shows what every key does.", labels, guide };
writeFileSync(f.file, JSON.stringify({ package: `nexchord-fm1-${version}.fwsc`, base64: readFileSync(pkg).toString("base64") }));
const list = JSON.parse(readFileSync("firmwares.json")).filter((x) => x.id !== f.id);
writeFileSync("firmwares.json", "[\n" + [f, ...list].map((x) => JSON.stringify(x)).join(",\n") + "\n]\n");
console.log(list.length + 1, "firmwares");

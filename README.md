# NexChord FM1

The NexChord chord synth as firmware for the M-VAVE FM-1, and a 3D FM-1 in the browser that runs it (and any other `.fwsc` firmware) before anything touches the real one.

| | |
| --- | --- |
| `dist/NexChord-FM1-1.2.1.fwsc` | the firmware (`1.2` and `1.1`, beside it, are the versions before) |
| `dist/NexChord-FM1-installer.html` | the installer: one page, open it in Chrome or Edge on a computer |
| `NOTES.md` | for developers: MIDI, where things are, pitfalls |
| `firmware/` | the source, in C, on [fm1-base](https://github.com/tidelands/fm1-base) |
| `ui-lab/` | five playable designs for the next look of the screen (mock-ups, not firmware) |
| `bench/` | the 3D test bench, on [fm1-emu](https://github.com/joakimeriksson/fm1-emu) |

![The home screen](firmware/img/home.png)

## The panel

White keys are numbered from the left, 1 to 16.

| Control | Does |
| --- | --- |
| White 1 to 7 | The seven chords of the key |
| Black keys above them | Held, they colour the chord: minor/major, 7, maj7, 9, sus4. Pairs: first two dim, first and third aug, second and third 6, last two add9 |
| White 8 to 16 | Strings tuned to the chord that is sounding |
| Black keys above those | Kick, snare, hat, open hat, clap, tom |
| **SEL** | A whole new song, playing. Held, with a white key: 1 sounds, 2 chords, 3 groove, 4 beat, 5 melody, 6 space, 7 a small twist, 8 an empty song. Held with OCT − / OCT +: undo, redo |
| SELECT | The style SEL rolls (12 of them); on list pages it moves the cursor |
| ALGORITHM | Voicing: the chord moves up or down through its inversions |
| PRESETS | The sound of the part chosen with EDIT (118 sounds, 6 kits) |
| Four knobs | The four dials at the bottom of the screen |
| OCT − / OCT + | Octave |
| HOME | Filter, motion, space, pump |
| ENV, LFO | The part's shape; its movement, width, space and grit |
| EDIT | Chooses the part: chords, bass, lead, layer, drums. Knobs are levels |
| FX | Tap: echo, reverb, drive, crush, then echo time, repeats, size, shimmer. Held: white 1 to 10 are stutters, sink, rise, crush, echo, wash, tape stop |
| ARP | How chords are played (block, strums, harp, arpeggio, 115 phrases) and the bass. Again: octaves, length, strum, human |
| SEQ | Tap through the beat (16 white keys = 16 steps, black keys pick the drum), the chords and the melody. Held: 1 to 4 verse, chorus, break, intro; 5 the whole song; 6 copy, 7 paste, 8 empty; the first five black keys mute parts |
| PLAY | Start, stop |
| REC | Four clicks, then what you play goes into the loop. Held, with 1 to 4: clear chords, melody, beat, all |
| SAVE | Tap, then a white key loads one of 16 songs. Held, a white key stores one |
| GLO | Key, scale, tempo, what the strings follow. Again: MIDI out, touch, click, spread |

What you are working on is kept by itself about three seconds after the band stops. MIDI out over USB: chords on channel 1, bass 2, lead 3, drums 10. Notes in play the lead.

## 1.2.1

A new identity number, FM-1_35010201, because 1.2's was inside the range of another firmware on The Firmware Hub. Nothing else changes, and songs stay.

## 1.2

A battery indicator at the right of the top bar, on every page: three bars, orange at one, red and empty when it is nearly flat, with "Battery low" shown once. A bolt means a computer is connected over USB. The FM-1 can't tell its firmware that it is charging, so on a plain charger the bars stay. The second GLO page shows the volts. Songs from 1.1 and 1.0 still open.

## 1.1

A lighter build, and more of a chord machine. The voices take less than half the processor time they did; on the emulator's strict timing at 240 MHz, no style drops a block with six keys held. All 118 sounds, the chords, voicings, progressions and playing patterns stay. Gone: 58 of the 70 beats, 9 of the 15 drum kits and 18 of the 30 styles, mostly club and trap ones. Songs saved by 1.0 still open; their beats are kept, with the nearest kit.

## Installing on a real FM-1

**It runs on a real FM-1.** You can still try it in the test bench first. No firmware install is free of risk.

1. **Back up.** NexChord keeps its songs in the same flash memory other firmwares use, so it can overwrite theirs. From Clipper, connect to its [editor](https://isod89.github.io/clipper-fm1/webapp/editor/) and save a backup file to your computer.
2. Connect the FM-1 by USB, open `dist/NexChord-FM1-installer.html` in Chrome or Edge, allow MIDI and press Install. Don't unplug it while it writes. The installer is fm1-base's own: it checks the file, and the FM-1 checks it again.
3. The installer offers [m-bootloader](https://github.com/tidelands/m-bootloader) as an option. With it, holding PLAY while switching on opens a recovery menu even if a firmware doesn't start. It replaces the FM-1's boot loader, so read its page before you choose it.

**Going back to Clipper:** use Clipper's [installer](https://isod89.github.io/clipper-fm1/webapp/installer/), then restore your backup in its editor. The NexChord installer can also put M-VAVE's own firmware back.

**If it doesn't start:** two failed starts bring up fm1-base's safe mode, which still takes an install over USB. If there is no picture at all, see [recovering an FM-1](https://github.com/hugelton/felucca-bsp/tree/main/tools) and [M-VAVE's downloads](https://www.m-vave.com/download).

## Building

```
FM1_BASE=<fm1-base> JIELI_TOOLCHAIN=<toolchain> AC79_SDK=<sdk> firmware/make_release.sh 1.2.1
```

Releases are built and signed on GitHub: push a `v` tag that matches the version on the Settings page (`firmware/ui_screen.c`), and `.github/workflows/release.yml` does the rest.

`firmware/gen/gen_data.mjs` makes the sounds, styles, phrases and progressions from the phone app's own files, and `gen/gen_font.py` the typeface. What they write is in this repository, so building the firmware doesn't need them. To run them, set `NEXCHORD_APP` to the phone app's `app` folder. `firmware/tests/basic.txt` drives every control in fm1-base's host simulator.

| File | |
| --- | --- |
| `app.c`, `ui_input.c`, `ui_screen.c`, `ui_draw.c` | the panel, the pages, the drawing |
| `song.c` | chords, voicings, and the generator behind SEL |
| `dsp/engine.c`, `dsp/voice.h` | sequencer, effects, drums; one synth voice |

The page: serve `bench/` with any web server. The other firmwares' packages (`bench/fw/`) are not in this repository; `bench/catalog.mjs` makes them from the [FM-1 Firmware Hub](https://thefirmwarehub.com)'s files, and `bench/nexchord.mjs` adds this one.

## Licences

NexChord FM1's own code is MIT. The built firmware contains fm1-base and felucca-bsp (MPL-2.0) and small parts of JieLi's SDK. The typeface is Saira (SIL OFL 1.1). The bench: see `bench/LICENSES.md`.

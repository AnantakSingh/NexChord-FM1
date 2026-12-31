# Notes for developers

Tested in an emulator and a simulator. NexChord writes flash 0xBA000 to 0xDFFFF and 0xFC000 to 0xFDFFF, which other firmwares also use for their saves.

The battery display uses fm1-base's `plat_battery()` (0 to 3 bars, 4 when a USB host is connected) and `plat_battery_mv()`. The chip can't see the charger, so don't show "charging".

## MIDI over USB

The device should appear as "NexChord FM-1". Bluetooth is off in this build.

**Out of the FM-1** (GLO, second page, "MIDI out"; on by default)

| Channel | Sends |
| --- | --- |
| 1 | chord notes, as they sound: strums and arpeggios arrive note by note |
| 2 | bass |
| 3 | lead: the melody and the strings |
| 10 | drums: 36 kick, 38 snare, 39 clap, 42 hat, 46 open hat, 45 tom, 37 rim, 70 shaker. The note-off follows at once |

**Into the FM-1**

| Message | Effect |
| --- | --- |
| Note on/off, any channel but 10 | plays the lead sound, polyphonic, with velocity |
| Note on, channel 10 | plays the drum with that number, from the list above |

**Things that will catch you out**

- **Notes sent in are echoed out**: a lead note on any channel comes back on channel 3, a drum on channel 10. A DAW track that passes the FM-1's output back to it makes a feedback loop. Filter it, or turn MIDI out off. (Confirmed in the simulator.)
- Everything else coming in is ignored by the app: control changes, pitch bend, program change, clock, start/stop, and all-notes-off. Send a note-off for every note.
- No clock or transport is sent. Tempo cannot be set or followed over MIDI.
- Chords, song sections, sounds and SEL cannot be triggered over MIDI. Incoming notes are only lead or drums.

## Changing the firmware

- Notes in: `midi_in()` in `firmware/ui_input.c`. Notes out: `eng_note_out()` in `firmware/app.c`. It runs in the audio interrupt, so keep it short.
- To stop the echo, skip `eng_note_out` for notes that came from MIDI. They enter as `C_LEAD` and `C_HIT` in `commands()` in `firmware/dsp/engine.c`, which the panel's strings and pads also use, so they need a mark to tell them apart.
- Commands the engine already takes, useful targets for new MIDI control: `C_CHORD`, `C_PLAY`, `C_STOP`, `C_SECTION`, `C_PUNCH`, `C_BEND`.
- Builds on [fm1-base](https://github.com/tidelands/fm1-base), made with commit `7bc43d485ee4bc3e2735f05beab88d5e897e4940`. Its README covers the JieLi toolchain and SDK files, which run on Linux x86-64, or on macOS in a container.
- Build: `FM1_BASE=... JIELI_TOOLCHAIN=... AC79_SDK=... ./make_release.sh 1.3` in the repository's `firmware`; it writes to `dist`. `data.h` is generated from the phone app (see the README).
- Voice code runs from RAM and may only call RAM code; fm1-base's build checks this.
- Songs are saved as indexes into the lists in `data.h`. Reordering the sounds, kits, styles or phrases breaks saved songs unless you convert them, as `song_from_1_0()` does.
- Test before a device sees it: `tests/basic.txt` in fm1-base's host simulator (`tools/build.py <folder> --host`), then the 3D test bench in `bench` (serve it with any web server). Its "Hardware check" works every control at strict timing.

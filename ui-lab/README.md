# NexChord FM1 screen looks

Five playable designs for the FM-1's 240 x 240 screen: `skyline.js`, `choir.js`, `runner.js`, `transit.js`, `bloom.js`. Serve this folder with any web server and open it. These are mock-ups in JavaScript, not firmware.

- `kit.js` draws with what the firmware has (16-bit colour, bitmap type, flat shapes) and counts how much of the panel changes between two pictures. A full repaint is about 21 ms (240 x 240 x 16 bits at the 44 MHz fm1-base measured).
- `song.js` is the song they all show. `page.js` is the page.
- `make_fonts.py <folder>` turns the typefaces into `fonts.js`. They come from [Google Fonts](https://github.com/google/fonts), all SIL Open Font License 1.1: Big Shoulders, Barlow Semi Condensed, Grandstander, Jersey 10, Jersey 15, Overpass, Yeseva One, Alegreya Sans.

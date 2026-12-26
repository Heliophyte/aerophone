# aerophone in a browser

One page, `dist/index.html`, with everything in it but the lettering. It works from a
web server, inside a sandboxed frame, and by double-clicking the file. The lettering
(Big Shoulders and B612) comes from Google Fonts, so a visitor's browser asks Google for
it. Offline, the page makes do with the fonts at hand.

All sound comes from the C++ in `../src`, compiled to WebAssembly. So do the start
procedures, what the coach says, the facts about the aircraft and the levels.
`bridge.cpp` puts a few C functions in front of them and keeps the rules of
`src/cockpit.cpp`. HTML, CSS and JavaScript draw, listen to the controls and hand
the sound to the browser. The native program needs nothing from this directory.

## Build

With [Emscripten](https://emscripten.org) on the path, from the project directory:

    node web/build.mjs      # writes web/dist/index.html
    node web/test.mjs       # checks it, without a browser

Build again after every change in `src`: the reference levels of all aircraft are
worked out during the build and travel with the page.

## Parts

| | |
|---|---|
| `bridge.cpp` | the cockpit as C functions; `state()` and `describe()` answer in JSON |
| `worker.js` | runs the engines a tenth of a second ahead, more if that proves too little |
| `worklet.js` | plays finished blocks on the audio thread, nothing else |
| `picture.js` | draws the engine from the front and turns it at its real speed |
| `page.js` | controls, dials, browser audio |
| `index.html` `page.css` | words and looks |

Where a page's policy forbids workers or worklets made from its own text, the engines
run on the page's thread, and the sound goes out as short recordings queued end to
end. A device that cannot keep up hears fewer engines, and is told so.

## What to distrust

* Blade counts come from the catalogue. The rest of the drawing is from memory: which way
  an engine turns, the vanes in front of an F-104's or F-16's compressor, the intakes of
  Concorde and the F-16, the flat belly of a 737's cowling, whose blades are black.
* A piston engine here and on the desk is the same engine on another day: the last bit
  of a sine differs between the two, a cylinder fires one sample later, and from there
  on the dice fall differently. Jets agree to the last few bits.
* Idle is brought up by 4 to 6 dB against the native program, for the sake of phones;
  less where idle is loud already, and on the V-1 not at all.
* It needs a browser with WebAssembly SIMD: Chrome 91, Firefox 89, Safari 16.4 or later
  (from memory). In return the engines cost a quarter less, some of them 40 %.
* Tested in Chromium only. Safari and Firefox were written for, not tried.

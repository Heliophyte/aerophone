# aerophone in a browser

One page, `dist/index.html`, with everything in it but the lettering. It works from a
web server, inside a sandboxed frame, and by double-clicking the file. The lettering
(Big Shoulders and B612) comes from Google Fonts, so a visitor's browser asks Google for
it. Offline, the page makes do with the fonts at hand.

All sound comes from the C++ in `../src`, compiled to WebAssembly. So do the start
procedures, what the coach says, the facts about the aircraft and the levels.
`bridge.cpp` puts a few C functions in front of them and keeps the rules of
`src/cockpit.cpp`, with the exceptions below. HTML, CSS and JavaScript draw, listen to the controls and hand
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
| `picture.js` | turns the engine at its real speed, and draws those that have no solid model |
| `render.js` | the engine as a solid thing in daylight, drawn with WebGL 2 |
| `page.js` | controls, dials, browser audio |
| `index.html` `page.css` | words and looks |

Where a page's policy forbids workers or worklets made from its own text, the engines
run on the page's thread, and the sound goes out as short recordings queued end to
end. A device that cannot keep up hears fewer engines, and is told so.

## The solid engine

So far one aircraft has it, the 757. Any other with a ducted fan follows from a set of
figures in `fans`, at the top of `render.js`: the lines of lip and cowling, the size of
the spinner, and for the blades angle, width, bend and thickness from hub to tip. The
number of blades and the way they turn come from the catalogue. Propellers and pistons
need meshes of their own; sky, apron, light and motion can stay as they are.

* The surroundings are computed once into a picture of the sky and the apron, which the
  polished lip mirrors and from which all the soft light comes. Light also goes back and
  forth inside the intake, and each point of a blade knows how much of the sky its
  neighbours leave it.
* All blades are alike, so all the fan can look like happens between one blade and the
  next. That is painted once, in 24 to 64 steps. A running fan is a sum of these
  pictures, weighted as an eye does it over 0.06 s, so there are no ghosts and no wheel
  that seems to turn backwards at some speeds. The spiral is blurred by formula.
* Close to rest the blades are drawn afresh in every frame if the device is quick enough.
* The first picture comes after a fifth of the work. The rest follows in small
  pieces, and nothing at all is drawn while nothing moves.
* Without WebGL 2, after the third loss of the graphics chip, or where frames keep coming
  late, the plain drawing takes over.

## Where it differs from the native cockpit

* **One set of controls for all engines.** Starter and fuel go to every engine that is not
  running yet, at the same moment; once all run, they go to all. The dials and the coach
  speak for the engine that is furthest behind, or for the one in trouble. Every engine
  still goes its own way: too much haste goes wrong in each of them, and one that was
  left out can be fetched with the same two switches. "Engines one at a time", or the key
  `n`, brings back the choice of an engine. A real crew starts one engine after another,
  and so does the crew in that mode; otherwise it starts them all together.
* **A fly-by needs running engines.** With cold ones, `view()` changes nothing and `state()`
  says `asks`. Only `fly()` starts them, and only the visitor's second press calls it.
* **The lever comes back.** A fly-by with the lever near idle raises it. Whoever leaves the
  fly-by finds the lever where it was before.

## What to distrust

* Blade counts come from the catalogue. The rest of the drawing is from memory: which way
  an engine turns, the vanes in front of an F-104's or F-16's compressor, the intakes of
  Concorde and the F-16, the flat belly of a 737's cowling, whose blades are black.
* The shapes of the solid 757 engine are from memory too: they were judged by eye, not
  taken from a drawing. Its speed on real phones is an estimate.
* A piston engine here and on the desk is the same engine on another day: the last bit
  of a sine differs between the two, a cylinder fires one sample later, and from there
  on the dice fall differently. Jets agree to the last few bits.
* Idle is brought up by 4 to 6 dB against the native program, for the sake of phones;
  less where idle is loud already, and on the V-1 not at all.
* It needs a browser with WebAssembly SIMD: Chrome 91, Firefox 89, Safari 16.4 or later
  (from memory). In return the engines cost a quarter less, some of them 40 %.
* Tested in Chromium only. Safari and Firefox were written for, not tried.

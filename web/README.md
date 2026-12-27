# aerophone in a browser

One page, `dist/index.html`, with everything in it. It works from a web server, inside a
sandboxed frame, and by double-clicking the file, and asks no other site for anything, unless
you have its visits counted (see below). The lettering (Big Shoulders and B612) is built in
from `fonts`, where its licences are, too.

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

For a page that others will link to, say where it is going to live:

    node web/build.mjs https://the.site/aerophone/
    node web/check.mjs https://the.site/aerophone/ web/dist     # once it is there

All three files in `web/dist` belong there: the page, `preview.png` and `licenses.txt`. The
page then names that address as its own, and `preview.png` beside it as the picture for
shared links, 1200 by 630. The build only copies that picture: it was taken of the page, so
take it anew when the 757 changes its looks. `check.mjs` fetches the page as a browser
would, compares it with the one in `web/dist`, and says what the server does wrong and what
to do about it. It cannot hear: listen as well.

Two options, after the address, are for the site it goes to:

    --by "Name: what they do"   signs the page at top and bottom, with a link to that site's front page
    --cloudflare TOKEN          has Cloudflare Web Analytics count the visits, and says so at the bottom

The token stands in the snippet that Cloudflare gives you, and one token is good for all pages
of a site. The counter is told not to follow changes of address inside the page
(`"spa": false`), because each choice of an aircraft is one. If it is blocked, nothing else is.

## Parts

| | |
|---|---|
| `bridge.cpp` | the cockpit as C functions; `state()` and `describe()` answer in JSON |
| `worker.js` | runs the engines a tenth of a second ahead (two in Safari), more if that proves too little |
| `worklet.js` | plays finished blocks on the audio thread, nothing else |
| `picture.js` | turns the engine at its real speed, puts the dial round it, and has a plain drawing of each for devices that cannot do better |
| `render.js` | the engine as a solid thing in daylight, drawn with WebGL 2: building blocks, light, stuffs, motion |
| `models-fans.js` `models-jets.js` `models-props.js` `models-radials.js` | what the solid engines look like, a function for each |
| `page.js` | controls, dials, browser audio |
| `index.html` `page.css` `fonts` | words and looks |
| `check.mjs` `check-test.mjs` | looks at the page where it was put, from outside; proves that it finds what it should |
| `preview.png` | what others show where a link to the page is shared |

Where a page's policy forbids workers or worklets made from its own text, the engines
run on the page's thread, and the sound goes out as short recordings queued end to
end. A device that cannot keep up hears fewer engines, and is told so. Where a policy
forbids the page's scripts altogether, nothing works, and a red bar at the bottom says so.

## The solid engine

All 25 aircraft have one: a function under their `id` in `models`, in one of the files
`models-*.js`. An aircraft without keeps the plain drawing. Such a function gets the facts
of the catalogue and returns lists of parts: what stands still, and for up to two rotors
one blade and the hub. Everything is computed, there are no meshes or pictures from
elsewhere.

* The surroundings are computed once into a picture of the sky and the apron, which all
  metal mirrors and from which all the soft light comes. In an intake, light also goes
  back and forth between the walls. Every point knows how much of the sky its neighbours
  leave it. Sun, sky and the shadow on the page are the same for all aircraft.
* What stands still is one picture. All blades are alike and the light does not move, so
  what turns is kept as a block of numbers: radius, place between one blade and the next,
  and direction on the clock face. A running propeller is a sum along the second of
  these, weighted as an eye does it over 0.06 s. So it has no ghosts, and no wheel seems
  to turn backwards. Paint on a spinner is blurred by formula. A wheel that stands is
  painted in one piece where it stands, which gives it clean edges.
* Turning parts are half transparent where they are blurred: cowling, page and shadows
  show through, and the shadow the blades throw on the cowling is blurred with them. The
  shadows of two propellers on one place take the sun away only once.
* A fan in its duct, once its blades run together, is a veil: light and shade fade into each
  other over a sixth of the clock face, and the vanes behind it show through, most at the
  root. The glints on it are never quite steady.
* The block has 96 directions on the clock face, 128 for a fan in a duct. A hard shadow of
  the spinner on the blades would show them as teeth, so it is as soft as they lie apart.
* A rotor whose axis does not point at you, like that of a helicopter, does not fit such a
  block. All its positions between one blade and the next are painted, each blurred over
  the way to the next, and near rest it is drawn afresh in every frame.
* Compressors report nought while they still turn once or twice a second. From there the
  picture lets them run out by itself, evenly, for some ten seconds.
* The first picture comes after a fifth of the work, and until then the plain drawing
  shows out of focus. That is why the plain drawing has the same colours. The rest follows
  in small pieces, and nothing at all is drawn while nothing moves.
* Without WebGL 2, or while the graphics chip is lost, the plain drawing takes over; also in
  a Firefox that is told to resist fingerprinting, whose WebGL is too small for this. Where
  frames keep coming late or memory runs out, the picture of that one aircraft gets coarser
  in two steps before it comes to that; the next aircraft starts one step better. After
  three losses within a minute the chip is left alone until a minute has passed.
* At a new size the old pictures are shown, scaled, until there are better ones.
* The next aircraft uses the same graphics context; everything made for the one before is
  deleted first.

### Adding one

Write a function under the aircraft's `id`, and build. The smallest that turns:

```js
const { lathe, blade, spinner } = shapes;
models.example = ({ blades, clockwise }) => ({
  middle: [0, 0, -0.4],
  parts: lathe({ stuff: ['gloss', '#c9b283'], line: [[0.3, 0], [0.8, -0.15], [1, -0.7], [1, -2]] }),
  rotors: [{
    blades, z: 0.1,
    blade: blade({ stuff: ['aluminium', { colour: '#8f9396', rough: 0.5 }], foot: 0.12, tip: 1.9, clockwise, blunt: 0.05, chord: [0.13, 0.25, 0.26, 0.18], stagger: [30, 55, 68, 74], thick: [0.9, 0.15, 0.08, 0.06], round: [1, 0, 0, 0] }),
    hub: spinner({ stuff: 'polished', r: 0.28, long: 0.45, z: 0.05, bulge: 0.5 }),
  }],
});
```

x points right, y up, z towards you; the engine's axis is x = y = 0, and its cowling has a
radius near 1. Angles run clockwise from the top. The building blocks are in `shapes`, in
the first half of `render.js`, each with a few lines on its use: bodies of rotation, skins
over any outline, tubes, boxes, openings, finned cylinders, blades, a whole engine pod.
The table of stuffs follows them: `'gloss'`, `['gloss', '#e3b21c']`, or
`['gloss', { colour, rough, metal, coat, grain }]`.

| a model says | |
|---|---|
| `parts` | all that stands still, in any order |
| `rotors` | none, one or two of `{ blades, z, blade, hub, paint, painted, uneven }`. `blade`: one of them, pointing up, or anything else that comes `blades` times. `hub`: bodies of rotation only. `paint(c)`: marks on it, on a canvas. `uneven`: how far apart cooling fins or the like are, which would else show as rings at speed |
| | `against: true` turns the other way, `rest` radians ahead; `free: true` with `tilt`, `yaw`, `to` has an axis of its own and no hub |
| `view` | where you stand: `{ away, left, below, to }`, 12 from there, 5 and 1 degrees off the axis |
| `fit`, `middle` | rings `[radius, z]` that fill the dial, and the point in its centre; with a propeller, one on the axis |
| `duct` | for a round intake, whose lip is at z = 0: what `pod()` returns. `odd`: for an intake that is not round, the radius of the engine at its end and the height of its roof |
| `twin` | `[x, y, z]`: where the same engine stands once more. All parts that say `twin: true` and the rotors are drawn there again |
| `cuts` | the holes that `mouth()` made; they go through every part that says `cut: true` |
| `wing`, `glow`, `exposure` | a wing above; how much of the heat shows in stuffs that glow; rarely needed |

What the makers of these 25 learned:

* It is a sunny day: colours come out lighter than their number. White is `#eceae2`, the
  black of a propeller `#1c1d1e`. The dark blades of a propeller need a `rough` of 0.7, and
  their paint a `coat` as high, or the one at the lower left turns grey in the sun and
  vanishes against the ground on every turn.
* `dome()` makes a better spinner for a propeller than `spinner()`, whose point draws the light
  to a star. `winged(spinner, …)` is a blade that comes out of a gap in it. Seen well from the
  side, as with the Merlins, its foot must not reach too near to the axis: the spinner hides
  only what lies further out than where its own tip appears.
* An engine alone looks like a face. What gives the aircraft away is what stands behind: a
  windscreen, a wing that runs out of the picture (`airframe()` in `models-props.js`).
* A `skin(c, { wide, high })` is painted on a canvas wrapped round the part, `front(c)` on one
  you look through. Seams and rivets, half transparent, make a cowling out of a balloon.
* Propellers come to rest where `rest()` in `picture.js` says, so that they leave the
  intakes and the name in sight. `rest` in the table `looks` there sets another angle.
* A very thin bright line along a blade, like the front edge of `carbon`, ripples at one to
  three turns a second. The fans get away with it, a propeller does not.
* If a part is black, or lit from the wrong side, it is inside out: say `inside: true`.
* Limits: 40 stuffs, 8 cuts, 70 000 points; most have 15 000 to 40 000. `test.mjs` checks
  this and more. A mistake in a model shows as a warning in the browser's console and the
  plain drawing on the page.

## Where it differs from the native cockpit

* **One set of controls for all engines.** Starter and fuel go to every engine that is not
  running yet, at the same moment; once all run, they go to all. The dials and the coach
  speak for the engine that is furthest behind, or for the one in trouble. Every engine
  still goes its own way: too much haste goes wrong in each of them, and one that was
  left out can be fetched with the same two switches. "Engines one at a time", or the key
  `n`, brings back the choice of an engine. A real crew starts one engine after another,
  and so does the crew in that mode; otherwise it starts them all together.
* **The page offers to start cold engines for a fly-by.** Neither starts them unasked. The
  native cockpit passes over the fly-by and says why; here `view()` changes nothing and
  `state()` says `asks`. Only `fly()` starts them, and only the visitor's second press
  calls it.

## What to distrust

* Blade counts and vanes come from the catalogue, and so does the way an engine turns. The
  shapes are from memory and judged by eye, without photographs beside them. Looked up were
  only the diameters and materials of the fans; propeller sizes of the Spitfire, P-51 and F4U;
  bore and stroke of the Nieuport's rotary; rotor, cabin and height of the UH-1H; the
  V-1's diameter, valve grid and three start nozzles. The proportions of the F-16's mouth
  and nose, of Concorde's intake and of the propeller aircraft follow measurements of
  FlightGear models, of which nothing was copied.
* So from memory, and worth a look by somebody who knows them: hubs, spinner marks and the
  twist of the fan blades, the ring of the 747's part-span arms, the flat belly of the 737;
  everything on the outside of the F-104's J79 and its trolley; how deep Concorde's and the
  F-16's engines sit, the ramps, the wall between Concorde's intakes and the wing above; the
  F-16's canopy and strakes; windscreens, wings and struts of the Cessna, P92 and SR22; the
  number of posts and bars in the V-1's grid; the Tu-95's struts and panels; the plumbing of
  the radials. Two pages about the UH-1 found by search put its stabilizer bar above the
  rotor. Paint, tips and dirt are invented: the cowls of the airliners have colours only to
  tell them apart, no airline's.
* Left out: the Huey's tail and its rotor, the wings and windscreens behind the Merlins, the
  landing gear of all, the shaking of the V-1, the light of the reheat. The F-104 shows its
  engine on a trolley, because its own intakes hide it.
* The solid engines have been seen only as Chromium, Firefox 162 and WebKitGTK 2.52 draw them
  on Linux without a graphics chip. In Chromium, in a window of 1280 by 800 on four cores, the
  first picture comes 3 to 5.5 s after opening and the last polish after 6 to 31 s. Speed and
  looks on a real graphics chip and on a phone are untested.
* A piston engine here and on the desk is the same engine on another day: the last bit
  of a sine differs between the two, a cylinder fires one sample later, and from there
  on the dice fall differently. Jets agree to the last few bits.
* Idle is brought up by 4 to 6 dB against the native program, for the sake of phones;
  less where idle is loud already, and on the V-1 not at all.
* It needs a browser with WebAssembly SIMD: Chrome 91, Firefox 89, Safari 16.4 or later
  (from memory). In return the engines cost a quarter less, some of them 40 %.
* Tested in those three browsers, on that one machine, with a sound card that is a program.
  WebKitGTK shares its engine with Safari, but not its sound and graphics. Safari itself, any
  phone, and Firefox on Windows or macOS were written for, not tried. In WebKitGTK the sound
  breaks off for a second or two at a time while the solid engine is still being painted. A
  graphics chip should spare Safari that; listen to its first ten seconds.

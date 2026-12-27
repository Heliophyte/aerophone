# aerophone

Aircraft engine sounds computed from the engine. No samples, no libraries: just
C++20 and its standard library. Pistons burn, valves open, pipes ring, blades
pass, jets shear, and what reaches the microphone is played live or written to a
WAV file.

**[Try Aerophone in your browser](https://transitionlevel.aero/aerophone/)**

To hear a Boeing 757, with CMake and a C++20 compiler:

    cmake -S . -B build
    cmake --build build --config Release --parallel
    build/aerophone play b757 --running        # keys 1 to 9 and 0: idle to full power, q: quit
    build/aerophone render b757                # or without a sound card: writes b757-tour.wav

With Visual Studio the program is `build\Release\aerophone.exe`.

It is a model and not a recording: the right family of sound, not the exact engine.
It was written by an AI model that cannot hear, and tuned by measurement.
[How realistic is it?](#how-realistic-is-it) says what was checked and what to distrust.

Twenty-five aircraft, from a Rotax ultralight to the Boeing 777-9:

| Family | `id` |
|---|---|
| Light piston | `cessna172` `rotax912` `sr22` |
| Radial, V-12, rotary | `beaver` `corsair` `spitfire` `mustang` `nieuport28` |
| **Large turbofan** | `b777` (GE90-115B) `b777x` (GE9X) `a380` (Trent 900) `a350` (Trent XWB) `b747` (CF6-80C2) `b787` (GEnx-1B) |
| Other jets | `b737` (CFM56-7B) `b757` (RB211-535E4, the one that buzzes) `b727` (JT8D) `concorde` (Olympus 593) `f104` (J79) `f16` (F110) |
| Turboprop, helicopter, pulsejet | `pc12` `c130` `tu95` `huey` `v1` |

Names of aircraft and engines belong to their makers. They say what is imitated;
none of the makers had a part in this.

## Build without CMake

    g++ -std=c++20 -O2 src/*.cpp -o aerophone -pthread -ldl

This writes `./aerophone`. `clang++` takes the same line. On macOS, replace `-ldl` with
`-framework AudioToolbox -framework CoreFoundation`; with MinGW on Windows, replace it
with `-lwinmm -static`.

## Use

    build/aerophone play b777                            # fly it live from the keyboard
    build/aerophone render b777 --scenario runup         # writes b777-runup.wav
    build/aerophone render spitfire --scenario flyby --distance 35
    build/aerophone render b747 --scenario steady --throttle 1 --bearing 130
    build/aerophone demo --out hangar --scenario tour    # everything, one file each: takes minutes
    build/aerophone info a350                            # the numbers behind the sound
    build/aerophone analyze b777-runup.wav               # spectrum of any WAV file

Scenarios: `steady`, `start`, `mistimed` (one engine fuelled too early, then
started properly; `sr22`, `rotax912`, `pc12`, `huey` and `v1` forgive it), `runup`,
`shutdown`, `tour` (start, run-up and shutdown in one take), `flyby`. Unless you
give `--seconds`, a shutdown ends when there is nothing left to hear, and `mistimed`
soon after the engine idles. Reheat, where fitted, comes on by itself in `runup`,
`tour` and `flyby`.
Views: `ramp`, `cockpit`, `flyby`; in the first two the aircraft stands on its
brakes. `build/aerophone help` lists the rest.

### Starting an engine yourself

`play` gives you the two controls that matter: `space` works the starter and `f`
the fuel (on the Beaver and the Rotax, the ignition). On a jet you spin the core
first and open the fuel when it is fast enough, which the yellow mark on the dial
shows. The red mark is how hot a start may get. This is the 757:

    LEFT ENGINE   starter ON    fuel off   0 running
    NOW press f: the FUEL CONTROL switch to RUN
    N3       █████████┃······························   24.9 %
    EGT      ▋························┃··············   15.0 C

A note says what to do and when, for every aircraft, with the numbers its crews
use where I found them; [docs/ENGINES.md](docs/ENGINES.md) marks the estimates.
Open the fuel too early and there is not enough air for it: the start runs hot, the
compressor stalls and the engine hangs. Then it is fuel off, starter on, and wait
until it has blown itself cool. Piston engines have their own ways to go wrong:
flooded, starved, or kicked back. With several engines, the line above the advice
says when one you are not looking at needs you.

| Key | |
|---|---|
| `space` `f` | starter, fuel; `f` also shuts a running engine down |
| `a` | let the crew start all engines, take over a start of yours, or stop them |
| `n` | next engine |
| up, down, `1` to `9`, `0` | power lever: `1` is idle, `0` is full |
| left, right | another aircraft: cold, unless one of your engines was running |
| `v` | another view; the engines come along, and the fly-by is left out until they all run |
| `x` | reheat, or the rotary's blip switch |
| `p e i j m` | mute propeller, exhaust, inlet, jet, mechanical sound |
| `q` | quit |

`--seed N` builds another engine off the same production line: cylinders, blades
and spools differ slightly, as they do in real ones. The same seed always gives
the same engine.

### In a browser

The same engines also run on a web page, with the same controls and the same coach,
and a front view of the engine that turns at its real speed. With
[Emscripten](https://emscripten.org) and Node on the path:

    node web/build.mjs      # writes web/dist/index.html

That is one file, to open or to put on any web server. Every sound in it comes out of
`src/`, compiled to WebAssembly; the JavaScript around it draws, takes your commands
and passes the sound on. [web/README.md](web/README.md) has the details, and where the
page differs from the native program.

## How the sound is made

Everything is computed as sound pressure in pascals, 48 000 times a second, then
flown past the listener.

* **Piston engines** (`piston.cpp`). Every cylinder is a gas volume with moving
  walls, a burn curve and valves. Exhaust gas leaves through flow equations into
  pipes simulated as waveguides, so firing order, unequal pipe lengths and
  manifold sharing shape the note by themselves. The crank has inertia: starters
  labour, engines catch, idles hunt.
* **Propellers** (`propeller.cpp`). Loading and thickness harmonics after Gutin,
  Deming and Hanson; blades that are not quite identical; tones that blur into a
  roar as the blades chop through eddies; wake interaction for contra-rotating pairs.
* **Turbofans, turbojets, turboprops** (`turbine.cpp`, `fan_noise.cpp`,
  `jet_noise.cpp`). One to three spools. Fan tones and broadband after Heidmann,
  with Tyler-Sofrin cut-off deciding which tones escape the duct; the low
  blade-passing hum large fans make at idle; a start in which starter, fuel,
  airflow and temperature depend on each other (`core_start.cpp`); combustor rumble
  after SAE ARP876; jet mixing noise after Stone with Tam's two spectra, and what the
  edge of a wing just above the jet adds to it.
* **The buzz-saw** (`fan_noise.cpp`). When the fan tips go supersonic every blade
  pushes a shock up the intake. No two blades are alike, so strong shocks overtake
  weak ones on the way out, and a whine that repeats with every blade turns into a
  growl that repeats with every revolution. That race is computed, blade by blade,
  for each engine. On the way out each tone of the growl then comes a little early or
  late by itself, as in recordings, which makes it a rasp and not a chord. The 757 is
  the one to try.
* **Helicopter, pulsejet** (`helicopter.cpp`, `pulsejet.cpp`). Blade-vortex slap
  on the Huey. The V-1's 45 Hz is not programmed in: it falls out of the chamber
  and pipe.
* **The air** (`scene.cpp`, `atmosphere.hpp`). Each engine is heard along its own
  path with travel time (which is where Doppler shift comes from), absorption
  after ISO 9613-1, a ground reflection that blurs with the size of the source
  and is weaker off the grass beside a runway, turbulence, and the wave steepening
  that turns the loudest jets into crackle.

## How realistic is it?

Every judgement below is a number. Your ears outrank them.

What was checked:

* Blade-passing, firing-order, buzz-saw and spool lines sit at the frequencies the
  real speeds, blade counts and gear ratios dictate. The tests assert this.
* Propeller, jet, absorption and Doppler code agrees with worked examples or
  closed-form results (see `tests/test_models.cpp`).
* Octave-band spectra of seven piston aircraft were compared with 22 recordings of
  the same or a similar engine. They differ by 2.5 to 8.4 dB rms between 63 Hz
  and 4 kHz, 4.8 on average. Right family, wrong fingerprint: microphone position,
  ground and exhaust details were unknown. Some settings were chosen with these
  same recordings in hand, so take this as a fit and not as proof.
* The buzz-saw was compared with recordings of a GE90, a V2500, a CFM56 and the JT8D
  of an MD-80. Its power centres on 0.57 to 0.67 of the blade-passing pitch there and
  on 0.55 to 0.58 here (757, 777, 747, 737). Its tones waver about as much as theirs,
  on the 757 a little less. This too is a fit: both were set with these recordings in
  hand, and none of them is of a 757.
* In a recording of an idling GE90 the blade-passing hum is 5 dB below the total.
  Here it is 6 dB below at 40 degrees off the nose and 11 dB below at 90. Nobody
  noted where the microphone was. The recording is also brighter: about 2 dB more
  in the octave around 4 kHz, against 40 degrees.

What to distrust:

* **Sources were read as search-result extracts, not as opened documents**; the
  hosts were out of reach. Several noise models were reconstructed from memory of
  the published reports and checked for internal consistency only.
  [docs/ENGINES.md](docs/ENGINES.md) says which numbers are sourced and which are
  estimates.
* Pipe lengths, compressor blade counts and jet velocities are mostly estimates.
* No recording of a V-1 was at hand. Its pulse rate, peak pressure and thrust agree
  with published figures, but between two bangs its chamber falls only to 0.77 atm,
  where 0.60 to 0.65 is published. How much one bang differs from the next is a guess.
* No loudness has been checked against a noise certificate, because none could be
  opened. Compared with the figures I remember for a take-off heard from 450 m to the
  side, the 737, 747, 777, 787, A350 and A380 come out right or up to 3 dB too loud;
  another `--seed` moves that by about 1 dB. The 757 is about 6 dB too loud, on
  purpose. Concorde with reheat is probably 5 to 10 dB too loud: near 118 EPNdB, where
  its makers forecast 111 in 1971. (EPNdB, the unit of the certificates, is estimated
  here from dB(A).)
* Airliners flying towards you still whistle and buzz too much: about a third of their
  sound between 0.5 and 5 kHz lies in narrow lines (an eighth on the A380, over half on
  the 757), against 5 % in 21 recorded clips.
* It models engines, not airframes: no flap, gear or cabin noise.

Rendered files are levelled so that a Cessna and a Concorde are both comfortable
to listen to. Compare character between files, not loudness.

## Tests

    ctest --test-dir build -C Release --parallel 4

(CMake before 3.20: run `ctest --parallel 4` inside `build`.) One test covers the
physics. Each aircraft has two: one runs it from cold start to fly-by and compares its
dials and notes with docs/ENGINES.md, the other starts it by hand, doing exactly what
the coach says and then getting it wrong. The rest cover the command line. The lot
takes five to eight minutes on four cores.

## Where it has run

GitHub builds it on Linux (g++, clang++), macOS (Apple silicon) and Windows (Visual C++)
after every change and runs the tests there: all of them with g++, the physics, the command
line and three aircraft with the others. The MinGW build passes the same part under Wine,
and an emulated ARM64 Linux some of it.

What no test can say is whether you hear it. Live audio uses ALSA on Linux (loaded at run
time, so there are no headers to install), AudioQueue on macOS and waveOut on Windows. The
Linux path has been tested by playing into a file, the other two only as far as compiling.

## Licence

MIT, see [LICENSE](LICENSE). The built web page also contains parts of the Emscripten
runtime and musl (MIT) and of LLVM's C++ library (Apache 2.0 with LLVM exceptions).

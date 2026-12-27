# Engine data

Where the numbers in `src/catalog.cpp` come from, and how far to trust them.

**Read this first.** The documents below were read as extracts shown by a search
engine. Most of their hosts could not be reached from the machine this was
written on, so nobody opened the PDFs and checked the page. Where two extracts
agreed, the value was kept; where they conflicted, the conflict is noted. Check
against the original before using any figure for something that matters.

* **Sourced**: at least one extract states it. Certificates and manufacturers
  were preferred, but some values rest on encyclopaedias, forums or flight
  simulator manuals.
* **Estimate**: no source found. Chosen from similar engines, geometry or the
  sound of the thing in recordings.

## Large turbofans

| | GE90-115B | GE9X-105B1A | Trent 972 | Trent XWB-84 | CF6-80C2B1F | GEnx-1B70 |
|---|---|---|---|---|---|---|
| Aircraft | 777-300ER | 777-9 | A380-800 | A350-900 | 747-400 | 787-8 |
| N1 at 100 %, rpm | 2355 | 2355 | 2900 | 2700 | 3280 | 2560 |
| N2 / N3 at 100 %, rpm | 9332 | 9561 | 8300 / 12 200 | 8200 / 12 600 | 9827 | 11 377 |
| Fan blades | 22 | 16 | 24 | 22 | 38 | 18 |
| Fan diameter, m | 3.25 | 3.404 | 2.946 | 2.997 | 2.362 | 2.822 |
| Fan stator vanes | 50 *est.* | 36 *est.* | 52 *est.* | 48 | 80 | 40 *est.* |
| Mass flow, kg/s | 1641 | 1746 | 1225 | 1280 *est.* | 800 | 1161 |
| Take-off N1 used, % | 100 *est.* | 103 *est.* | 95 *est.* | 95 *est.* | 107 | 95 |
| Idle N1 used, % | 21 | 20 *est.* | 20.5 | 20 *est.* | 22.5 | 21.3 |
| Blade-passing tone, idle to take-off, Hz | 181 to 864 | 126 to 647 | 238 to 1102 | 198 to 941 | 467 to 2223 | 164 to 730 |

Notes

* **GE9X**: a widely quoted 2510 rpm is a maximum, not the 100 % value.
* **Trent XWB**: sources disagree on mass flow (about 1200 or 1436 kg/s). The type
  certificate forbids steady running on the ground between 67 and 79.7 % N1 because of
  fan flutter (from 71.5 % with the first software, which an airworthiness directive of
  2019 took out of service); the simulated engine hurries through it.
* **Trent 900**: idle N2 is quoted as both 50 and about 65 %; 50 is used.
* **GEnx**: starts electrically, turning the core at about 22 % N2 for half a
  minute to straighten a bowed rotor. That duration comes from pilots' accounts;
  the crew here waits 30 s too, by hand you need not.
* **Direction.** Seen from the front the GEnx turns clockwise, unlike the other big
  GEs: the certificate says so, and GE's programme manager.
* **CF6**: 107 % N1 is one real sea-level take-off (accident report, F-GITA).
* **Estimated for all six**: jet velocities (derived from thrust and mass flow),
  combustor temperatures, blade counts of boosters, compressors and turbines, and
  run-down times.
* **Linings.** How much an intake liner takes off the buzz-saw, and the nacelle off
  the combustor noise, is not published. These losses (10 to 28 dB and 5 dB) were set
  so that take-off noise 450 m to the side of the runway falls near the certificate
  levels. Those were recalled from memory, because the certificates were out of reach.
  The simulation lies 0 to 3 dB above them, give or take 1 dB from one `--seed` to the
  next; for the GE9X I remember none.
* **Idle hum** (the fan chopping the vortex it sucks off the ground): the level is
  measured from a GE90 recording and carried over to the other five by analogy.
  The low moan during a Trent start is likewise copied from a GE90 start.

Sources: EASA type certificates [E.012][E012] (Trent 900) and [IM.E.240][E240] (CF6-80C2);
[E.111 as cited by the Japanese ministry][XWB] (Trent XWB); FAA [E00078NE][GENX] (GEnx)
and [E00095EN][GE9X] (GE9X); GE90 data sheet via the [Japanese ministry][GE90];
Rolls-Royce posters for the [Trent 900][RR900]; [GEnx data sheet][GENXD];
[NASA report on CF6-80C2 fan noise][CF6N] (38 blades, 80 vanes);
[BEA report on F-GITA][BEA]; [ATSB report on QF32][ATSB].

## Boeing 757-200, Rolls-Royce RB211-535E4

| | Used | Basis |
|---|---|---|
| N1 / N2 / N3 at 100 %, rpm | 4500 / 7000 / 10 611 | type certificate [E.061][E061] |
| Fan | 22 wide-chord blades, 1.882 m | manufacturer |
| Fan stator vanes | 48 | the noise certificate lists sets of 70 and 48; which one matters here is a guess |
| Thrust, bypass ratio, pressure ratio | 178 kN, 4.3, 25.8 | manufacturer; the certificate gives 4.40 for the bypass ratio |
| Mass flow | 522 kg/s | 1151 lb/s in one extract; others differ |
| Jet | 340 m/s, fully mixed | derived from thrust and mass flow; core and fan air share one nozzle |
| Idle N1 / N3 | 21.5 / 56 % | forum and simulator; the certificate's minimum N1 is 19.8 % |
| Idle N2, take-off N1 | 47, 95 % | estimate |
| Compressor and turbine blade counts | 40, 62, 104 | estimate |

The buzz comes out of the model. At 95 % N1 the blade tips meet the air at about
Mach 1.3. Each blade carries a shock, no two are alike, and the pattern repeats once
a turn: 71 times a second. On the slower GE90 the teeth come at 39 a second.

Two things were set for all fans from recordings of four engines (GE90, V2500,
CFM56-5B, JT8D-200). The shocks stand off their places by 15 % of a blade pitch and
differ by 5 % in strength. And every tone of the buzz comes early or late by itself,
by 50 microseconds for each metre of fan, and forgets that in about 0.1 s. The
recordings ask for 35 to 104 microseconds outside and for less in the cabin (23 and
48). That gusts in the intake are the cause is a guess.

How loud it is owes something to its reputation. The blades are half as unequal again
as on the other engines, and the intake liner takes only 9 dB off the buzz, against
10 on the GE90 and 16 to 28 on the other five large fans. That puts the simulated
take-off, heard from the side, about 6 dB above the certificate value I remember.

## Other turbines

| Engine | Aircraft | Sourced | Estimated |
|---|---|---|---|
| CFM56-7B | 737-800 | 5175 / 14 460 rpm, 24 blades, 1.549 m, idle about 20 / 60 %, bypass ratio 5.1 at 117 kN; 76 vanes and the booster, compressor and turbine blade counts (family figures, one source) | jet velocities, take-off N1 |
| JT8D | 727-200 | 8590 / 12 250 rpm, mixed jet 448 m/s; 27 blades in the first of two fan stages and 19 inlet vanes on the word of two enthusiast sites | idle speeds, nozzle size; compressor tones at 48, 56 and 66 per turn, read off a recording of an MD-80, whose JT8D is a later model; that inlet vanes take 5 dB off the buzz-saw is Heidmann's figure |
| J79-GE-11A | F-104G | 7460 rpm, 17 stages, idle 67 %, 590 C at full power without afterburner, howl at 82-83 % rpm | pitch of the howl (a guess), blade counts, jet velocities |
| F110-GE-129 | F-16C | bypass 0.76, 122.5 kg/s, thrust, fan tip speed 427 m/s | both spool speeds, blade counts, jet velocities |
| Olympus 593 | Concorde | 6500 / 8530 rpm, 884 m/s with reheat; clockwise seen from the front (former crew) | blade counts, nozzle size, dry jet velocity |
| PT6A-67P | PC-12 | 37 500 / 1700 rpm, 4 blades, 2.67 m (the NG of 2008 to 2015), idle about 65 % (an accident report) | compressor blades; the winding intake takes 12 dB off the whine, set by recordings |
| T56-A-15 | C-130H | 13 820 / 1020 rpm, 4 blades, 68 Hz blade rate; rated at 4591 shp, limited in the aircraft to 19 600 in-lb, which is 4300 | 4.115 m propeller, compressor blades; the intake takes 7 dB off the whine, likewise |
| NK-12MV | Tu-95 | 14 795 hp (15 000 metric, equivalent power: the jet is counted in), 8300 rpm, idle about 80 %, 4 + 4 blades, 5.6 m, 732 to 736 rpm (gear ratio disputed) | compressor blades, jet velocity |
| T53-L-13B | UH-1H | 25 150 rpm, 324 / 1654 rpm rotors, diameters, chord, idle about 70 % | compressor blades, strength of the blade slap |
| Argus As 014 | V-1 | pipe bore 0.384 m, length 3.66 m (weak source), 40 to 50 Hz, 2.2 to 3.5 kN (sources disagree, and mix rest with flight; the page says about 3); pulsejets do not pass 2.2 to 2.4 atm, says a [paper on this engine][V1SIM] | weight and travel of the flaps, burn time, how much one pulse differs from the next |

## Piston engines

| Engine | Aircraft | Sourced | Estimated |
|---|---|---|---|
| Lycoming IO-360-L2A | Cessna 172S | bore, stroke, compression, firing order, 2700 rpm, 1.93 m propeller, four risers into one muffler | pipe lengths, valve timing, inertia |
| Rotax 912 ULS | Tecnam P92 | bore, stroke, firing order, 5800 rpm, 51:21 gears, one muffler; three blades of 1.70 m, one of several propellers in use (a Tecnam bulletin; the flight manual has two blades of 1.73 m) | pipe lengths, valve timing |
| Continental IO-550-N | Cirrus SR22 | bore, stroke, firing order, 2700 rpm, 1.98 m three-blade propeller, two mufflers | pipe lengths, valve timing, idle speed |
| P&W R-985 | DHC-2 Beaver | bore, stroke, firing order, valve timing, 2300 rpm, 2.59 m propeller, 10:1 blower, electric starter that turns the crank directly | collector path lengths, blower vanes, idle speed |
| P&W R-2800-8 | F4U-1 Corsair | bore, stroke, firing order, 2700 rpm, 2:1 gears, 4.06 m propeller (3.99 m on the later F4U-1D), 54 inHg, 7.6:1 blower; three cylinders to a stack (modellers' forums) | which three, pipe lengths, blower vanes |
| Merlin 66, V-1650-7 | Spitfire IX, P-51D | bore, stroke, firing order, valve timing, 3000 rpm, +18 lb and 61 inHg, idle 650 to 700 rpm, 44:21 and 48:23 gears, propeller diameters, blower ratios | stub length, blower vanes, blade chord |
| Gnome 9N | Nieuport 28 | bore, stroke, 1350 rpm, 2.5 m propeller, exhaust opening | compression, lowest speed, firing order (forced by geometry) |

The power the superchargers take from the crank (13 % of rated power, 18 % on the
R-2800, 6 % on the R-985) and how much they heat the charge are estimates, chosen so that rated power
needs about the rated manifold pressure. So is the help the intake runners of the
IO-360, IO-550 and Rotax give at full speed (10 to 15 %).

A probe in the exhaust reads less than the gas that leaves the cylinder. The dials show
96 % of its absolute temperature at idle and 82 % at full power, 91 % on the Rotax, so
that the flat engines read what their owners report with a rich mixture: about 700 C, and
800 on the Rotax. For the radials, the Merlins and the Gnome no such figures were found.

Main sources: Lycoming [certified engine list][LYC] and Cessna 172S handbook;
Rotax [operators][ROTAX] manual and EASA E.121; [Continental 550 sheet][CONT];
[Ingenium][ING] and the DHC-2 manual; the [Aircraft Engine Historical Society][AEHS]
on the R-2800; a [Merlin technical description][MERLIN] and NACA reports
[19930083781][NACA1] and [19930085389][NACA2]; the [Smithsonian][NASM] on the Gnome.

## Idle speeds and blade counts used

The tests hold the dials and the notes against these, together with the tables above.

| Value | Used | Basis |
|---|---|---|
| Cessna 172 idle | 700 rpm | sourced as 675 |
| Rotax 912 idle | 1600 rpm | sourced (1400 to 1800 allowed) |
| SR22 idle | 650 rpm | estimate |
| Beaver idle | 550 rpm | estimate |
| Corsair idle | 750 rpm | a flight simulator handbook |
| Nieuport slowest running | 650 rpm | estimate; a rotary has no true idle |
| GE90 idle N2 | 66 % | a pilots' flashcard site |
| Olympus idle N2 | 66 % | 65 to 68 %, former crew |
| F110 idle N2 | 70 % | estimate |
| JT8D take-off N1 | 100 % | estimate |
| PC-12 idle Ng | 65 % | an accident report (Canada, A01C0217) |
| C-130 low-speed ground idle | 72 %, propeller 734 rpm | sourced (69 to 75.5 %) |
| CFM56 core compressor, first stage | 38 blades | sourced for the family |
| GE90 core compressor tone | 28 blades | inferred from a line in a recording |
| Trent 900 middle and fast spool | 36 and 50 blades | estimate |
| Olympus, J79 first stage; F110 fan | 31, 21; 32 blades | estimate |

## Starting them by hand

What the coach in `play` tells you, and what happens if you do not listen. The
speed is that of the shaft the starter turns, on the dial with the yellow mark.

| Engine | Fuel at | Starter cuts out at | Start limit, C | Peak of a good start, C |
|---|---|---|---|---|
| CFM56-7B | 25 % N2 | 56 % | 725 | 540 *est.* |
| RB211-535E4 | 25 % N3 | 50 % | 570 | 450 *est.* |
| GE90-115B | 22 % N2; the crew motors 18 s longer, to 25 % | 64 % | 750 | 555 *est.* |
| GE9X | 22 % N2 *est.* | 62 % *est.* | 750 *est.* | 560 *est.* |
| Trent 900, Trent XWB | 25 % N3 (900 by analogy) | 50 % | 700 | 500 *est.* |
| CF6-80C2 | 20 % N2 (sources: 15, 20 and 25) | 50 % | 750 | 600 *est.* |
| GEnx-1B | 20 % N2 *est.* | 53 % | 750 | 600 *est.* |
| JT8D | 20 % N2 (12 to 20) | 38 % | 350 (420 when it is warmer than 15 C outside) | 320 *est.* |
| Olympus 593 | 11 % N2 | 25 % | 550 | 380 *est.* |
| J79 | 10 % rpm (disputed) | 40 % | 800 for 6 s | 520 |
| F110 | 20 % rpm | 55 % (40 to 55) | 935 | 600 *est.* |
| PT6A-67P | 13 % Ng | 50 % | 1000 for 5 s | 700 *est.* |
| T56 | 16 % rpm | 60 % | 850 | 790 |
| NK-12MV | 18 % rpm *est.* | 56 % *est.* | 600 *est.* | 480 *est.* |
| T53 | 10 % N1 | 40 % | 760 for 5 s | 580 *est.* |

Numbers without a mark come from at least one extract: type certificates for about
half of the limits, otherwise training notes, copies of manuals, forums and simulator
documents. Not one was read in the original. Several limits hold for seconds only;
the dial marks the top value. On the 727 and the Huey the crew lets go of the starter
themselves; here it lets go for you. **This is a toy. Do not start a real
engine from it.**

* **What the model does.** The starter's torque falls to nothing at the speed where it
  lets go. Fuel has a minimum flow, however little air the core moves, so exhaust
  temperature is fuel over air: too early is too hot, then the compressor stalls
  and the speed hangs. Until about 60 % of the way from fuel-on to starter release
  the core cannot carry itself. Fuel that finds no flame collects and goes up in one
  bang. On a good start the burner catches softly and its bass swells for about half a
  second, after a sound file of a helicopter's turbines, where it takes about one. The
  constants were tuned so that a proper start matches the table.
* **What it leaves out.** Computers: the 777, 787, A350, A380 and a 747 with autostart
  time their own fuel, and the 787 has no manual start at all. Here you are the
  computer. Damage too: a real engine that had seen 1200 C would be on its way to the
  workshop. The starter has no time limit, and there is no oil pressure to check.
  The coach does not send it back in above 20 % of full speed, where a real one would be
  wrecked; the engine would let you. The
  crew begins with engine 1 or the left one; airlines have their own order, often the
  other way round (from memory, no source).
* **Forgiving on purpose.** The J79 and Olympus take fuel at a tenth of their speed, so
  there is little room to be early; they and the PC-12 start normally even with fuel at
  40 % of the proper speed. On the Huey the fuel is set before the
  trigger is pulled and flows by itself at 8 to 13 %, so early does no harm.
* **Time to idle** has a source for the GE90 (90 s with the computer's dry motoring,
  about 70 s by hand), the T56 and Trent 900 (each under 60 s) and the J79 (60 s at
  most). The rest are estimates.
* **What a start sounds like** was set by recordings.
  * A GE90: how early the fan follows the core (used for the GE9X and GEnx as well),
    and how loud a jet's compressor is below idle, while its front rows are stalled.
  * A CFM56: the same loudness, and the colour of the air rushing out of the starter.
    Heard from 34 % N2 on, it has no hum in the tailpipe, so the big fans do without.
  * A JetRanger: the two whines of an electric starter, 7.2 and 17.5 per turn of the
    core, and the hum in the tailpipe that climbs as a fresh flame heats the gas. The
    PT6 and the Huey's T53 have the same whines by analogy.
  * The air starters of the GE90, the CFM56 and a Black Hawk do not whine, so ours
    only hiss.
* **Estimated sounds**: how loud each starter is; the whine of the GEnx's, and of the
  small gas turbine that turns the NK-12, the F110 and, from its cart, the J79; the
  lengths of the tailpipes; the beat of a stalled compressor (at 0.45 of its speed);
  how long a fan coasts, and the rattle of its loose blades as it comes to rest. No
  recording of a shutdown was at hand.

Piston engines have no such speed; what counts is which comes first.

| Aircraft | The control | Its moment |
|---|---|---|
| Cessna 172, Corsair, Spitfire, Mustang | mixture, or fuel cut-off | when the engine fires on its prime: earlier floods it, later starves it |
| SR22 | electric prime | about two seconds, before cranking |
| Beaver | magnetos | after four blades (sources: three to five); earlier kicks back |
| Rotax 912 | ignition | before cranking; no sparks below 220 rpm |
| Nieuport 28 | fuel lever | when it fires on the prime |
| V-1 | fuel valve | once the trolley's air and the spark are on |

Sourced from handbook extracts for the Cessna, Rotax and Cirrus. The warbirds rest on
pilots' notes and simulator manuals, the Beaver on a pilot's article, and the
cartridge starter of the F4U-1 on its handbook; from the F4U-1D on it was electric (two forums).
On the Spitfire the sources disagree: one edition of the Pilot's Notes has the cut-off
open before cranking, with the booster pump off. The sequence here follows the other.

Main sources: certificates [E.012][E012], [E.061][E061], [E00078NE][GENX] and
[A45EU][A45] (Concorde); [757][T757] and [767][T767] training pages;
procedures for the 737-200; [GE90 study cards][GE90C]; [C-130H limits][C130L];
[UH-1H manual][UH1]; the F-16 checklist of a simulator, Falcon BMS; [Cessna 172S handbook][C172];
[Pilot's Notes, Spitfire IX][SPIT9]; [starting a Beaver][DHC2]; [RAE and the V-1][V1RAE].
The start figures of the CFM56, J79, PT6A and Trent XWB come from extracts without a
link worth keeping.

## Noise models

Recalled from the reports named and checked for internal consistency, because the
reports themselves could not be opened: Heidmann, NASA TM X-71763 (fans); Kontos,
Janardan and Gliebe, NASA CR-195480 (what flight takes off the fan tone); SAE
ARP876 (combustors); Stone (jets); Gutin, Deming and Hanson (propellers);
Tyler and Sofrin (duct modes); Homicz and Lordi (how such modes leave a duct).
Tam's two jet-noise spectra and ISO 9613-1 absorption follow their published formulas.
Also from memory: Delany and Bazley's impedance of turf (the ground under a fly-by).

Heidmann's method is known to over-predict modern wide-chord fans, so fan levels
are lowered by a per-engine lining allowance, which is an estimate.

Three things are laid on top of these models:

* **The wing above the jet.** Vieira, von den Hoff, Snellen and Simons (Journal of
  Aircraft 59(6), 2022) held the classic models against microphones under the flight
  path. An A320 and a 777 taking off were 7.6 and 5.5 dB louder than the sum; landing,
  with little jet noise, they still were 4 to 5 dB louder. What was missing below 400 Hz
  at take-off they put down to the jet brushing the wing, worth about 5 dB straight
  below. Here the eight airliners with engines under their wings get 3 dB there, more
  ahead, and nothing in the plane of the wing. Its pitch and beam are estimates.
* **Harmonics held back by the rotor.** Ahead of a fan with supersonic tips the
  harmonics of blade passing are lowered by up to 18 dB. The idea is textbook knowledge
  from memory. The figure is set by four of the recordings below, some of which may
  have lost treble before they were published.
* **Blurred tones behind the engine.** Tones that cross the edge of the bypass stream
  lose part of their strength to the noise around them. The effect is published as
  "haystacking" (only abstracts could be read); its strength here is an estimate.

## Recordings used for comparison

Engine loops shipped with [FlightGear](https://www.flightgear.org) and its
aircraft were analysed for spectrum and pitch. They are not included here and no
part of them is in the output.

[E012]: https://docslide.us/documents/easa-tcds-e012-rolls-royce-plc-rb211-trent-900-series-engines-04-24052007.html
[E061]: https://www.easa.europa.eu/sites/default/files/dfu/EASA%20E%20061%20TCDS%20issue%2005.pdf
[A45]: http://www.concordesst.com/A45eu.pdf
[T757]: http://hibdz.skydiving.co.uk/757/757_tech/engines_and_apu/start.htm
[T767]: http://hibdz.skydiving.co.uk/757/767_tech/engines_and_apu/start.htm
[GE90C]: https://www.brainscape.com/flashcards/b777-ge90-numbers-9012934/packs/15662726
[C130L]: https://www.baseops.net/wp-content/uploads/2015/08/c130h1_Ops_Limits-1.pdf
[UH1]: https://milviz.com/Online_products/Manuals/UH-1H_Flight_Manual.pdf
[C172]: https://www.befa.org/wp-content/uploads/2019/12/POH-Cessna-172S.pdf
[SPIT9]: http://www.zenoswarbirdvideos.com/Images/spit/SPIT9MANUAL.pdf
[DHC2]: https://backcountrypilot.org/knowledge-base/aircraft/90-knowledge-base/aircraft/182-dehavilland-beaver
[V1SIM]: https://doi.org/10.19206/ce-218595
[V1RAE]: https://www.aerosociety.com/media/26133/paper-2025-01-the-rae-and-the-v1-kearse.pdf
[E240]: https://www.easa.europa.eu/sites/default/files/dfu/TCDS_IM_E_240_issue_02.pdf
[XWB]: http://asims.cab.mlit.go.jp/fsdb/a_katashiki.nsf/8344a61f244404e6492574eb003898d6/8a43dc965d967c78492583c9002549f8/$FILE/28991875.pdf/TADS_Trent%20XWB%20Series.pdf
[GENX]: http://large.stanford.edu/courses/2016/ph240/ginsberg2/docs/E00078NERev3.pdf
[GE9X]: https://drs.faa.gov/browse/excelExternalWindow/DRSDOCID114483736420230203181002.0001
[GE90]: https://asims.cab.mlit.go.jp/fsdb/a_katashiki.nsf/8344a61f244404e6492574eb003898d6/ba674633d706237d492575b60023e22c/%24FILE/34307323.pdf/TADS_No.611-4%20%28GE90%20series%29%20rev.4.pdf
[RR900]: https://www.rolls-royce.com/~/media/Files/R/Rolls-Royce/documents/civil-aerospace-downloads/High-Res-posters/High-Res-poster_Trent-900.pdf
[GENXD]: https://www.geaerospace.com/sites/default/files/2022-01/GEnx-Datasheet.pdf
[CF6N]: https://ntrs.nasa.gov/api/citations/20000112947/downloads/20000112947.pdf
[BEA]: https://bea.aero/fileadmin/user_upload/F-TA930913EN.pdf
[ATSB]: https://www.atsb.gov.au/sites/default/files/investigation-reports/ao-2010-089%20preliminary%20report.pdf
[LYC]: https://www.lycoming.com/sites/default/files/file/2025-07/SSP-110-3%20Certified%20Engines.pdf
[ROTAX]: https://www.rotax-owner.com/pdf/OM_912-Series_ED4_R1.pdf
[CONT]: https://continental.aero/wp-content/uploads/2026/03/Continental-specsheet-Avgas-550-Engine-Series-v4_WEB.pdf
[ING]: https://collections.ingeniumcanada.org/en/id/1995.1634.001
[AEHS]: https://www.enginehistory.org/Piston/P&W/R-2800/r-2800.shtml
[MERLIN]: https://airpages.ru/eng/mt/merlin02.shtml
[NACA1]: https://ntrs.nasa.gov/api/citations/19930083781/downloads/19930083781.pdf
[NACA2]: https://ntrs.nasa.gov/api/citations/19930085389/downloads/19930085389.pdf
[NASM]: https://airandspace.si.edu/collection-objects/gnome-monosoupape-type-n-rotary-9-engine/nasm_A19610222000

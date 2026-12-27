// Engines with a large fan in a duct: solid models of the airliners. See "The solid engine"
// in README.md. The circle that the tips of the blades run in is always 1.
{
const { blade, pod, spinner, lathe, sheet, ring, turn, tube, seam, rivets, spline, mix, clamp, TAU, rad } = shapes;

// White on the nose of a fan, to show the ground crew that it is running: a line that winds
// outwards from share `from` to share `to` of the radius `far`, as broad as the list says.
// `screws`: how many hold the nose, near its rim.
const swirl = (far, { from, to, turns, wide, screws }, clockwise) => c => {
  const n = 90, at = (t, side) => {
    const r = far * (mix(from, to, t) + side * spline(wide, t)), a = (clockwise ? 1 : -1) * TAU * turns * t;
    return [r * Math.sin(a), r * Math.cos(a)];
  };
  c.beginPath();
  for (let i = 0; i <= n; ++i) c.lineTo(...at(i / n, 1));
  for (let i = n; i >= 0; --i) c.lineTo(...at(i / n, -1));
  c.fillStyle = '#d3d3cf', c.fill(), c.fillStyle = 'rgba(150,152,153,0.8)';
  for (let i = 0; i < screws; ++i) c.beginPath(), c.arc(0.945 * far * Math.sin(i * TAU / screws), 0.945 * far * Math.cos(i * TAU / screws), 0.012 * far, 0, TAU), c.fill();
};
// The joint near the rim of a nose, and its tip of black rubber, if it has one.
const nosing = (hub, tip) => c => {
  c.beginPath(), c.arc(0, 0, 0.9 * hub, 0, TAU), c.lineWidth = 0.004, c.strokeStyle = 'rgba(0,0,0,0.5)', c.stroke();
  if (tip) c.beginPath(), c.arc(0, 0, tip * hub, 0, TAU), c.fillStyle = '#1c1c1d', c.fill();
};

// A thin fin on the outside of a cowling, at an angle round the clock, that keeps the air on
// the wing; it widens to a foot. `skin` gives the point of the cowling at an angle and a z.
const strake = (skin, angle) => sheet({ stuff: ['gloss', '#a4a7a9'], across: 20, along: 14, at(u, v) {
  const s = Math.abs(2 * u - 1), a = angle * rad, [x, y, z] = skin(angle, -0.3 - 0.75 * v), up = Math.min(1, 1.6 * v);
  const h = (1 - s) * 0.2 * up - 0.012, d = Math.sign(u - 0.5) * (0.006 * Math.sqrt(s) + 0.03 * clamp(6 * s - 5) ** 2) * Math.min(1, 8 * v);
  return [x + h * Math.sin(a) + d * Math.cos(a), y + h * Math.cos(a) - d * Math.sin(a), z];
} });
// The probe that measures the air going in: a stalk with a small head, out of the wall.
const probe = (angle, z, wall) => turn([
  ...tube({ stuff: 'steel', path: [[0, wall + 0.02, z - 0.012], [0, wall - 0.05, z]], r: [0.014, 0.01], squash: 2, across: 10, along: 3 }),
  ...tube({ stuff: 'steel', path: [[0, wall - 0.05, z - 0.03], [0, wall - 0.05, z + 0.022]], r: 0.012, across: 10, along: 2 }),
], { spin: angle });

// What all of them have: the pod, the floor behind the fan, the vanes of the core that show
// between the roots of the blades, one row of blades and the spinner. `sensor` and `fin` are
// angles round the clock.
const fan = ({ blades, clockwise }, { face = -1, hub, nose, lip, cowl, shape = p => p, paint, wall, polish, cowlSkin, wallSkin, sensor, fin, fanBlade, more = () => [], colour = '#2e3033', tip, bulge, mark }) => {
  const shell = pod({ lip, cowl, face, hub, nose, shape, paint, wall, polish, cowlSkin, wallSkin }), last = list => list[list.length - 1];
  const skin = (angle, z) => { const x = clamp(-z / cowl.length) * 20, i = Math.min(19, Math.floor(x)), r = mix(shell.fit[i][0], shell.fit[i + 1][0], x - i), a = angle * rad; return shape([r * Math.sin(a), r * Math.cos(a), z], a); };
  // The front corners of the tips stand just behind the end of the lining.
  const own = { sweep: [0, 0], ...fanBlade }, z = face - 0.035 - last(own.sweep) - 0.46 * last(own.chord) * Math.cos(last(own.stagger) * rad);
  return {
    wing: true, view: { away: 11, left: 6.5, below: 1.5 }, duct: shell.duct, fit: shell.fit,
    parts: [
      ...shell.parts, ...fin ? strake(skin, fin) : [], ...probe(sensor, 0.62 * face, lip.throat),
      ...lathe({ stuff: ['liner', '#6b6d6d'], across: 128, along: 2, line: t => [1.0035, mix(face - 0.3, face - 0.03, t)] }),  // what the tips may rub on
      ...lathe({ stuff: ['dark', { glow: 1 }], line: [[1, face - 0.75], [0.2, face - 0.8]], along: 1 }),
      ...ring(34, blade({ stuff: ['cast', '#8f9192'], foot: hub + 0.02, tip: hub + 0.2, z: face - 0.42, clockwise: !clockwise, chord: [0.1, 0.1], stagger: [15, 15], camber: [25, 25], thick: [0.1, 0.1], across: 8, along: 2 })),
      ...lathe({ stuff: 'steel', line: [[hub + 0.18, face - 0.6], [hub + 0.19, face - 0.36], [hub + 0.22, face - 0.36], [hub + 0.26, face - 0.6]], along: 3 }),
    ],
    rotors: [{
      blades, z: face - 0.1,
      blade: [...blade({ foot: hub - 0.03, z, clockwise, ...own }), ...more({ z, pitch: TAU / blades, hand: clockwise ? 1 : -1 })],
      hub: [
        ...spinner({ stuff: ['composite', colour], r: hub, long: nose, z: face, bulge, front: nosing(hub, tip) }),
        ...lathe({ stuff: ['matt', '#4b4d4e'], line: t => [hub - 0.001 + 0.07 * t * t, face - 0.43 * t] }),
      ],
      paint: swirl(hub, mark, clockwise),
    }],
  };
};
// Joints of a cowling: one behind the lip, with its row of rivets, and some from front to rear.
const joints = (...angles) => (c, { wide, high }) => {
  seam(c, [[0, 0.004], [wide, 0.004]], 0.012, 'rgba(0,0,0,0.55)'), rivets(c, [0, 0.035], [wide, 0.035], wide / 150, 0.0045);
  for (const a of angles) seam(c, [[a / 360 * wide, 0], [a / 360 * wide, high]]);
};
// Joints of the sheets that line an intake: rings, and `n` splices.
const lining = (n, from = 0.38) => (c, { wide, high }) => {
  for (const k of [0.3, 0.92]) seam(c, [[0, k * high], [wide, k * high]], 0.007, 'rgba(0,0,0,0.4)');
  for (let i = 0; i < n; ++i) seam(c, [[(from + i / n) * wide, 0], [(from + i / n) * wide, high]], 0.012, 'rgba(0,0,0,0.3)');
};
// Blades of titanium, smooth and grey, or black and painted; `edge`: the share of the chord
// that is bare and bright in front.
const titanium = (colour = '#c2c6ca', edge = 0.03) => ['titanium', { colour, grain: 20 + edge }];
const black = edge => ['carbon', { colour: '#474b50', metal: 0.74, rough: 0.25, grain: 20 + edge }];

// CFM56-7B: 24 broad blades, a pointed nose, and an intake flattened underneath, for it hangs
// close to the ground.
models.b737 = facts => fan(facts, {
  hub: 0.33, nose: 0.5, lip: { front: 1.06, throat: 0.965, deep: 0.3, bare: 0.13 }, cowl: { radius: 1.36, length: 1.6 },
  shape([x, y, z], a) {  // the cowling more than the opening, and not the wall round the fan
    const out = clamp((Math.hypot(x, y) - 1.01) / 0.33), k = mix(clamp(1 + z / 0.9), 1, out), low = Math.max(0, -Math.cos(a));
    return [x * (1 + 0.032 * k * Math.sin(a) ** 2 * (1 - 0.9 * Math.cos(a))), y * (1 - k * mix(0.06, 0.165, out) * low ** 2.4), z];
  },
  paint: ['gloss', { colour: '#4a5563', coat: 0.3 }], cowlSkin: joints(170, 190), wallSkin: lining(2),
  fanBlade: { stuff: titanium(), chord: [0.27, 0.29, 0.315, 0.335, 0.35], stagger: [12, 33, 47, 56, 62], camber: [45, 26, 15, 9, 7], thick: [0.09, 0.06, 0.044, 0.034, 0.026],
    lead: [0.09, 0.17, 0.18, 0.165, 0.165] },
  colour: '#36383b', sensor: 35, fin: 312, mark: { from: 0.12, to: 0.86, turns: 1.2, wide: [0.02, 0.05, 0.06, 0.05, 0], screws: 24 },
});

// Rolls-Royce RB211-535E4: 22 broad blades of titanium, turning clockwise.
models.b757 = facts => fan(facts, {
  face: -1.02, hub: 0.3, nose: 0.5, lip: { front: 1.05, throat: 0.965, deep: 0.3, bare: 0.12 }, cowl: { radius: 1.38, length: 1.6 },
  paint: ['gloss', { colour: '#aaacad', coat: 0.35 }], cowlSkin: joints(157.6, 206.3), wallSkin: lining(3),
  fanBlade: { stuff: titanium('#c9c7c3', 0.035), chord: [0.29, 0.31, 0.344, 0.37, 0.383], stagger: [10, 33.5, 47.5, 56.2, 62], camber: [47, 25.6, 15, 9.8, 7.3], thick: [0.09, 0.06, 0.044, 0.034, 0.026],
    lead: [0.099, 0.212, 0.203, 0.173, 0.172] },
  colour: '#4a4c4f', tip: 0.16, sensor: 32, mark: { from: 0.17, to: 0.92, turns: 1, wide: [0, 0.045, 0.06, 0.07, 0] },
});

// General Electric GE90-115B: 22 black blades, very broad and bent like a scimitar, with
// front edges of bright metal.
models.b777 = facts => fan(facts, {
  hub: 0.26, nose: 0.4, lip: { front: 1.055, throat: 0.97, deep: 0.3, bare: 0.1 }, cowl: { radius: 1.3, length: 1.6 },
  paint: ['gloss', { colour: '#0f4a38', coat: 0.25 }], cowlSkin: joints(170, 190), wallSkin: lining(2),
  fanBlade: { stuff: black(0.07), chord: [0.26, 0.33, 0.39, 0.4, 0.38], stagger: [10, 34, 50, 59, 65], camber: [45, 26, 14, 9, 6], thick: [0.1, 0.06, 0.044, 0.034, 0.026],
    lead: [0.09, 0.26, 0.31, 0.27, 0.18], sweep: [-0.05, 0.02, 0.03, 0, -0.05] },
  sensor: 40, fin: 308, bulge: 0.5, mark: { from: 0.2, to: 0.85, turns: 0.8, wide: [0, 0.07, 0.1, 0.09, 0] },
});

// General Electric GE9X: sixteen blades, broader still.
models.b777x = facts => fan(facts, {
  hub: 0.25, nose: 0.42, lip: { front: 1.05, throat: 0.97, deep: 0.3, bare: 0.1 }, cowl: { radius: 1.35, length: 1.6 },
  paint: ['gloss', { colour: '#164a86', coat: 0.25 }], cowlSkin: joints(170, 190), wallSkin: lining(2),
  fanBlade: { stuff: black(0.045), chord: [0.3, 0.42, 0.52, 0.54, 0.5], stagger: [10, 36, 52, 61, 67], camber: [45, 26, 14, 9, 6], thick: [0.1, 0.06, 0.04, 0.03, 0.022],
    lead: [0.1, 0.33, 0.41, 0.37, 0.25], sweep: [-0.05, 0.02, 0.03, 0, -0.06] },
  sensor: 40, fin: 308, bulge: 0.4, mark: { from: 0.15, to: 0.85, turns: 1, wide: [0, 0.08, 0.12, 0.1, 0] },
});

// Rolls-Royce Trent 900: 24 swept blades of titanium.
models.a380 = facts => fan(facts, {
  hub: 0.29, nose: 0.45, lip: { front: 1.06, throat: 0.965, deep: 0.32, bare: 0.16 }, cowl: { radius: 1.36, length: 1.6 },
  polish: ['polished', { rough: 0.13 }], paint: ['gloss', { colour: '#aaacad', coat: 0.35 }], cowlSkin: joints(170, 190), wallSkin: lining(0),
  fanBlade: { stuff: titanium('#bcbdbe'), chord: [0.27, 0.3, 0.34, 0.35, 0.34], stagger: [10, 34, 49, 58, 64], camber: [45, 26, 14, 9, 6], thick: [0.09, 0.06, 0.044, 0.034, 0.026],
    lead: [0.09, 0.23, 0.26, 0.21, 0.13], sweep: [-0.05, 0.02, 0.02, 0, -0.05] },
  colour: '#45474a', tip: 0.14, sensor: 28, fin: 310, bulge: 0.2, mark: { from: 0.2, to: 0.9, turns: 1, wide: [0, 0.045, 0.06, 0.06, 0] },
});

// Rolls-Royce Trent XWB: 22 swept blades on a small hub.
models.a350 = facts => fan(facts, {
  hub: 0.255, nose: 0.42, lip: { front: 1.055, throat: 0.965, deep: 0.32, bare: 0.15 }, cowl: { radius: 1.36, length: 1.6 },
  paint: ['gloss', { colour: '#3a3e42', coat: 0.3 }], cowlSkin: joints(170, 190), wallSkin: lining(0),
  fanBlade: { stuff: titanium('#ccd2d8'), chord: [0.26, 0.33, 0.38, 0.39, 0.375], stagger: [10, 35, 50, 59, 65], camber: [45, 26, 14, 9, 6], thick: [0.09, 0.06, 0.044, 0.034, 0.026],
    lead: [0.09, 0.27, 0.3, 0.23, 0.13], sweep: [-0.05, 0.02, 0.02, 0, -0.05] },
  colour: '#3c3f43', tip: 0.14, sensor: 28, fin: 310, bulge: 0.3, mark: { from: 0.2, to: 0.9, turns: 0.75, wide: [0, 0.06, 0.08, 0.08, 0] },
});

// Arms on both sides of a blade that meet those of its neighbours: together they are a ring
// of radius r. `back`: how far they stand behind the line to the hub, in radians; `long`:
// from their front to their rear. They are thicker where they grow out of the blade.
const arms = ({ r, back, z, long, thick, stuff }) => ({ pitch, hand, z: at }) => sheet({ stuff, across: 14, along: 8, inside: hand < 0, at(u, v) {
  const a = TAU * u, side = 2 * v - 1, near = 1 - side * side, t = hand * (0.496 * pitch * side - back);
  const q = r - thick * (0.8 + 0.6 * near ** 4) * Math.sin(a) * Math.sqrt(0.55 + 0.45 * Math.cos(a));  // rounder in front
  return [q * Math.sin(t), q * Math.cos(t), at + z + 0.5 * long * (0.75 + 0.25 * near) * Math.cos(a)];
} });

// General Electric CF6-80C2: 38 narrow blades that lean on each other with a ring of short
// arms, halfway out.
models.b747 = facts => fan(facts, {
  hub: 0.36, nose: 0.45, lip: { front: 1.06, throat: 0.965, deep: 0.3, bare: 0.12 }, cowl: { radius: 1.3, length: 1.6 },
  polish: ['polished', { rough: 0.1 }], paint: ['gloss', { colour: '#8c1a1c', coat: 0.3 }], cowlSkin: joints(170, 190), wallSkin: lining(3),
  fanBlade: { stuff: titanium(), across: 18, chord: [0.17, 0.18, 0.19, 0.2, 0.21], stagger: [15, 35, 48, 57, 63], camber: [40, 24, 14, 9, 7], thick: [0.1, 0.075, 0.055, 0.042, 0.032],
    lead: [0.07, 0.1, 0.1, 0.095, 0.09] },
  more: arms({ r: 0.7, back: -0.045, z: 0.024, long: 0.08, thick: 0.018, stuff: ['titanium', { colour: '#8f9498', metal: 0.8, grain: 0, rough: 0.5 }] }),
  sensor: 35, bulge: 0.1, mark: { from: 0.28, to: 0.82, turns: 0.85, wide: [0, 0.06, 0.09, 0.08, 0], screws: 24 },
});

// General Electric GEnx: 18 black blades with metal front edges, and a round nose.
models.b787 = facts => fan(facts, {
  hub: 0.265, nose: 0.36, lip: { front: 1.055, throat: 0.97, deep: 0.3, bare: 0.24 }, cowl: { radius: 1.33, length: 1.6 },
  paint: ['gloss', { colour: '#a3a6a8', coat: 0.35 }], cowlSkin: joints(170, 190), wallSkin: lining(2),
  fanBlade: { stuff: black(0.07), chord: [0.28, 0.38, 0.46, 0.47, 0.44], stagger: [10, 35, 51, 60, 66], camber: [45, 26, 14, 9, 6], thick: [0.1, 0.06, 0.042, 0.032, 0.024],
    lead: [0.1, 0.29, 0.35, 0.3, 0.2], sweep: [-0.05, 0.02, 0.03, 0, -0.05] },
  sensor: 40, fin: 308, bulge: 0.9, mark: { from: 0.25, to: 0.85, turns: 0.7, wide: [0, 0.08, 0.12, 0.1, 0] },
});
}

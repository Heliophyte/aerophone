// Jets without a wide fan: solid models of the Boeing 727, Concorde, F-104, F-16 and V-1.
// See "The solid engine" in README.md.
{
const { blade, pod, spinner, lathe, loft, tube, box, bolt, sheet, turn, ring, seam, rivets, screw, mix, clamp, spline, TAU } = shapes;

// What all but the V-1 have in common: vanes and a bullet that stand still, the first row of
// the compressor behind them, and darkness after that. tip and hub: radii at the blades, whose
// front edges are at z = face; vane, blade: what these are, if not as usual; ahead: how far
// before them the vanes stand; shelf: radius of the ring where the blades lean on each other.
const front = ({ blades, vanes, clockwise }, { face, tip = 1, hub, ahead, vane, blade: own, long, bulge, shelf, bullet = ['gloss', { colour: '#8f9293', rough: 0.35 }] }) => {
  const marks = c => {  // where the cap of the bullet is screwed on
    c.lineWidth = 0.012 * hub, c.strokeStyle = 'rgba(0,0,0,0.45)', c.beginPath(), c.arc(0, 0, 0.3 * hub, 0, TAU), c.stroke(), c.beginPath(), c.arc(0, 0, 0.93 * hub, 0, TAU), c.stroke();
    for (let i = 0; i < 12; ++i) screw(c, 0.86 * hub * Math.sin(i * TAU / 12), 0.86 * hub * Math.cos(i * TAU / 12), 0.02 * hub);
  };
  const z = face - 0.1 * tip, half = Math.PI / blades, steel = own.stuff || ['titanium', { colour: '#e2e0da', metal: 0.4, rough: 0.36 }];
  return {
    parts: [
      ...ring(vanes, blade({ stuff: ['titanium', { colour: '#b9bbbb', metal: 0.35 }], foot: hub - 0.02, tip: tip + 0.003, z: face + ahead, clockwise: !clockwise, across: 22, along: 10, ...vane })),
      ...spinner({ stuff: bullet, front: marks, r: hub, long, z: face + 1.6 * ahead, bulge, blunt: 0.05 * hub }),
      ...lathe({ stuff: bullet, line: [[hub, face + 1.6 * ahead], [hub, face + 0.02 * tip]], along: 2 }),
      ...lathe({ stuff: 'dark', line: [[tip + 0.01, face], [tip + 0.01, face - 0.4]], along: 2 }),
      ...lathe({ stuff: ['dark', { glow: 1 }], line: [[tip + 0.02, face - 0.4], [0.5 * hub, face - 0.5]], along: 1 }),
    ],
    rotors: [{
      blades, z,
      blade: [
        ...blade({ stuff: steel, foot: hub - 0.02, tip, z, clockwise, stagger: [24, 42, 53, 60], camber: [40, 24, 14, 8], thick: [0.1, 0.075, 0.055, 0.04], across: 18, along: 16, ...own }),
        ...shelf ? sheet({ stuff: steel, across: 10, along: 6, at: (u, v) => { const a = mix(-half, half, v), r = shelf + 0.016 * tip * Math.sin(TAU * u); return [r * Math.sin(a), r * Math.cos(a), z + tip * (0.03 + 0.035 * Math.cos(TAU * u))]; } }) : [],
      ],
      hub: lathe({ stuff: 'dark', line: [[hub - 0.005, face + 0.01 * tip], [hub, face - 0.3]], along: 1 }),
    }],
  };
};

// Pratt & Whitney JT8D in the pod at the side of the fuselage. The circle that the tips of
// the first fan run in is 1, or 0.51 m.
models.b727 = facts => {
  const face = -1.72, hub = 0.36, paint = ['gloss', { colour: '#aeb0b0', coat: 0.3 }];
  const shell = pod({
    lip: { front: 1.02, throat: 0.945, deep: 0.26, bare: 0.2 }, cowl: { radius: 1.26, length: 1.7 }, face, hub, nose: 0.6, paint,
    cowlSkin(c, { wide, high }) {
      seam(c, [[0, 0.004], [wide, 0.004]], 0.012, 'rgba(0,0,0,0.5)'), rivets(c, [0, 0.035], [wide, 0.035], wide / 130, 0.005);
      c.fillStyle = '#a5181c', c.fillRect(0, 0.16, wide, 0.05);
    },
    wallSkin(c, { wide, high }) {
      for (const k of [0.14, 0.62, 0.9]) seam(c, [[0, k * high], [wide, k * high]], 0.008, 'rgba(0,0,0,0.35)');
    },
  });
  const { parts, rotors } = front(facts, { face, hub, ahead: 0.16, long: 0.46, bulge: 0.95, shelf: 0.7, bullet: ['gloss', { colour: '#a4a8a9', rough: 0.35 }], vane: { stuff: ['titanium', { colour: '#cfd1d1', metal: 0.35 }], chord: [0.2, 0.22, 0.24], stagger: [4, 9, 14], camber: [8, 16, 24], thick: [0.13, 0.115, 0.1] }, blade: { stuff: ['titanium', { colour: '#d3d6d8' }], chord: [0.18, 0.21, 0.235, 0.245] } });
  // Every vane stands on a small foot in the wall.
  const feet = ring(facts.vanes, turn(box({ stuff: ['titanium', { colour: '#a9abab', metal: 0.35, grain: 0 }], size: [0.11, 0.014, 0.3], round: 0.006 }), { to: [0, 0.992, face + 0.17] }));
  return { view: { away: 11, left: 5, below: 1 }, duct: shell.duct, fit: shell.fit, parts: [...shell.parts, ...feet, ...parts], rotors };
};

// A skin over rectangles with round corners, which may turn into circles. Lists run evenly
// from v = 0 to 1: half width, half height, radius of the corners, z, and how round it is all
// in all. Two fifths of the points sit on the corners.
const square = ({ wide, high, corner, z, round = [0, 0], shape = p => p, ...rest }) => {
  const size = [4 * (Math.max(...wide) + Math.max(...high)), Math.abs(z[z.length - 1] - z[0])];
  return sheet({ across: 160, along: 12, size, ...rest, at: (u, v) => {
    const [W, H, r, d, k] = [wide, high, corner, z, round].map(list => spline(list, v)), q = 4 * u, side = Math.min(Math.floor(q), 3), t = q - side, e = clamp((t - 0.3) / 0.4) * TAU / 4;
    const [X, Y] = side % 2 ? [H, W] : [W, H], a = t < 0.3 ? (X - r) * t / 0.3 : X - r + r * Math.sin(e), b = t < 0.3 ? Y : t < 0.7 ? Y - r + r * Math.cos(e) : (Y - r) * (1 - (t - 0.7) / 0.3);
    const [x, y] = [[a, b], [b, -a], [-a, -b], [-b, a]][side];
    return shape([mix(x, W * Math.sin(TAU * u), k), mix(y, W * Math.cos(TAU * u), k), d]);
  } });
};

// Two Rolls-Royce/Snecma Olympus 593 side by side under a wing of Concorde, each at the end of
// a long square intake with ramps in its roof that slow the air at Mach 2. Half the width of one
// intake is 0.64. The one on the left is drawn twice: `twin` says where else.
models.concorde = facts => {
  const face = -4.6, tip = 0.72, hub = 0.27, w = 0.64, h = 0.78, apart = 1.42, mid = apart / 2, bare = ['liner', { colour: '#b4b7b6', rough: 0.45 }], line = 'rgba(0,0,0,0.42)', white = ['gloss', { colour: '#cfd0cc', coat: 0.3 }];
  const raked = ([x, y, z]) => [x, y, z - 0.8 * (0.5 - y / 1.6) * clamp(1 + z / 1.3)];  // the lower lip stands further back
  const ramp = ([y0, z0], [y1, z1]) => sheet({
    stuff: ['liner', { colour: '#b9bcbb', rough: 0.45 }], across: 4, along: 8, size: [2 * w, 1], at: (u, v) => [mix(-w, w, u), mix(y1, y0, v), mix(z1, z0, v)],
    skin(c, { wide, high }) {
      for (const y of [0.03, 0.5, 0.94]) seam(c, [[0, y * high], [wide, y * high]], 0.008, line), rivets(c, [0, (y + 0.03) * high], [wide, (y + 0.03) * high], 0.04, 0.005);
      for (const x of [0.02, 0.33, 0.67, 0.98]) seam(c, [[x * wide, 0], [x * wide, high]], 0.006, line), rivets(c, [(x + 0.015) * wide, 0], [(x + 0.015) * wide, high], 0.06, 0.005);
    },
  });
  const { parts, rotors: [wheel] } = front(facts, { face, tip, hub, ahead: 0.16, long: 0.3, bulge: 0.75, bullet: ['gloss', { colour: '#c4c6c5', rough: 0.35 }], vane: { chord: [0.2, 0.22], stagger: [0, 0], thick: [0.2, 0.18] }, blade: { chord: [0.11, 0.13, 0.145, 0.15] } });
  const twice = parts => parts.map(p => ({ ...p, twin: true }));
  // What is round both of them, whose edges lie so far outside the intakes.
  const shell = ({ out, z, ...rest }) => turn(square({ across: 200, along: 10, wide: out.map(x => mid + w + x), high: out.map(x => h + x), corner: out.map(x => 0.03 + x), z, shape: raked, ...rest }), { to: [mid, 0, 0] });
  return {
    view: { away: 13, left: 5, below: 3, to: [0.7, 0, -0.4] }, fit: [[1.6, 0]], middle: [mid, 0.08, 0], twin: [apart, 0, 0], duct: { mouth: 0.95, wall: 0.985, face: -4.8, hub, nose: 1.2, odd: [tip, 0.85] },
    parts: [
      ...twice([
        ...square({
          stuff: bare, shape: raked, along: 48, wide: [tip, tip, 0.7, w, w, w, w], high: [tip, tip, 0.76, h, h, h, h], corner: [0.6, 0.6, 0.3, 0.06, 0.03, 0.03, 0.03], round: [1, 1, 0.35, 0, 0, 0, 0], z: [0, 1, 2, 3, 4, 5, 6].map(i => mix(face - 0.05, -0.02, i / 6)),
          skin(c, { wide, high }) { for (const y of [0.55, 0.68, 0.8, 0.9]) seam(c, [[0, y * high], [wide, y * high]], 0.008, line), rivets(c, [0, y * high + 0.03], [wide, y * high + 0.03], 0.05, 0.005); },
        }),
        ...square({ stuff: ['steel', { rough: 0.3 }], shape: raked, along: 6, wide: [w, w + 0.005, w + 0.012], high: [h, h + 0.005, h + 0.012], corner: [0.03, 0.032, 0.036], z: [-0.03, 0.004, -0.03] }),
        ...ramp([h, -0.15], [h - 0.3, -1.6]), ...ramp([h - 0.27, -1.8], [h - 0.06, -2.7]), ...parts,
      ]),
      // The wall between them stands forward like a blade.
      ...sheet({ stuff: ['steel', { colour: '#b9bbba', rough: 0.34 }], across: 12, along: 8, size: [0.5, 2 * h], at: (u, v) => { const s = 2 * u - 1; return raked([mid + (mid - w) * s * Math.min(1, 0.12 + Math.abs(s)), mix(h, -h, v), 0.16 - 0.24 * Math.abs(s) ** 1.6]); } }),
      ...shell({ stuff: ['steel', { rough: 0.3 }], out: [0.008, 0.02, 0.045], z: [-0.02, -0.05, -0.17], along: 6 }),
      ...shell({ stuff: white, out: [0.045, 0.1, 0.13, 0.15], z: [-0.17, -0.9, -1.7, -3.4], skin(c, { wide }) { seam(c, [[0, 0.004], [wide, 0.004]], 0.012, 'rgba(0,0,0,0.5)'), rivets(c, [0, 0.04], [wide, 0.04], 0.05, 0.005); } }),
      // The wing above, and in the gap that keeps its slow air out of the intakes what carries them.
      ...sheet({
        stuff: white, across: 40, along: 12, size: [6, 9], at: (u, v) => { const t = 2 * u - 1, x = mix(-3.9, 5.3, v), s = Math.abs(t); return [x, 1.2 + (t < 0 ? 0.17 * s ** 0.4 * (1 - 0.3 * s) : -0.13 * s ** 0.5), 1.7 - 0.3 * x - 5 * s * s]; },
        skin(c, { wide, high }) { for (const x of [0.2, 0.8]) seam(c, [[x * wide, 0], [x * wide, high]], 0.01, 'rgba(0,0,0,0.35)'); for (let y = 0.4; y < high; y += 0.8) seam(c, [[0, y], [wide, y]], 0.007, 'rgba(0,0,0,0.3)'); },
      }),
      ...sheet({ stuff: ['dark', '#3c3f41'], across: 24, along: 1, at: (u, v) => [mix(-0.5, 2 * mid + 0.5, u), mix(1.1, h, v), -0.5 - 1.1 * Math.hypot(0.06, 2.4 * u - 1.2)] }),
    ],
    rotors: [{ ...wheel, hub: twice(wheel.hub) }],
  };
};

// General Electric J79 as it stands in a workshop, on a trolley beside its Starfighter, whose
// own ducts would hide it. The first row of the compressor has a radius of 1.
models.f104 = facts => {
  const face = -0.8, hub = 0.37, cast = ['cast', '#8f918d'], dark = ['cast', '#666967'], olive = ['gloss', { colour: '#4c5039', rough: 0.35 }], black = ['rubber', '#202122'], yellow = ['gloss', { colour: '#c9960f', rough: 0.4 }];
  const { parts, rotors } = front(facts, { face, hub, ahead: 0.22, long: 0.32, bulge: 0.4, bullet: ['gloss', { colour: '#6f7476', rough: 0.35 }], vane: { chord: [0.2, 0.24], stagger: [4, 14], camber: [8, 20], thick: [0.12, 0.1] }, blade: { stuff: 'titanium', chord: [0.2, 0.24, 0.27, 0.28] } });
  const out = (parts, r, z, spin = 0) => turn(turn(parts, { to: [0, r, z] }), { spin });  // sits on the casing
  // A pump or the like, facing you: a can on a flange.
  const pump = (x, y, z, r, long, stuff) => turn([
    ...lathe({ stuff, across: 32, along: 2, line: [[0, long], [0.5 * r, long], [0.62 * r, long - 0.03], [0.65 * r, 0.05], [0.65 * r, 0.05], [r, 0.045], [r, 0.045], [r, 0]] }), ...ring(6, turn(bolt({ r: 0.02, high: 0.02 }), { to: [0, 0.83 * r, 0.045] })),
  ], { to: [x, y, z] });
  const pipe = (stuff, r, ...path) => tube({ stuff, path, r, ends: '', across: 12 });
  return {
    view: { away: 12, left: 5, below: 2, to: [0, 0, -0.5] }, fit: [[1.55, -0.5]], middle: [0, -0.42, 0], duct: { mouth: 0.99, wall: 0.985, face, hub, nose: 0.5 },
    parts: [
      ...lathe({ stuff: ['aluminium', { rough: 0.4 }], along: 8, line: [[1.004, face], [1.002, -0.1], [1.01, -0.03], [1.03, 0]] }),
      ...lathe({ stuff: ['steel', { colour: '#a3a5a4', rough: 0.36, grain: 3 }], along: 3, line: [[1.03, 0], [1.095, 0], [1.095, 0], [1.1, -0.01], [1.1, -0.05], [1.1, -0.05], [1.05, -0.07]] }),
      ...lathe({ stuff: cast, along: 3, line: [[1.05, -0.07], [1.05, -0.9], [1.05, -0.9], [1.2, -0.92], [1.2, -1], [1.1, -1.02], [1.1, -1.8], [1.1, -1.8], [1.28, -1.82], [1.28, -1.9], [1.18, -1.92], [1.2, -3]] }),
      ...ring(40, turn(bolt({ r: 0.013, high: 0.018 }), { to: [0, 1.064, 0] })), ...ring(36, turn(bolt({ r: 0.016, high: 0.02 }), { to: [0, 1.165, -0.93] })), ...parts,
      // The guide vanes are turned by levers, all at once, by a ring.
      ...ring(facts.vanes, [...out(turn(bolt({ stuff: cast, r: 0.04, high: 0.1 }), { tilt: -90 }), 1.04, -0.4), ...out(box({ stuff: 'steel', size: [0.032, 0.02, 0.24], round: 0.005 }), 1.155, -0.48)]),
      ...lathe({ stuff: 'steel', along: 10, line: t => [1.17 + 0.026 * Math.sin(TAU * t), -0.6 + 0.026 * Math.cos(TAU * t)] }),
      // Gears and pumps below, driven by a shaft from the compressor.
      ...turn(box({ stuff: dark, size: [1.2, 0.42, 0.5], round: 0.09 }), { to: [0, -1.38, -1.1] }), ...turn(box({ stuff: cast, size: [0.36, 0.3, 0.5], round: 0.07 }), { to: [0, -1.15, -0.8] }),
      ...pump(-0.38, -1.39, -0.86, 0.19, 0.3, 'steel'), ...pump(0.02, -1.42, -0.86, 0.14, 0.2, cast), ...pump(0.4, -1.38, -0.86, 0.17, 0.26, ['gloss', '#26282a']),
      ...[-1, 1].flatMap(s => [
        ...turn(tube({ stuff: 'steel', path: [[0, 0, 0], [0, 0, -0.7]], r: 0.075, ends: 'flat' }), { to: [1.27 * s, 0.14, -0.7] }), ...pipe('polished', 0.028, [1.27 * s, 0.14, -0.5], [1.27 * s, 0.14, -0.8]),
      ]),
      ...tube({ stuff: olive, r: 0.15, across: 24, path: [0.615, 0.65, 0.685, 0.72].map(k => [1.24 * Math.sin(k * TAU), 1.24 * Math.cos(k * TAU), -1.22]) }),
      ...out(box({ stuff: black, size: [0.36, 0.2, 0.5], round: 0.03 }), 1.25, -1.3, 44), ...out(box({ stuff: cast, size: [0.2, 0.14, 0.4], round: 0.03 }), 1.24, -1.3, 66),
      ...pipe(['steel', { colour: '#b3aa9c', rough: 0.4 }], 0.075, [-0.34, 1.0, -0.36], [-0.36, 1.15, -0.44], [-0.4, 1.23, -0.8], [-0.46, 1.26, -2.4]),
      ...pipe('steel', 0.036, [0.42, -1.36, -0.65], [0.72, -1.26, -0.62], [1.02, -0.88, -0.75], [1.2, -0.45, -1], [1.27, -0.1, -1.4], [1.24, 0.1, -1.8]),
      ...pipe('brass', 0.022, [0.5, -1.5, -0.9], [0.86, -1.2, -0.85], [1.12, -0.82, -0.95], [1.28, -0.4, -1.1], [1.33, 0.3, -1.5], [1.1, 0.75, -1.8]),
      ...pipe('steel', 0.03, [-0.38, -1.5, -0.7], [-0.68, -1.34, -0.68], [-0.98, -0.94, -0.8], [-1.14, -0.62, -0.98], [-1.13, -0.42, -1.4]),
      ...pipe(olive, 0.022, [-0.5, -1.45, -0.86], [-0.85, -1.16, -0.86], [-1.1, -0.82, -1], [-1.22, -0.55, -1.2]),
      ...pipe(black, 0.02, [1.05, 0.66, -0.75], [0.86, 0.88, -0.72], [0.4, 1.17, -0.75], [0, 1.24, -0.75], [-0.3, 1.2, -0.75], [-0.8, 0.95, -0.75], [-1.1, 0.56, -0.8], [-1.24, 0.2, -1]),
      // The trolley it stands on: two arms that hold it by its pins, on a frame with castors.
      ...[-1, 1].flatMap(s => [
        ...pipe(yellow, 0.055, [1.36 * s, 0.14, -0.7], [1.42 * s, -0.8, -0.7], [1.42 * s, -1.84, -0.7]), ...pipe(yellow, 0.04, [1.4 * s, -0.5, -0.7], [1.42 * s, -1.15, -0.2], [1.42 * s, -1.82, 0.3]),
        ...turn(box({ stuff: yellow, size: [0.12, 0.2, 0.2], round: 0.03 }), { to: [1.36 * s, 0.14, -0.7] }), ...turn(box({ stuff: yellow, size: [0.11, 0.13, 3.6], round: 0.025 }), { to: [1.42 * s, -1.84, -1.35] }),
        ...turn([...turn(box({ stuff: 'steel', size: [0.15, 0.2, 0.1], round: 0.02 }), { to: [0, 0.14, 0] }), ...turn(lathe({ stuff: 'rubber', across: 40, line: [[0.05, 0.055], [0.12, 0.055], [0.16, 0.04], [0.17, 0], [0.16, -0.04], [0.12, -0.055], [0.05, -0.055]] }), { yaw: 90 })], { to: [1.42 * s, -2.06, 0.32] }),
      ]),
      ...turn(box({ stuff: yellow, size: [2.95, 0.13, 0.11], round: 0.025 }), { to: [0, -1.84, 0.4] }),
      ...pipe(black, 0.015, [1.0, 0.73, -0.72], [0.84, 0.92, -0.7], [0.4, 1.21, -0.72], [0, 1.28, -0.72], [-0.2, 1.24, -0.8], [-0.3, 1.18, -1.2]),
    ],
    rotors,
  };
};

// General Electric F110 of an F-16, deep in the aircraft at the end of a white duct that leads up to
// it from the mouth under the belly, so that the roof hides part of it. Half the width of the mouth
// is 1, or 0.75 m; the engine is on the axis.
models.f16 = facts => {
  const face = -4.4, tip = 0.62, hub = 0.22, low = -0.5, grey = ['matt', { colour: '#868e92', rough: 0.55, coat: 0.55 }], white = ['gloss', { colour: '#e6e6e2', rough: 0.3 }], line = 'rgba(20,24,26,0.4)';
  const lip = (k, z) => ({ z, y: low - 0.05, wide: 0.97 + k, up: 0.4 + k, down: 0.49 + k, n: 6.5, m: 2.3 });
  const shape = ([x, y, z]) => { const roof = clamp((y - low - 0.16) * 6) * clamp(1.6 + z); return [x, y + 0.05 * x * x * roof, z + 0.2 * roof * clamp(1 + 2 * z)]; };  // the roof follows the round belly above it, and starts before the rest
  const { parts, rotors } = front(facts, { face, tip, hub, ahead: 0.12, long: 0.26, bullet: ['gloss', { colour: '#c4c6c5', rough: 0.35 }], bulge: 0.5, vane: { stuff: ['titanium', { colour: '#e6e8e8', metal: 0.5 }], chord: [0.12, 0.14], stagger: [4, 14], camber: [8, 20], thick: [0.12, 0.1] }, blade: { chord: [0.09, 0.1, 0.115, 0.12] } });
  const body = [[1.75, 0.7, 0.4, 0.5, 0.36], [1.2, 0.74, 0.62, 0.55, 0.42], [0.6, 0.78, 0.86, 0.58, 0.47], [0, 0.8, 1, 0.6, 0.5], [-0.8, 0.8, 1.08, 0.62, 0.51], [-2, 0.8, 1.12, 0.62, 0.52]];  // z, middle, half width, up, down
  return {
    view: { away: 11, left: 7, below: 3.5, to: [0, 0.2, 0] }, fit: [[1.22, 0]], middle: [0.08, -0.06, 0], duct: { mouth: 1.2, wall: 0.985, face: -4.6, hub, nose: 1.2, odd: [tip, 0.3] },
    parts: [
      ...loft({
        stuff: white, across: 128, along: 8, shape, rings: [{ y: 0, z: face - 0.05, wide: tip + 0.004, n: 2 }, { z: face + 0.4, wide: tip + 0.004, n: 2 }, { y: -0.1, z: face + 1.5, wide: 0.68, up: 0.5, down: 0.62, n: 2.4, m: 2.1 }, { y: -0.38, z: -1.4, wide: 0.86, up: 0.42, down: 0.55, n: 3.6, m: 2.2 }, lip(-0.02, -0.4), lip(-0.012, -0.12)],
        skin(c, { wide, high }) { for (const y of [0.3, 0.55, 0.75, 0.9]) seam(c, [[0, y * high], [wide, y * high]], 0.006, 'rgba(0,0,0,0.22)'); },
      }),
      ...loft({ stuff: grey, across: 160, along: 3, shape, rings: [lip(-0.012, -0.12), lip(0, -0.02), lip(0.01, 0), lip(0.022, -0.02), lip(0.07, -0.2), lip(0.13, -0.6), lip(0.2, -2)] }), ...parts,
      // The forward fuselage, shorter than it is: radome, the skin behind it with its strakes, and the
      // canopy; the probe, and the wings.
      ...turn([
        ...loft({ stuff: ['matt', { colour: '#5d6568', rough: 0.55 }], across: 96, along: 6, rings: [{ y: 0.6, z: 3, wide: 0.012, n: 2 }, { z: 2.88, wide: 0.1, up: 0.08, down: 0.075 }, { y: 0.63, z: 2.45, wide: 0.25, up: 0.27, down: 0.22 }, { y: 0.7, z: 1.75, wide: 0.4, up: 0.5, down: 0.36 }] }),
        ...loft({
          stuff: grey, across: 192, along: 6, rings: body.map(([z, y, wide, up, down]) => ({ z, y, wide, up, down, n: 2 })), shape: ([x, y, z]) => [x * (1 + 0.55 * clamp((1 - z) / 2.6) * Math.exp(-(((y - 0.86) / 0.05) ** 2))), y, z],
          skin(c, { wide, high }) {
            for (const y of [0.01, 0.2, 0.42, 0.62]) seam(c, [[0, y * high], [wide, y * high]], 0.007, line), rivets(c, [0, (y + 0.015) * high], [wide, (y + 0.015) * high], 0.05, 0.004);
            for (const x of [0.29, 0.4, 0.6, 0.71]) seam(c, [[x * wide, 0], [x * wide, high]], 0.006, line);
          },
        }),
        ...loft({ stuff: ['glass', { colour: '#4d4630', metal: 0.5, rough: 0.05 }], across: 72, along: 8, rings: [{ y: 1.1, z: 1.6, wide: 0.02, n: 2 }, { y: 1.13, z: 1.35, wide: 0.19, up: 0.15, down: 0.1 }, { y: 1.18, z: 0.8, wide: 0.37, up: 0.4, down: 0.2, n: 2.15 }, { y: 1.22, z: 0.1, wide: 0.45, up: 0.58, down: 0.2, n: 2.25 }, { z: -0.6, wide: 0.47, up: 0.62 }] }),
        ...loft({ stuff: grey, across: 48, along: 4, rings: [{ y: 1.22, z: -0.6, wide: 0.48, up: 0.63, down: 0.2, n: 2.25 }, { z: -0.63, wide: 0.49, up: 0.64 }, { z: -2.4, wide: 0.44, up: 0.56 }] }),
        ...tube({ stuff: ['matt', '#3c4143'], path: [[0, 0.6, 2.95], [0, 0.6, 3.45]], r: 0.012 }),
        ...[-1, 1].flatMap(s => sheet({ stuff: grey, across: 24, along: 6, inside: s > 0, at: (u, v) => { const t = 2 * u - 1, x = mix(0.9, 6, v); return [s * x, 0.86 + 0.05 * Math.sign(t) * Math.sqrt(Math.abs(t)) * (1 - 0.6 * Math.abs(t)), -1.1 - 0.45 * (x - 1) - 1.5 * t * t]; } })),
      ], { to: [0, -0.24, 0] }),
      // The slim wedge in the gap above the mouth that keeps slow air out of it.
      ...sheet({ stuff: ['matt', '#4e5557'], across: 24, along: 1, at: (u, v) => [mix(-0.5, 0.5, u), mix(0.3, low + 0.33, v), -0.3 - 1.8 * Math.hypot(0.05, u - 0.5)] }),
      ...sheet({ stuff: ['dark', '#3a4042'], across: 8, along: 1, at: (u, v) => [mix(-0.8, 0.8, u), mix(0.3, low + 0.36, v), -1.15] }),
    ],
    rotors,
  };
};

// Argus As 014, the pulse jet of the V-1: a tube of sheet steel, and across its front the
// grid whose flaps let air in and no pressure out. Its fairing has a radius of 1.
models.v1 = () => {
  const calm = globalThis.matchMedia?.('(prefers-reduced-motion: reduce)');
  const paint = ['matt', { colour: '#50574c', rough: 0.45, coat: 0.5 }], alloy = ['steel', { colour: '#84877f', metal: 0.7, rough: 0.5, grain: 51.12 }], r = 0.85, deep = -0.2, gap = 0.086, line = 'rgba(0,0,0,0.5)';
  const reach = x => Math.sqrt(Math.max(r * r - x * x, 0)), posts = Array.from({ length: 19 }, (_, i) => (i - 9) * gap);
  const worn = (c, wide, from, to, n, size) => {  // bare metal where hands and trolleys have been
    c.fillStyle = 'rgba(150,152,148,0.75)';
    for (let i = 0; i < n; ++i) { const [a, b, d] = [0.618034, 0.754878, 0.569840].map(k => (i * k + 0.31) % 1); c.beginPath(), c.ellipse(a * wide, mix(from, to, b * b), size * (0.4 + 2 * d * d), size * 0.4 * (0.4 + d), 0, 0, TAU), c.fill(); }
  };
  return {
    // 45 pulses a second run into each other for the eye, but no two are alike.
    get glow() { const t = calm?.matches ? 0 : performance.now() / 1000; return 0.8 * (1 + 0.16 * Math.sin(29 * t) + 0.12 * Math.sin(47.3 * t + 1) + 0.1 * Math.sin(13.1 * t + 2)); },
    view: { away: 12, left: 5, below: 1 }, fit: [[1.3, -0.2]], middle: [0, -0.3, 0],
    parts: [
      ...lathe({
        stuff: paint, across: 160, along: 6, line: [[r, deep - 0.05], [r, -0.12], [0.875, -0.03], [0.905, 0], [0.945, -0.035], [0.985, -0.14], [1, -0.4], [0.98, -1.4], [0.8, -2.6]],
        skin(c, { wide, high }) {
          worn(c, wide, 0.2, 0.33, 420, 0.012);
          for (const y of [0.4, 0.95]) seam(c, [[0, y], [wide, y]], 0.008, line);
          for (let i = 0; i < 24; ++i) screw(c, (i + 0.5) / 24 * wide, 0.365, 0.011);
          seam(c, [[0.62 * wide, 0.4], [0.62 * wide, high]], 0.007, line);
        },
      }),
      ...lathe({ stuff: alloy, along: 2, line: [[r, deep - 0.06], [r - 0.035, deep + 0.02], [r - 0.035, deep + 0.02], [r - 0.01, deep + 0.035], [r + 0.002, deep + 0.03]] }),
      // Posts with a round front, and on each side of a gap a tongue of spring steel.
      ...posts.flatMap(x => sheet({ stuff: ['steel', { colour: '#8d8f8d', rough: 0.4, grain: 31, glow: 0.12 }], across: 10, along: 2, at: (u, v) => [x + 0.016 * Math.sin(TAU * u), mix(1, -1, v) * reach(x), deep - 0.1 + 0.1 * Math.cos(TAU * u)] })),
      ...posts.slice(1).flatMap(x => [-1, 1].flatMap(s => sheet({ stuff: ['steel', { colour: '#dcdedf', metal: 0.25, rough: 0.4, grain: 31, glow: 0.3 }], across: 4, along: 2, inside: s > 0, at: (u, v) => [x - gap / 2 + s * mix(0.5 * gap - 0.01, 0.012, u), mix(1, -1, v) * reach(x - gap / 2), deep - 0.05 - 0.08 * u ** 0.8] }))),
      ...[-0.72, -0.48, -0.24, 0, 0.24, 0.48, 0.72].flatMap(y => [
        ...turn(box({ stuff: alloy, size: [2 * reach(y), 0.045, 0.14], round: 0.018 }), { to: [0, y, deep - 0.05] }), ...[-1, 1].flatMap(s => turn(bolt({ r: 0.014, high: 0.012 }), { to: [s * (reach(y) - 0.06), y, deep + 0.02] })),
      ]),
      // Three nozzles blow the first air through the grid; it comes from a bottle on the ground.
      ...[-0.36, 0, 0.36].flatMap(x => turn([...lathe({ stuff: ['brass', { colour: '#7a6a49', rough: 0.45 }], across: 20, along: 1, line: [[0.013, 0.05], [0.024, 0.05], [0.03, 0.04], [0.03, 0]] }), ...lathe({ stuff: 'soot', across: 16, along: 1, line: [[0, 0.03], [0.013, 0.03], [0.013, 0.03], [0.013, 0.05]] })], { to: [x, -0.028, deep + 0.005] })),
      ...lathe({ stuff: ['ember', { grain: 30 }], along: 6, line: [[0.01, deep - 1.2], [r, deep - 1.2], [r, deep - 1.2], [r, deep - 0.05]] }),
      // The back of the flying bomb it stands on, and the pylon between them.
      ...loft({
        stuff: paint, across: 160, along: 8, rings: [{ y: -2.62, z: 3.7, wide: 0.01, n: 2 }, { z: 3.6, wide: 0.2 }, { z: 3.2, wide: 0.52 }, { y: -2.6, z: 2.4, wide: 0.92 }, { z: 1.6, wide: 1.25 }, { z: 0.6, wide: 1.42 }, { z: -0.6, wide: 1.46 }, { z: -3, wide: 1.4 }],
        skin(c, { wide, high }) { for (const y of [0.35, 0.6, 0.85]) seam(c, [[0, y * high], [wide, y * high]], 0.012, line), rivets(c, [0, (y + 0.012) * high], [wide, (y + 0.012) * high], 0.08, 0.008); },
      }),
      ...sheet({ stuff: paint, across: 24, along: 4, at: (u, v) => { const a = (u - 0.5) * TAU / 2, y = mix(-1.4, -0.9, v), k = 0.1 * (1 + 0.9 * Math.exp((y + 0.99) / 0.07)); return [k * Math.sin(a), y, -0.4 - 0.9 * (1 - Math.cos(a))]; } }),
    ],
  };
};
}

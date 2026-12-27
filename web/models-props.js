// Light aircraft and turboprops: solid models of the Cessna 172, P92, SR22, PC-12, C-130 and Tu-95.
// See "The solid engine" in README.md.
{
const { sheet, loft, lathe, mouth, onto, plate, box, barrel, blade, dome, girth, winged, tube, turn, ring, seam, rivets, screw, mix, clamp, TAU } = shapes;
const gloss = colour => ['gloss', { colour, rough: 0.17 }], white = gloss('#eceae2'), red = '#a5231c', sheetMetal = ['matt', '#55585a'];

// Moves the points of finished parts. A hole does not move with them: leave x and y alone there.
const bent = (parts, move) => parts.map(p => ({ ...p, at: (u, v) => move(p.at(u, v)), ring: undefined, line: undefined }));
// A round hill on the outside, around x and y and its mirror image, that fades out behind z
// and towards the spinner, at the radius `inner`.
const swell = (parts, { x, y, wide, high, much, z, inner }) => bent(parts, p => {
  const near = clamp((Math.hypot(p[0], p[1]) - inner) / 0.16);
  return [p[0], p[1], p[2] + much * Math.exp(-(((Math.abs(p[0]) - x) / wide) ** 2) - ((p[1] - y) / high) ** 2) * clamp((p[2] - z) / 0.4) * near * near * (3 - 2 * near)];
});
// An intake that stands free: its wall, its lip and its outside back to the rings of `end`.
const scoop = ({ x = 0, y = 0, z, wide, high, n = 2.4, lip, deep, taper = 0.8, end, stuff, edge = stuff, lining = 'dark', across = 72, skin }) => {
  const at = (back, out) => ({ x, y, z: z - back * lip, wide: wide + out * lip, up: high + out * lip, n });
  return [
    ...loft({ stuff: lining, across, along: 3, rings: [{ ...at(0, 0), z: z - deep, wide: wide * taper, up: high * taper }, at(1.1, 0)] }),
    ...loft({ stuff: edge, across, along: 4, rings: [at(1.1, 0), at(0.4, 0.12), at(0.05, 0.42), at(0.12, 0.8), at(0.6, 1.1)] }),
    ...plate({ stuff: 'hole', across, ring: { x, y, z: z - deep + 0.01, wide: wide * taper, up: high * taper, n } }),
    ...loft({ stuff, across, along: 5, skin, rings: [at(0.6, 1.1), ...end] }),
  ];
};
// The joint between two parts of a spinner of bare metal.
const groove = (hub, z) => { const out = girth(hub); return lathe({ stuff: 'soot', along: 1, line: [[out(z + 0.004) + 0.002, z + 0.004], [out(z - 0.004) + 0.002, z - 0.004]] }); };
// An exhaust pipe: brown towards its end, soot at the edge, and a weld. It is cut off at a slant.
const pipe = how => tube({
  stuff: ['steel', { colour: '#8f8a83', rough: 0.45, coat: 0.55 }], ends: 'open', slant: 1.1, ...how,
  skin(c, { wide, high }) {
    const heat = c.createLinearGradient(0, 0, 0, high);
    for (const [at, rgb, cover] of [[0, [38, 34, 31], 0.9], [0.07, [70, 62, 56], 0.75], [0.3, [104, 92, 80], 0.6], [1, [120, 106, 90], 0.3]]) heat.addColorStop(at, `rgba(${rgb},${cover})`);
    c.fillStyle = heat, c.fillRect(0, 0, wide, high), seam(c, [[0, 0.62 * high], [wide, 0.62 * high]], 0.014, 'rgba(50,44,38,0.55)');
  },
});
// Behind the intakes of a flat engine: a front cylinder with its fins, plug and lead.
const cylinder = (s, { x = 0.24, y = -0.01, z = -0.72, r = 0.2 } = {}) => [
  ...turn(barrel({ stuff: 'cast', r, high: 0.62, fins: 22, deep: 0.25 * r }), { to: [x * s, y, z], spin: 90 * s }),
  ...tube({ stuff: ['matt', '#20242c'], path: [[0.38, 0.13, 0.22], [0.32, 0.09, 0.26], [0.2, 0.11, 0.22], [0.06, 0.17, 0.1]].map(p => [(x + p[0]) * s, y + p[1], z + p[2]]), r: 0.011 }),
  ...turn(lathe({ stuff: 'steel', across: 12, along: 1, line: [[0, 0.07], [0.018, 0.07], [0.022, 0.06], [0.022, 0]] }), { to: [(x + 0.38) * s, y + 0.11, z + 0.19], tilt: -40 }),
];
// What stands behind the cowling of a light aircraft. `rings`, [z, half width, height], lead
// from its rear edge up over the windscreen to the roof; the glass begins at the height `sill`, ends at
// `top`, and is `wide` there and there, on each side of a post. The wing goes out of the
// picture: y and z of its front edge at the axis, its chord, how thick it is and how much it
// rises outwards. `strut`: the two ends of what holds it.
const ribs = (c, { wide, high }) => {
  for (const x of [0.36, 0.63]) seam(c, [[x * wide, 0], [x * wide, high]], 0.008, 'rgba(0,0,0,0.4)'), rivets(c, [(x - 0.008) * wide, 0], [(x - 0.008) * wide, high], 0.06, 0.006);
  for (let y = 0.2; y < high; y += 0.55) seam(c, [[0, y], [wide, y]], 0.007, 'rgba(0,0,0,0.35)'), rivets(c, [0, y + 0.025], [wide, y + 0.025], 0.06, 0.006);
};
const airframe = ({ stuff, rings, down, n, glass: { sill, top, wide: [low, high], post = 0.03 }, wing: { y, z, chord, thick, rise = 0.02 }, strut }) => [
  ...loft({ stuff, across: 128, along: 6, rings: rings.map(([z, wide, up]) => ({ z, wide, up, down, n })), front(c) {
    for (const s of [-1, 1]) {
      const edge = [[s * post, sill], [s * post, top], [s * high, top - 0.03], [s * low, sill]], line = grow => {
        c.beginPath(), edge.forEach((p, i) => { const q = edge[(i + 1) % 4], from = [mix(p[0], q[0], 0.12), mix(p[1], q[1], 0.12)]; i ? c.lineTo(...from) : c.moveTo(...from), c.lineTo(mix(p[0], q[0], 0.88), mix(p[1], q[1], 0.88)), c.quadraticCurveTo(...q, ...[0, 1].map(k => mix(q[k], edge[(i + 2) % 4][k], 0.12))); }), c.closePath();
      };
      line(), c.save(), c.clip();
      const dim = c.createLinearGradient(0, sill, 0, top);  // the sky in the glass, and behind it the top of the panel and two seats
      [['#20262a', 0], ['#39444a', 0.5], ['#66747c', 1]].forEach(([colour, at]) => dim.addColorStop(at, colour)), c.fillStyle = dim, c.fillRect(-2, sill, 4, 2);
      c.fillStyle = 'rgba(16,18,19,0.8)', c.fillRect(-2, sill, 4, 0.22 * (top - sill)), c.beginPath(), c.ellipse(s * 0.42 * low, sill, 0.17 * low, 0.62 * (top - sill), 0, 0, TAU), c.fill();
      c.restore(), line(), c.lineWidth = 0.022, c.strokeStyle = 'rgba(40,42,42,0.75)', c.stroke();
    }
  } }),
  ...[-1, 1].flatMap(s => sheet({ stuff, across: 28, along: 8, inside: s > 0, size: [2 * chord, 4.2], skin: ribs, at: (u, v) => {
    const t = 2 * u - 1, far = 4.2 * v, h = 2.4 * thick * (Math.sqrt(Math.abs(t)) * 1.22 - 0.35 * t * t - 0.87 * Math.abs(t)) * Math.sign(t);
    return [s * far, y + rise * far + (t > 0 ? h : 0.6 * h), z - chord * t * t];
  } })),
  ...strut ? [-1, 1].flatMap(s => tube({ stuff, path: strut.map(([x, y, z]) => [s * x, y, z]), r: 0.05, squash: 2.2, ends: '' })) : [],
];
// Bands of paint round the end of a blade, from the tip: [how far, colour].
const tip = (...bands) => (c, { wide }) => { let at = 0; for (const [long, colour] of bands) c.fillStyle = colour, c.fillRect(0, at, wide, long), at += long; };
// A row of n fasteners across a skin, `y` from its end.
const screws = (c, from, to, y, n, size = 0.0095) => { for (let i = 0; i < n; ++i) screw(c, mix(from, to, (i + 0.5) / n), y, size); };

// Sheets of not quite the same tone, `along` rows of `round` between the parts from and to of a skin.
const patches = (c, { wide, high }, round, along, from, to, much) => {
  for (let i = 0; i < round * along; ++i) {
    const tone = (0.5 + 0.61803 * i * (1 + 0.37 * i)) % 1 - 0.5, h = (to - from) * high / along;
    c.fillStyle = `rgba(${tone > 0 ? '235,238,240' : '60,64,68'},${much * Math.abs(tone)})`, c.fillRect(i % round * wide / round, from * high + Math.floor(i / round) * h, wide / round, h);
  }
};

// Half the width of the cowling is 1, or 0.55 m.
models.cessna172 = ({ blades, clockwise }) => {
  const cowling = loft({
    stuff: white, cut: true, across: 160, along: 6,
    rings: [
      { z: -0.13, wide: 0.27, up: 0.27, down: 0.27 }, { z: -0.135, wide: 0.36, up: 0.32, down: 0.36, n: 2.1 }, { z: -0.17, wide: 0.62, up: 0.42, down: 0.56, n: 2.2 },
      { z: -0.25, wide: 0.82, up: 0.505, down: 0.68, n: 2.4 }, { z: -0.42, wide: 0.93, up: 0.575, down: 0.765, n: 2.6 }, { z: -0.72, wide: 0.975, up: 0.625, down: 0.815, n: 2.8 },
      { z: -1.2, wide: 0.99, up: 0.68, down: 0.84, n: 2.9 }, { z: -1.8, wide: 1, up: 0.74, down: 0.84, n: 3 },
    ],
    shape: ([x, y, z]) => [x * (1 - 0.13 * clamp(-y / 0.8) ** 1.5), y, z],  // narrower below
    skin(c, { wide, high }) {
      const at = z => high * z, side = [0.25, 0.75].map(u => u * wide);
      c.fillStyle = red, c.fillRect(0, at(0.62), wide, at(0.028)), c.fillRect(0, at(0.665), wide, at(0.01));
      seam(c, [[0, at(0.47)], [wide, at(0.47)]], 0.012), screws(c, 0, wide, at(0.45), 40, 0.013);
      for (const x of side) {
        seam(c, [[x, at(0.33)], [x, high]], 0.009);
        for (let i = 0; i < 9; ++i) screw(c, x - 0.035, at(0.36 + 0.07 * i), 0.012), screw(c, x + 0.035, at(0.36 + 0.07 * i), 0.0095);
      }
    },
  });
  const eyes = [-1, 1].map(s => mouth({ on: cowling, x: 0.575 * s, y: 0.005, wide: 0.285, high: 0.17, n: 3.4, spin: -3 * s, lip: 0.03, proud: 0.05, deep: 0.5, taper: 1.12, stuff: white, lining: sheetMetal }));
  const chin = mouth({ on: cowling, y: -0.5, wide: 0.25, high: 0.095, n: 5, lip: 0.024, proud: 0.05, deep: 0.1, taper: 0.98, stuff: white, lining: ['matt', '#33363a'] });
  const cone = dome({ stuff: white, r: 0.27, long: 0.46, z: -0.08, full: 1.75 });
  return {
    view: { away: 13, left: 6, below: 1, to: [0, 0, -0.5] }, middle: [0, -0.06, -0.2], cuts: [...eyes, chin].map(e => e.hole),
    parts: [
      cowling, ...eyes.map(e => e.parts), chin.parts, cylinder(-1), cylinder(1),
      plate({ stuff: 'soot', ring: { z: -0.95, wide: 0.9, up: 0.5, down: 0.6, n: 3 } }),
      // The air filter, and the exhaust pipe that ends under the belly.
      plate({ stuff: ['matt', '#8d8468'], ring: { y: -0.5, z: onto(cowling, 0, -0.5) - 0.075, wide: 0.25, up: 0.1, n: 6 }, front(c, { wide }) { for (let x = -wide / 2; x < wide / 2; x += 0.016) seam(c, [[x, -1], [x, 1]], 0.006, 'rgba(0,0,0,0.55)'); } }),
      pipe({ path: [[0.3, -0.6, -1.0], [0.31, -0.82, -1.06], [0.32, -1.02, -1.16]], r: 0.06 }),
      airframe({
        stuff: white, glass: { sill: 0.78, top: 1.3, wide: [0.88, 0.74] }, wing: { y: 1.42, z: -2.95, chord: 2.6, thick: 0.17 }, strut: [[0.7, -0.75, -3.2], [4.2, 1.58, -3.4]],
        rings: [[-1.78, 0.99, 0.735], [-1.95, 0.99, 0.79], [-2.35, 0.97, 1.1], [-2.8, 0.93, 1.36], [-3.1, 0.9, 1.42], [-4, 0.9, 1.44]], down: 0.84, n: 3,
      }),
    ].flat(),
    rotors: [{
      blades, z: 0,
      blade: winged(cone, {
        stuff: ['aluminium', { colour: '#7c8083', metal: 0.4, rough: 0.68, coat: 0.7 }], foot: 0.12, tip: 1.75, clockwise, blunt: 0.05, along: 40, middle: 0.4,
        chord: [0.13, 0.17, 0.225, 0.25, 0.25, 0.235, 0.205, 0.16], stagger: [30, 38, 50, 59, 65, 69, 72, 74], camber: [0, 6, 10, 10, 9, 8, 7, 6],
        thick: [0.9, 0.5, 0.2, 0.13, 0.1, 0.08, 0.07, 0.06], round: [1, 0.6, 0.1, 0, 0, 0, 0, 0], skin: tip([0.13, '#f4f2ea'], [0.05, red]),
      }),
      hub: [...cone, ...lathe({ stuff: 'aluminium', line: [[0.27, -0.08], [0.275, -0.085], [0.275, -0.085], [0.27, -0.12]], along: 1 })],
      paint(c) { c.lineWidth = 0.022, c.strokeStyle = red, c.beginPath(), c.arc(0, 0, 0.215, 0, TAU), c.stroke(); },
    }],
  };
};

// Half the width of the cowling is 1, or 0.5 m.
models.rotax912 = ({ blades, clockwise }) => {
  const blue = '#2f5d8a', line = '#c8141a';
  const cowling = loft({
    stuff: white, cut: true, across: 160, along: 6,
    rings: [
      { z: -0.12, wide: 0.24 }, { z: -0.125, wide: 0.3, up: 0.28, down: 0.3 }, { z: -0.16, wide: 0.5, up: 0.36, down: 0.46, n: 2.2 }, { z: -0.25, wide: 0.69, up: 0.42, down: 0.6, n: 2.3 },
      { z: -0.45, wide: 0.83, up: 0.48, down: 0.74, n: 2.4 }, { z: -0.85, wide: 0.93, up: 0.54, down: 0.84, n: 2.5 }, { z: -1.7, wide: 1, up: 0.62, down: 0.9, n: 2.6 },
    ],
    skin(c, { wide, high }) {
      c.fillStyle = blue, c.fillRect(0.31 * wide, 0, 0.38 * wide, high), c.fillStyle = line;
      for (const x of [0.297, 0.693]) c.fillRect(x * wide, 0, 0.01 * wide, high);
      for (const x of [0.25 * wide, 0.75 * wide]) { seam(c, [[x, 0.2 * high], [x, high]], 0.008); for (let i = 0; i < 6; ++i) screw(c, x + 0.03, (0.25 + 0.12 * i) * high, 0.012); }
      seam(c, [[0, 0.5 * high], [wide, 0.5 * high]], 0.011), screws(c, 0, wide, 0.475 * high, 32, 0.012);
    },
  });
  const nostrils = [-1, 1].map(s => mouth({ on: cowling, x: 0.45 * s, y: 0, wide: 0.15, high: 0.105, n: 2.5, spin: 4 * s, lip: 0.024, proud: 0.05, deep: 0.5, taper: 1.2, stuff: white, lining: sheetMetal }));
  const jaw = mouth({ on: cowling, y: -0.47, wide: 0.34, high: 0.1, n: 4, lip: 0.028, proud: 0.12, deep: 0.16, taper: 1, stuff: gloss(blue), lining: ['matt', '#33363a'] });
  const cone = dome({ stuff: white, r: 0.235, long: 0.42, z: -0.09, full: 1.7 });
  return {
    view: { away: 13, left: 6, below: 1, to: [0, 0, -0.5] }, middle: [0, -0.1, -0.2], cuts: [...nostrils, jaw].map(e => e.hole),
    parts: [
      cowling, ...nostrils.map(e => e.parts), jaw.parts, cylinder(-1, { x: 0.14, y: -0.03, z: -0.75, r: 0.17 }), cylinder(1, { x: 0.14, y: -0.03, z: -0.75, r: 0.17 }),
      plate({ stuff: 'soot', ring: { z: -1, wide: 0.9, up: 0.5, down: 0.7, n: 3 } }),
      // The radiator: flat pipes across, and between them folded sheet, too fine to see.
      plate({ stuff: ['matt', '#4a4d50'], ring: { y: -0.47, z: onto(cowling, 0, -0.47) - 0.14, wide: 0.36, up: 0.12, n: 6 }, front(c, { wide }) { for (let y = -0.6; y < -0.34; y += 0.026) c.fillStyle = '#8f9396', c.fillRect(-wide, y, 2 * wide, 0.007); for (let x = -0.4; x < 0.4; x += 0.0085) seam(c, [[x, -1], [x, 1]], 0.003, 'rgba(0,0,0,0.5)'); } }),
      pipe({ path: [[0.22, -0.7, -1.0], [0.24, -0.9, -1.05], [0.25, -1.08, -1.14]], r: 0.055 }),
      airframe({
        stuff: white, glass: { sill: 0.66, top: 1.2, wide: [0.9, 0.7], post: 0.02 }, wing: { y: 1.35, z: -2.5, chord: 2.4, thick: 0.15 }, strut: [[0.7, -0.85, -2.7], [4.2, 1.48, -2.9]],
        rings: [[-1.68, 0.99, 0.615], [-1.82, 0.99, 0.7], [-2.15, 0.98, 1], [-2.5, 0.92, 1.27], [-2.8, 0.88, 1.34], [-3.6, 0.88, 1.36]], down: 0.9, n: 2.7,
      }),
    ].flat(),
    rotors: [{
      blades, z: 0,
      blade: winged(cone, {
        stuff: ['composite', { colour: '#222426', rough: 0.72, coat: 0.7 }], foot: 0.12, tip: 1.73, clockwise, blunt: 0.03, along: 36,
        chord: [0.1, 0.13, 0.19, 0.215, 0.21, 0.19, 0.165, 0.14], stagger: [32, 40, 52, 61, 67, 71, 74, 76], camber: [0, 5, 8, 8, 8, 7, 6, 5],
        thick: [0.9, 0.55, 0.22, 0.15, 0.12, 0.1, 0.09, 0.08], round: [1, 0.6, 0.1, 0, 0, 0, 0, 0], skin: tip([0.1, '#c8141a'], [0.08, '#f4f2ea'], [0.03, '#c8141a']),
      }),
      hub: [...cone, ...lathe({ stuff: 'aluminium', line: [[0.235, -0.09], [0.24, -0.095], [0.24, -0.095], [0.23, -0.12]], along: 1 })],
      paint(c) { c.lineWidth = 0.03, c.strokeStyle = blue, c.beginPath(), c.arc(0, 0, 0.19, 0, TAU), c.stroke(); },
    }],
  };
};

// Half the width of the cowling is 1, or 0.58 m.
models.sr22 = ({ blades, clockwise }) => {
  const cheeks = { x: 0.6, y: 0.02, wide: 0.3, high: 0.23, much: 0.22, z: -0.85, inner: 0.34 };
  const cowling = loft({
    stuff: white, cut: true, across: 160, along: 7,
    rings: [
      { z: -0.14, wide: 0.336 }, { z: -0.145, wide: 0.4, up: 0.37, down: 0.4 }, { z: -0.2, wide: 0.6, up: 0.43, down: 0.56, n: 2.1 }, { z: -0.32, wide: 0.78, up: 0.5, down: 0.72, n: 2.2 },
      { z: -0.55, wide: 0.9, up: 0.565, down: 0.85, n: 2.3 }, { z: -0.95, wide: 0.97, up: 0.63, down: 0.95, n: 2.4 }, { z: -1.9, wide: 1, up: 0.72, down: 1, n: 2.5 },
    ],
    skin(c, { wide, high }) {
      for (const x of [0.25 * wide, 0.75 * wide]) seam(c, [[x, 0.42 * high], [x, high]], 0.008);
      seam(c, [[0, 0.62 * high], [wide, 0.62 * high]], 0.011), screws(c, 0, wide, 0.6 * high, 40, 0.012);
    },
  });
  const eyes = [-1, 1].map(s => mouth({ on: cowling, x: 0.6 * s, y: 0.02, wide: 0.205, high: 0.16, n: 2.4, lip: 0.032, proud: 0.05, deep: 0.55, taper: 1.1, stuff: white, lining: ['matt', '#77797a'] }));
  const lamp = mouth({ on: cowling, y: -0.57, wide: 0.19, high: 0.085, n: 3, lip: 0.014, proud: 0.05, deep: 0.13, taper: 0.9, stuff: white, lining: ['matt', '#b9bab8'] });
  const cone = dome({ stuff: 'polished', r: 0.32, long: 0.68, z: -0.09, full: 1.5 });
  const back = onto(cowling, 0, -0.57) - 0.09;
  return {
    view: { away: 13, left: 6, below: 1, to: [0, 0, -0.5] }, middle: [0, -0.12, -0.1], cuts: [...eyes, lamp].map(e => e.hole),
    parts: [
      ...[cowling, ...eyes.map(e => e.parts)].map(p => swell(p, cheeks)), lamp.parts, cylinder(-1, { z: -0.7 }), cylinder(1, { z: -0.7 }),
      plate({ stuff: 'soot', ring: { z: -1, wide: 0.9, up: 0.5, down: 0.7, n: 3 } }),
      ...lathe({ stuff: ['matt', '#8a8d8e'], along: 1, line: [[0.2, -0.15], [0.42, -0.155]] }),
      // Landing lights in the chin.
      plate({ stuff: ['matt', '#b9bab8'], ring: { y: -0.57, z: back - 0.02, wide: 0.19, up: 0.085, n: 3 } }),
      ...[-1, 1].map(s => turn([...lathe({ stuff: 'polished', across: 32, line: [[0.07, 0.04], [0.074, 0.044], [0.078, 0.04], [0.078, 0]] }), ...lathe({ stuff: 'polished', across: 32, line: [[0.012, -0.03], [0.04, -0.01], [0.07, 0.04]] }), ...turn(lathe({ stuff: ['gloss', '#fffbe8'], across: 12, line: [[0, 0.02], [0.014, 0.01], [0.016, -0.03]] }), {})], { to: [0.088 * s, -0.57, back] })),
      ...[-1, 1].map(s => pipe({ path: [[0.5 * s, -0.7, -0.95], [0.52 * s, -0.94, -1.01], [0.54 * s, -1.12, -1.12]], r: 0.055 })),
      airframe({
        stuff: white, glass: { sill: 0.77, top: 1.24, wide: [0.86, 0.62], post: 0.015 }, wing: { y: -0.78, z: -3, chord: 2.3, thick: 0.19, rise: 0.09 },
        rings: [[-1.88, 0.99, 0.715], [-2.05, 0.99, 0.78], [-2.5, 0.98, 1.05], [-3, 0.94, 1.27], [-3.4, 0.9, 1.35], [-4.2, 0.9, 1.36]], down: 1, n: 2.5,
      }),
    ].flat(),
    rotors: [{
      blades, z: 0.15,
      blade: winged(cone, {
        stuff: ['composite', { colour: '#1d2022', rough: 0.72, coat: 0.7 }], foot: 0.15, tip: 1.71, z: 0.15, clockwise, blunt: 0.04, along: 40,
        chord: [0.12, 0.16, 0.235, 0.27, 0.275, 0.255, 0.215, 0.15], stagger: [30, 38, 50, 59, 65, 69, 72, 74], camber: [0, 6, 10, 10, 9, 8, 7, 6], lean: [0, -0.02, -0.03, -0.03, -0.02, -0.005, 0.015, 0.045],
        thick: [0.9, 0.5, 0.2, 0.13, 0.1, 0.08, 0.07, 0.06], round: [1, 0.6, 0.1, 0, 0, 0, 0, 0],
        skin(c, { wide, high }) {  // nickel along the front edge, against stones
          c.fillStyle = '#74777a', c.fillRect(0.4 * wide, 0, 0.2 * wide, 0.8 * high), tip([0.1, '#f4f2ea'], [0.05, '#1d2022'], [0.05, '#f4f2ea'])(c, { wide });
        },
      }),
      hub: [...cone, ...lathe({ stuff: ['matt', '#5d6062'], line: [[0.32, -0.09], [0.31, -0.14]], along: 1 })],
    }],
  };
};

// 1 is 0.62 m.
models.pc12 = ({ blades, clockwise }) => {
  const smile = bow => p => [p[0], p[1] + bow * p[0] ** 2, p[2]], silver = '#8d9396';
  const cowling = loft({
    stuff: white, across: 160, along: 6,
    rings: [
      { z: -0.14, wide: 0.37 }, { z: -0.145, wide: 0.41 }, { z: -0.2, wide: 0.45, up: 0.44, down: 0.45 }, { z: -0.6, wide: 0.62, up: 0.54, down: 0.66 }, { z: -1.1, wide: 0.8, up: 0.65, down: 0.86, n: 2.1 },
      { z: -1.9, wide: 0.98, up: 0.8, down: 1, n: 2.2 }, { z: -3, wide: 1.12, up: 0.93, down: 1.08, n: 2.4 },
    ],
    skin(c, { wide, high }) {
      c.fillStyle = silver, c.fillRect(0.33 * wide, 0, 0.34 * wide, high), c.fillStyle = red;
      for (const x of [0.317, 0.67]) c.fillRect(x * wide, 0, 0.013 * wide, high);
      seam(c, [[0, 0.3 * high], [wide, 0.3 * high]], 0.008), seam(c, [[0, 0.72 * high], [wide, 0.72 * high]], 0.008), screws(c, 0, wide, 0.7 * high, 52);
      for (const x of [0.2, 0.8]) seam(c, [[x * wide, 0.3 * high], [x * wide, high]], 0.008);
    },
  });
  const chin = bent(scoop({ y: -0.56, z: -0.16, wide: 0.42, high: 0.13, n: 2.3, lip: 0.055, deep: 0.8, taper: 0.7, stuff: gloss(silver), edge: 'polished', lining: ['matt', '#3a3d40'], across: 96, end: [{ y: -0.6, z: -0.5, wide: 0.55, up: 0.24, n: 2.2 }, { y: -0.62, z: -1.1, wide: 0.7, up: 0.36 }, { z: -2.2, wide: 0.8, up: 0.42 }] }), smile(0.95));
  const cone = dome({ stuff: 'polished', r: 0.38, long: 0.86, z: -0.12, full: 1.55 });
  const stack = s => [
    ...pipe({ path: [[0.3 * s, 0.1, -0.72], [0.56 * s, 0.1, -0.74], [0.78 * s, 0.1, -0.8], [0.95 * s, 0.09, -0.9], [1.1 * s, 0.08, -1.05]], r: [0.1, 0.1, 0.108, 0.112, 0.112], squash: 1.25, slant: 1.7, across: 32, along: 8 }),
    // The hump of the cowling it comes out of.
    ...tube({ stuff: white, path: [[0.1 * s, 0.1, -0.8], [0.4 * s, 0.1, -0.78], [0.55 * s, 0.1, -0.75], [0.585 * s, 0.1, -0.75]], r: [0.3, 0.21, 0.128, 0.112], squash: 1.25, across: 40, along: 8, ends: '' }),
  ];
  return {
    view: { away: 15, left: 6, below: 1, to: [0, 0, -0.8] }, middle: [0, -0.06, -0.3],
    parts: [...cowling, ...chin, ...plate({ stuff: 'hole', ring: { y: -0.45, z: -0.85, wide: 0.4, up: 0.2 } }), ...stack(-1), ...stack(1)],
    rotors: [{
      blades, z: 0,
      blade: winged(cone, {
        stuff: ['matt', { colour: '#4c5053', rough: 0.68, coat: 0.7 }], foot: 0.18, tip: 2.15, clockwise, blunt: 0.05, along: 40, middle: 0.42,
        chord: [0.16, 0.2, 0.33, 0.4, 0.41, 0.4, 0.37, 0.29], stagger: [28, 36, 48, 57, 63, 67, 70, 72], camber: [0, 6, 10, 10, 9, 8, 7, 6],
        thick: [0.9, 0.6, 0.2, 0.12, 0.09, 0.07, 0.06, 0.05], round: [1, 0.7, 0.1, 0, 0, 0, 0, 0], skin: tip([0.12, '#f4f2ea'], [0.07, red], [0.07, '#f4f2ea']),
      }),
      hub: [...cone, ...lathe({ stuff: 'aluminium', line: [[0.38, -0.12], [0.385, -0.125], [0.385, -0.125], [0.38, -0.16]], along: 1 })],
    }],
  };
};

// 1 is 0.75 m.
models.c130 = ({ blades, clockwise }) => {
  const grey = ['matt', { colour: '#7d8482', rough: 0.42 }];
  const nacelle = loft({
    stuff: grey, cut: true, across: 176, along: 6,
    rings: [
      { y: -0.44, z: -0.3, wide: 0.02, up: 0.5, n: 2.4 }, { z: -0.3, wide: 0.48, up: 1 }, { z: -0.31, wide: 0.52, up: 1.045 }, { z: -0.36, wide: 0.57, up: 1.095 },
      { z: -0.6, wide: 0.65, up: 1.17, n: 2.5 }, { z: -0.95, wide: 0.7, up: 1.23, n: 2.6 }, { z: -3, wide: 0.74, up: 1.25, n: 2.6 },
    ],
    skin(c, { wide, high }) {
      patches(c, { wide, high }, 9, 3, 0.36, 1, 0.14);
      for (const k of [0.36, 0.55, 0.78]) seam(c, [[0, k * high], [wide, k * high]], 0.009), rivets(c, [0, (k - 0.015) * high], [wide, (k - 0.015) * high], 0.05, 0.005);
      for (const x of [0.16, 0.36, 0.64, 0.84]) seam(c, [[x * wide, 0.36 * high], [x * wide, high]], 0.009);
    },
  });
  const jaw = mouth({ on: nacelle, y: -0.9, wide: 0.43, high: 0.48, n: 2.5, lip: 0.05, proud: 0.05, deep: 0.8, taper: 0.8, stuff: grey, lining: ['matt', '#a3a9a6'] });
  const cooler = bent(scoop({ y: -1.62, z: -0.42, wide: 0.36, high: 0.06, n: 2.6, lip: 0.035, deep: 0.4, stuff: grey, end: [{ z: -0.8, wide: 0.5, up: 0.12 }, { y: -1.55, z: -1.6, wide: 0.6, up: 0.16 }] }), p => [p[0], p[1] + 0.55 * p[0] ** 2, p[2]]);
  const cone = dome({ stuff: ['matt', { colour: '#4a4f4e', rough: 0.34 }], r: 0.56, long: 1.05, z: -0.2, full: 1.55 });
  return {
    view: { away: 15, left: 6, below: 1, to: [0, 0, -0.8] }, middle: [0, -0.4, -0.3], fit: [[1.36, -0.9]], cuts: [jaw.hole],
    parts: [
      ...nacelle, ...jaw.parts, ...cooler,
      ...lathe({ stuff: grey, line: [[0.5, -0.22], [0.62, -0.22], [0.66, -0.26], [0.66, -0.26], [0.66, -1.3]] }),
      // At the end of the duct the struts and the first vanes of the engine.
      ...plate({ stuff: ['matt', '#565b5a'], ring: { y: -0.88, z: -1.3, wide: 0.5, up: 0.5 } }),
      ...turn([...ring(24, blade({ stuff: ['matt', '#8d9290'], foot: 0.12, tip: 0.36, clockwise, chord: [0.07, 0.09], stagger: [25, 35], thick: [0.12, 0.1], across: 8, along: 2 })), ...ring(4, box({ stuff: grey, size: [0.05, 0.4, 0.1] }).map(p => ({ ...p, at: (u, v) => { const [x, y, z] = p.at(u, v); return [x, y + 0.27, z + 0.1]; } }))), ...dome({ stuff: grey, r: 0.13, long: 0.12, z: 0, full: 2 })], { to: [0, -0.9, -1.12] }),
    ],
    rotors: [{
      blades, z: 0.06,
      blade: winged(cone, {
        stuff: ['matt', { colour: '#33383a', rough: 0.72, coat: 0.7 }], foot: 0.4, tip: 2.75, z: 0.06, clockwise, blunt: 0.012, along: 40, middle: 0.42,
        chord: [0.5, 0.6, 0.65, 0.67, 0.68, 0.68, 0.67, 0.66], stagger: [40, 45, 52, 58, 63, 67, 70, 72], camber: [2, 6, 9, 9, 8, 7, 6, 5],
        thick: [0.4, 0.34, 0.2, 0.12, 0.08, 0.06, 0.05, 0.04], round: [0.4, 0.15, 0, 0, 0, 0, 0, 0], skin: tip([0.14, '#e9b90c']),
      }),
      hub: [...cone, ...lathe({ stuff: 'hole', line: [[0, 0.856], [0.045, 0.85]] }), ...lathe({ stuff: 'steel', line: [[0.044, 0.852], [0.05, 0.862], [0.058, 0.85]] })],  // air to cool the hub goes in at the tip
      paint(c) { for (const [r, w] of [[0.36, 0.006], [0.505, 0.008]]) c.lineWidth = w, c.strokeStyle = 'rgba(0,0,0,0.6)', c.beginPath(), c.arc(0, 0, r, 0, TAU), c.stroke(); },
    }],
  };
};

// 1 is 0.75 m.
models.tu95 = ({ blades, clockwise }) => {
  const bare = ['aluminium', { colour: '#b9bdbf', rough: 0.42 }];
  const pear = ([x, y, z]) => { const k = clamp((-0.2 - z - 1.6) / 1.6), low = clamp(-y / 1.1); return [x * (1 + 0.2 * k * low), y * (1 - 0.02 * k), z]; };
  const nacelle = lathe({
    stuff: bare, across: 144, along: 6, shape: pear, line: [[0.82, -1.68], [0.835, -1.62], [0.87, -1.6], [0.92, -1.63], [0.98, -1.75], [1.04, -2], [1.1, -2.5], [1.14, -3.4], [1.15, -5]],
    skin(c, { wide, high }) {
      patches(c, { wide, high }, 11, 4, 0, 1, 0.13);
      for (const k of [0.25, 0.5, 0.75]) seam(c, [[0, k * high], [wide, k * high]], 0.009), rivets(c, [0, k * high - 0.03], [wide, k * high - 0.03], 0.05, 0.005);
      for (const x of [0.12, 0.37, 0.63, 0.88]) seam(c, [[x * wide, 0.25 * high], [x * wide, high]], 0.009);
    },
  });
  // The spinner is in two parts, for the two propellers, with a gap between them.
  const cone = dome({ stuff: bare, r: 0.6, long: 1.5, z: -0.36, full: 1.65 }), drum = lathe({ stuff: bare, line: [[0.6, -0.47], [0.645, -0.485], [0.675, -0.54], [0.695, -0.7], [0.7, -1.1], [0.69, -1.55]] });
  const one = (clockwise, z, hub) => winged(hub, {
    stuff: ['matt', { colour: '#2f3335', rough: 0.72, coat: 0.7 }], foot: 0.45, tip: 3.73, z, clockwise, blunt: 0.025, along: 40, middle: 0.42,
    chord: [0.3, 0.38, 0.48, 0.52, 0.52, 0.5, 0.47, 0.42], stagger: [34, 42, 51, 58, 63, 67, 70, 72], camber: [2, 6, 9, 9, 8, 7, 6, 5],
    thick: [0.5, 0.36, 0.2, 0.12, 0.08, 0.06, 0.05, 0.04], round: [0.6, 0.2, 0, 0, 0, 0, 0, 0], skin: tip([0.2, '#e9b90c']),
  });
  return {
    view: { away: 17, left: 6, below: 1, to: [0, 0, -1.4] }, middle: [0, -0.06, -1.2], fit: [[1.42, -2.5]],
    parts: [
      ...nacelle,
      ...lathe({ stuff: ['matt', '#6d7173'], line: [[0.78, -2.6], [0.8, -2], [0.82, -1.68]] }), ...plate({ stuff: 'soot', ring: { z: -2.6, wide: 1, up: 1 } }),
      ...ring(16, blade({ stuff: ['matt', '#7d8183'], foot: 0.5, tip: 0.84, z: -2, clockwise, chord: [0.2, 0.2], stagger: [4, 4], thick: [0.14, 0.14], across: 10, along: 2 })),
      ...lathe({ stuff: ['matt', '#5a5e60'], line: [[0.66, -1.58], [0.68, -1.62], [0.6, -2.6]] }),
      ...scoop({ y: -1.05, z: -2, wide: 0.36, high: 0.16, n: 3, lip: 0.03, deep: 0.5, stuff: bare, end: [{ y: -1, z: -2.6, wide: 0.44, up: 0.24 }, { y: -0.9, z: -4, wide: 0.5, up: 0.3 }] }),
    ],
    rotors: [
      { blades, z: 0, blade: one(clockwise, 0, cone), hub: [...cone, ...groove(cone, -0.2), ...groove(cone, 0.62), ...lathe({ stuff: 'soot', along: 1, line: [[0.598, -0.36], [0.55, -0.37], [0.55, -0.37], [0.55, -0.5]] })] },
      { blades, z: -1.13, against: true, blade: one(!clockwise, -1.13, drum), hub: drum },
    ],
  };
};
}

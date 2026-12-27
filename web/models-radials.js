// Radials, warbirds and the Huey: their solid models. See "The solid engine" in README.md.
{
const { loft, lathe, blade, dome, winged, mouth, onto, plate, box, ball, tube, turn, ring, mirrored, bolt, seam, rivets, patch, mix, clamp, TAU } = shapes;
const fins = (name, colour, n, more = {}) => [name, { colour, grain: 50 + n / 100, ...more }], used = (name, colour, more = {}) => [name, { colour, grain: 51.3, ...more }];
const upright = (parts, to = [0, 0, 0]) => turn(parts, { tilt: -90, to });
// A ring of round wire.
const hoop = ({ r, z, wire, ...rest }) => lathe({ along: 10, ...rest, line: t => [r - wire * Math.cos(TAU * t), z + wire * Math.sin(TAU * t)] });
const wire = (stuff, r, path, more = {}) => tube({ stuff, r, path, across: 8, along: 3, ends: '', ...more });
// Marks that come n times round a hub, and a nut on its washer, as paint: near the axis that is
// sharper than a solid one. Its light is that of the place where the propeller comes to rest.
const around = (c, n, draw) => { for (let i = 0; i < n; ++i) c.save(), c.rotate(-i / n * TAU), draw(), c.restore(); };
const nut = (c, x, y, r) => {
  c.beginPath(), c.arc(x, y, 1.45 * r, 0, TAU), c.fillStyle = '#6d6e6c', c.fill(), c.lineWidth = 0.14 * r, c.strokeStyle = 'rgba(0,0,0,0.6)', c.stroke();
  c.beginPath();
  for (let i = 0; i < 6; ++i) c.lineTo(x + r * Math.sin(i * TAU / 6), y + r * Math.cos(i * TAU / 6));
  c.closePath(), c.fillStyle = '#c4c4c0', c.fill(), c.stroke(), c.beginPath(), c.arc(x, y, 0.5 * r, 0, TAU), c.fillStyle = '#8d8d8a', c.fill(), c.stroke();
};
// Half the hub of a propeller whose pitch changes: the sleeve that holds one blade.
const sleeve = ({ stuff, r, foot, high, z }) => upright(lathe({ stuff, across: 28, along: 3, line: [[0.6 * r, high], [0.96 * r, high - 0.02 * r], [r, high - 0.15 * r], [r, high - 0.6 * r], [r, high - 0.6 * r], [0.88 * r, high - 0.64 * r], [0.9 * r, 0.55 * high], [r, foot]] }), [0, 0, z]);

// A cylinder of a radial engine as you see it from the front: the barrel, the head, two
// rocker boxes, their push rods, and a plug with its lead. Its axis lies at depth z, `foot`
// and `top` are radii, `from` is how far before its axis the push rods start.
const pot = ({ z, foot, top, r, head, barrel, crown, boxes = 'cast', rods, lead, from = 0, across = 20 }) => {
  const high = top - foot, seat = foot + 0.46 * high, roof = top - 0.13 * high, x = 0.7 * head;
  return [
    ...upright(lathe({ stuff: barrel, across, along: 3, line: [[r, seat], [r, foot + 0.08 * high]] }), [0, 0, z]),
    ...upright(lathe({ stuff: 'steel', across, along: 1, line: [[0.8 * r, foot + 0.12 * high], [0.8 * r, foot + 0.05 * high], [1.08 * r, foot + 0.05 * high], [1.08 * r, foot]] }), [0, 0, z]),
    ...upright(lathe({ stuff: crown, across, along: 3, line: [[0.05 * r, roof], [0.55 * head, roof - 0.02 * high], [0.9 * head, roof - 0.1 * high], [head, roof - 0.21 * high], [head, seat + 0.05 * high], [0.9 * head, seat - 0.02 * high]] }), [0, 0, z]),
    ...[-1, 1].flatMap(s => [
      ...turn(box({ stuff: boxes, across, size: [0.74 * head, 0.24 * high, 0.95 * head], round: 0.16 * head }), { spin: 22 * s, to: [0.68 * head * s, roof, z + 0.2 * head] }),
      ...turn(box({ stuff: boxes, across, size: [0.86 * head, 0.05 * high, 1.08 * head], round: 0.07 * head }), { spin: 22 * s, to: [0.76 * head * s, roof + 0.115 * high, z + 0.2 * head] }),
      ...rods ? wire(rods, 0.0165, [[x * s, roof, z + 0.56 * head], [mix(x, 0.4 * r, 0.5) * s, mix(roof, foot, 0.5), z + mix(1.1 * head, from, 0.5)], [0.4 * r * s, foot - 0.01, z + from]], { along: 2 }) : [],
      ...rods ? wire(boxes, 0.027, [0.02, 0.2].map(t => [mix(x, 0.4 * r, 0.5 * t) * s, mix(roof, foot, 0.5 * t), z + mix(0.56 * head, mix(1.1 * head, from, 0.5), t)]), { across: 12, along: 1, ends: 'flat' }) : [],
      ...rods ? wire('rubber', 0.021, [[mix(x, 0.4 * r, 0.9) * s, mix(roof, foot, 0.9), z + mix(1.1 * head, from, 0.9)], [0.4 * r * s, foot - 0.01, z + from]], { along: 1 }) : [],
    ]),
    ...lead ? [
      ...wire('brass', 0.016, [[0, seat + 0.17 * high, z + 0.9 * head], [0, seat + 0.17 * high, z + 1.2 * head]], { ends: 'round', along: 1 }),
      ...wire(used('matt', '#7b7a74', { rough: 0.35, metal: 0.6 }), 0.009, [[0, seat + 0.18 * high, z + 1.16 * head], [0.008, seat + 0.1 * high, z + 1.38 * head], [0.02, foot + 0.2 * high, z + mix(1.38 * head, lead, 0.6)], [0.03, foot + 0.02, z + lead]]),
    ] : [],
  ];
};

// Pratt & Whitney R-985 in the round cowling of a Beaver, whose radius is 1, taken as 0.62 m.
models.beaver = ({ blades, clockwise }) => {
  const yellow = ['gloss', { colour: '#cf900d', rough: 0.17 }], grey = used('matt', '#767f81', { rough: 0.4 }), z = -0.5, s = clockwise ? 1 : -1;
  const cylinder = pot({ z, foot: 0.35, top: 0.865, r: 0.122, head: 0.15, from: 0.19, lead: 0.24, barrel: fins('iron', '#6d6b66', 34), crown: fins('cast', '#c2c1bb', 22), boxes: used('cast', '#a2a4a3'), rods: used('aluminium', '#d3d4d2') });
  return {
    view: { away: 12, left: 5, below: 1, to: [0, 0, -0.4] }, middle: [0, 0, -0.1],
    parts: [
      lathe({ stuff: used('matt', '#77756a'), across: 128, line: [[0.94, -1.15], [0.94, -0.5], [0.88, -0.24], [0.805, -0.13]] }),
      lathe({
        stuff: yellow, across: 160, line: [[0.805, -0.13], [0.8, -0.08], [0.812, -0.028], [0.838, -0.002], [0.872, -0.014], [0.92, -0.07], [0.962, -0.18], [0.99, -0.36], [1, -0.6], [1, -0.85], [0.985, -1.2]],
        skin(c, { wide, high }) {
          seam(c, [[0, 0.56 * high], [wide, 0.56 * high]], 0.008), rivets(c, [0, 0.535 * high], [wide, 0.535 * high], wide / 60, 0.007), rivets(c, [0, 0.585 * high], [wide, 0.585 * high], wide / 60, 0.007);
          for (const a of [0.06, 0.39, 0.73]) seam(c, [[a * wide, 0.56 * high], [a * wide, high]], 0.008);
        },
      }),
      plate({ stuff: 'soot', ring: { z: -1.1, wide: 0.95, up: 0.95 } }),
      // Sheet metal between the cylinders makes the air go past their fins.
      lathe({ stuff: used('aluminium', '#85888a', { rough: 0.45 }), along: 4, line: [[0.48, z - 0.07], [0.93, z - 0.03]] }),
      ring(9, cylinder),
      lathe({ stuff: grey, line: [[0.12, 0.03], [0.15, 0.025], [0.165, 0], [0.165, 0], [0.2, -0.02], [0.245, -0.07], [0.275, -0.15], [0.285, -0.27], [0.285, -0.27], [0.35, -0.285], [0.36, -0.3], [0.36, -0.36], [0.36, -0.36], [0.33, -0.37], [0.33, -0.7]] }),
      ring(18, [...turn(bolt({ r: 0.014, high: 0.03 }), { to: [0, 0.322, -0.28] }), ...turn(bolt({ stuff: 'cast', r: 0.02, high: 0.008 }), { to: [0, 0.322, -0.282] })], 10),
      ring(8, turn(bolt({ r: 0.011, high: 0.012 }), { to: [0, 0.137, 0.028] })),
      // On top the governor of the propeller, below the sump for the oil.
      turn(lathe({ stuff: used('matt', '#5b6163', { rough: 0.4 }), across: 24, line: [[0.02, 0.13], [0.042, 0.125], [0.05, 0.1], [0.05, 0], [0.065, -0.005], [0.065, -0.12]] }), { to: [0, 0.225, -0.02] }),
      turn(box({ stuff: grey, size: [0.12, 0.2, 0.16], round: 0.04 }), { to: [0, -0.42, -0.36] }),
      hoop({ stuff: 'aluminium', r: 0.4, z: -0.26, wire: 0.017 }),
      tube({ stuff: 'burnt', across: 24, path: [[-0.42, -0.72, -0.8], [-0.46, -0.98, -0.9], [-0.48, -1.16, -1.02]], r: 0.1, ends: 'open', slant: 1.1 }),
    ].flat(),
    rotors: [{
      blades, z: 0.2,
      blade: [
        ...blade({
          stuff: ['aluminium', { colour: '#878b8e', metal: 0.45, rough: 0.62, coat: 0.6 }], foot: 0.2, tip: 2.09, z: 0.2, clockwise, blunt: 0.05, along: 40, middle: 0.42,
          chord: [0.14, 0.18, 0.25, 0.31, 0.33, 0.32, 0.29, 0.22], stagger: [30, 36, 46, 55, 61, 65, 69, 71], camber: [0, 5, 9, 9, 8, 8, 7, 6],
          thick: [1, 0.7, 0.32, 0.18, 0.12, 0.09, 0.07, 0.06], round: [1, 0.7, 0.2, 0, 0, 0, 0, 0],
          skin(c, { wide }) { c.fillStyle = '#f0eee6', c.fillRect(0, 0, wide, 0.16), c.fillStyle = '#a5231c', c.fillRect(0, 0.16, wide, 0.05); },
        }),
        ...sleeve({ stuff: used('steel', '#b9bab8'), r: 0.12, foot: 0.12, high: 0.32, z: 0.2 }),
        // The counterweights turn the blades to a coarser pitch as soon as the oil lets them.
        ...turn(box({ stuff: used('steel', '#a5a6a4'), size: [0.09, 0.2, 0.1], round: 0.025 }), { to: [0.14 * s, 0.15, 0.29], spin: 18 * s }),
      ],
      hub: lathe({ stuff: used('steel', '#c4c5c3'), line: [[0, 0.56], [0.05, 0.555], [0.074, 0.53], [0.078, 0.4], [0.078, 0.4], [0.098, 0.395], [0.1, 0.35], [0.1, 0.35], [0.14, 0.32], [0.15, 0.2], [0.14, 0.08], [0.1, 0.0]] }),
    }],
  };
};

const black = ['matt', { colour: '#1c1d1e', rough: 0.74, coat: 0.7 }];

// Pratt & Whitney R-2800 of a Corsair: two rows of nine. 1 is the radius of the cowling, taken as 0.71 m.
models.corsair = ({ blades, clockwise }) => {
  const blue = ['gloss', { colour: '#1a2a3a', rough: 0.27 }], grey = used('matt', '#80898b', { rough: 0.4 });
  const cylinder = pot({ z: -0.52, foot: 0.33, top: 0.85, r: 0.115, head: 0.15, from: 0.24, lead: 0.3, barrel: fins('steel', '#8f8f8b', 36), crown: fins('cast', '#c6c6c1', 26), boxes: used('matt', '#54585a', { rough: 0.35 }), rods: used('aluminium', '#d3d4d2') });
  const open = ([x, y, z], a) => { const r = Math.hypot(x, y), k = clamp((Math.cos(a) + 0.95) / 0.6), to = Math.min(r, 0.985 + (r - 0.985) * k) / r; return [x * to, y * to, z]; };
  const behind = pot({ z: -0.98, foot: 0.33, top: 0.85, r: 0.115, head: 0.15, across: 12, barrel: fins('steel', '#8f8f8b', 36), crown: fins('cast', '#c6c6c1', 26), boxes: used('matt', '#54585a', { rough: 0.35 }) });
  return {
    view: { away: 12, left: 5, below: 1, to: [0, 0, -0.4] }, middle: [0, 0, -0.1],
    parts: [
      lathe({ stuff: used('matt', '#6f7a68'), across: 128, line: [[0.94, -1.4], [0.94, -0.6], [0.88, -0.28], [0.805, -0.14]] }),
      lathe({
        stuff: blue, across: 160, line: [[0.805, -0.14], [0.8, -0.09], [0.812, -0.03], [0.838, -0.002], [0.872, -0.016], [0.918, -0.08], [0.958, -0.2], [0.988, -0.42], [1, -0.7], [1, -1], [0.99, -1.4]],
        skin(c, { wide, high }) {
          seam(c, [[0, 0.54 * high], [wide, 0.54 * high]], 0.008), rivets(c, [0, 0.515 * high], [wide, 0.515 * high], wide / 72, 0.007, 'rgba(0,0,0,0.5)'), rivets(c, [0, 0.565 * high], [wide, 0.565 * high], wide / 72, 0.007, 'rgba(0,0,0,0.5)');
          for (const a of [0.13, 0.37, 0.63, 0.87]) seam(c, [[a * wide, 0.54 * high], [a * wide, high]], 0.008);
        },
      }),
      // The flaps round its rear edge, open on the ground, so that enough air gets through; less so below.
      Array.from({ length: 26 }, (_, i) => lathe({ stuff: blue, across: 10, along: 2, part: [(i + 0.02) / 26, (i + 0.98) / 26], line: [[0.99, -1.4], [1.04, -1.6], [1.12, -1.84]], shape: open })),
      lathe({ stuff: 'dark', along: 2, line: [[0.98, -1.4], [1.03, -1.6], [1.115, -1.84]], shape: open }),
      plate({ stuff: 'soot', ring: { z: -1.35, wide: 0.95, up: 0.95 } }),
      ring(9, behind, 20), ring(9, cylinder),
      lathe({ stuff: grey, line: [[0.12, 0.06], [0.16, 0.05], [0.175, 0.02], [0.18, -0.03], [0.25, -0.09], [0.29, -0.17], [0.3, -0.24], [0.3, -0.24], [0.34, -0.245], [0.35, -0.26], [0.35, -0.3], [0.35, -0.3], [0.32, -0.31], [0.31, -1.2]] }),
      ring(20, turn(bolt({ r: 0.012, high: 0.012 }), { to: [0, 0.32, -0.242] }), 9),
      ring(10, turn(bolt({ r: 0.01, high: 0.012 }), { to: [0, 0.145, 0.055] })),
      hoop({ stuff: 'aluminium', r: 0.385, z: -0.2, wire: 0.018 }),
      // On the nose: the governor of the propeller and two magnetos.
      lathe({ stuff: used('matt', '#54595a', { rough: 0.4 }), across: 24, line: [[0.02, 0.2], [0.05, 0.195], [0.06, 0.17], [0.06, 0.02], [0.075, 0.015], [0.075, -0.1]] }).flatMap(p => turn([p], { to: [0, 0.26, -0.03] })),
      [-38, 38].map(spin => turn([
        ...turn(lathe({ stuff: used('cast', '#8b9092', { rough: 0.45 }), across: 24, line: [[0.02, 0.1], [0.05, 0.098], [0.066, 0.08], [0.07, 0.03], [0.07, 0.03], [0.084, 0.025], [0.084, -0.12]] }), { to: [0, 0.27, -0.03] }),
        ...turn(bolt({ r: 0.02, high: 0.015 }), { to: [0, 0.27, 0.068] }),
        // Their leads go to the ring that hands them on to the cylinders.
        ...[-9, -4.5, 0, 4.5, 9].flatMap(a => wire(used('matt', '#7b7a74', { rough: 0.35, metal: 0.6 }), 0.008, [[0.006 * a, 0.3, 0.05], [0.009 * a, 0.345, 0], [0.39 * Math.sin(a * TAU / 360), 0.385, -0.19]])),
      ], { spin })),
    ].flat(2),
    rotors: [{
      blades, z: 0.34,
      blade: [
        ...blade({
          stuff: black, foot: 0.22, tip: 2.81, z: 0.34, clockwise, blunt: 0.06, along: 44, middle: 0.42,
          chord: [0.17, 0.19, 0.27, 0.36, 0.4, 0.41, 0.39, 0.33], stagger: [30, 38, 46, 53, 59, 64, 68, 71], camber: [0, 4, 8, 9, 8, 8, 7, 6],
          thick: [1, 0.8, 0.36, 0.2, 0.13, 0.09, 0.07, 0.06], round: [1, 0.8, 0.25, 0, 0, 0, 0, 0],
          skin(c, { wide }) { c.fillStyle = '#d9a20a', c.fillRect(0, 0, wide, 0.15); },
        }),
        ...sleeve({ stuff: used('steel', '#a9aaa8'), r: 0.145, foot: 0.17, high: 0.36, z: 0.34 }),
      ],
      hub: lathe({ stuff: used('aluminium', '#c9cac8'), line: [[0, 0.98], [0.06, 0.965], [0.1, 0.92], [0.115, 0.84], [0.118, 0.62], [0.118, 0.62], [0.15, 0.61], [0.152, 0.57], [0.152, 0.57], [0.19, 0.5], [0.21, 0.36], [0.19, 0.2], [0.14, 0.08]] }),
    }],
  };
};

// Gnome Monosoupape 9N of a Nieuport 28: the engine itself turns, and the propeller is
// bolted to it. 1 is the radius of the cowling, taken as 0.53 m.
models.nieuport28 = ({ blades, clockwise }) => {
  const z = -0.42, steel = used('steel', '#b4b3ae', { rough: 0.33 });
  return {
    view: { away: 12, left: 5, below: 1, to: [0, 0, -0.4] }, middle: [0, 0, -0.1],
    parts: [
      lathe({ stuff: used('aluminium', '#8d8e8a', { rough: 0.5 }), across: 128, line: [[0.95, -1.0], [0.95, -0.4], [0.89, -0.18], [0.835, -0.11]] }),
      lathe({
        stuff: ['spun', { rough: 0.26 }], across: 160, line: [[0.835, -0.11], [0.83, -0.07], [0.842, -0.02], [0.868, 0], [0.908, -0.02], [0.955, -0.1], [0.988, -0.26], [1, -0.5], [1, -0.98]],
        skin(c, { wide, high }) { c.fillStyle = '#9c1f18', c.fillRect(0, 0.42 * high, wide, 0.12 * high), rivets(c, [0, 0.8 * high], [wide, 0.8 * high], wide / 60, 0.005); },
      }),
      plate({ stuff: used('matt', '#7a7465'), ring: { z: -0.95, wide: 0.96, up: 0.96 } }),
    ].flat(),
    rotors: [
      {
        blades, z: 0.12,
        blade: [
          ...blade({
            stuff: ['wood', { colour: '#5d3a20', rough: 0.42, grain: 52 }], foot: 0.166, tip: 2.36, z: 0.12, clockwise, blunt: 0.06, along: 44, middle: 0.48,
            chord: [0.35, 0.33, 0.3, 0.36, 0.42, 0.42, 0.37, 0.26], stagger: [74, 60, 52, 56, 62, 67, 71, 73], camber: [0, 2, 6, 8, 8, 8, 7, 6],
            thick: [0.62, 0.56, 0.38, 0.2, 0.13, 0.1, 0.08, 0.07], round: [0.75, 0.5, 0.2, 0, 0, 0, 0, 0],
          }),
        ],
        hub: lathe({ stuff: steel, line: [[0, 0.36], [0.03, 0.355], [0.042, 0.33], [0.044, 0.28], [0.044, 0.28], [0.06, 0.275], [0.06, 0.262], [0.06, 0.262], [0.165, 0.258], [0.17, 0.245], [0.17, 0.12]] }),
        paint: c => around(c, 8, () => nut(c, 0, 0.118, 0.021)),
      },
      {
        blades: 9, z, uneven: 0.03,
        blade: [
          ...upright(lathe({ stuff: fins('steel', '#a3a19b', 30), across: 28, along: 3, line: [[0.05, 0.84], [0.12, 0.835], [0.142, 0.81], [0.146, 0.7], [0.128, 0.5], [0.118, 0.36]] }), [0, 0, z]),
          ...upright(lathe({ stuff: steel, across: 20, along: 1, line: [[0, 0.9], [0.05, 0.9], [0.058, 0.89], [0.06, 0.83]] }), [0, 0, z]),
          // The one valve sits in the head, its push rod and rocker in front.
          ...wire(steel, 0.013, [[0.02, 0.3, z + 0.215], [0.02, 0.9, z + 0.185]], { along: 1 }),
          ...turn(box({ stuff: steel, across: 20, size: [0.035, 0.03, 0.24], round: 0.012 }), { to: [0.015, 0.915, z + 0.09], tilt: 6 }),
          ...wire(['brass', '#8f7146'], 0.0045, [[0.09, 0.34, z + 0.1], [0.142, 0.74, z + 0.1]], { along: 1 }),
        ],
        hub: [
          ...lathe({ stuff: steel, line: [[0.1, 0.1], [0.12, 0.08], [0.13, -0.06], [0.2, -0.1], [0.24, -0.13], [0.24, -0.13], [0.3, -0.14], [0.31, -0.16], [0.31, -0.24], [0.31, -0.24], [0.37, -0.26], [0.38, -0.3], [0.38, -0.62]] }),
        ],
      },
    ],
  };
};

// What both Merlins have in common. The exhausts of the left side, from the front to the rear:
// each comes straight out, bends back and ends as a tall narrow slit.
const stubs = ({ x, y, z, step, out }) => Array.from({ length: 6 }, (_, i) => turn(
  tube({
    stuff: used('steel', '#6d645c', { metal: 0.5, rough: 0.55, coat: 0.7 }), across: 24, along: 5, path: [[0.12, 0, 0.01], [-0.02, 0, 0], [-0.06, 0, -0.02], [-0.085, 0, -0.065], [-0.095, 0, -0.13]], r: [0.05, 0.048, 0.043, 0.032, 0.024], ends: 'open', slant: -1.2,
    skin(c, { wide, high }) { const soot = c.createLinearGradient(0, 0, 0, high); soot.addColorStop(0, 'rgba(22,18,16,0.9)'), soot.addColorStop(0.3, 'rgba(40,32,27,0.45)'), soot.addColorStop(1, 'rgba(60,48,40,0.1)'), c.fillStyle = soot, c.fillRect(0, 0, wide, high); },
  }).map(p => ({ ...p, at: (u, v) => { const [x, y, z] = p.at(u, v); return [x, y * (1.25 + 9 * Math.max(0, -z)), z]; } })),
  { to: [-x - out * i, y, z - step * i] })).flat();
// Where along the skin of a loft its rings lie: the share of its height at depth z.
const depths = rings => z => {
  const i = clamp(rings.findIndex(r => r.z <= z), 1, rings.length - 1), a = rings[i - 1].z, b = rings[i].z;
  return (i - 1 + clamp((z - a) / (b - a))) / (rings.length - 1);
};
// The joint of a spinner with its back plate.
const joint = share => (c, { wide, high }) => (seam(c, [[0, share * high], [wide, share * high]], 0.009, 'rgba(0,0,0,0.6)'), rivets(c, [0, (share + 0.02) * high], [wide, (share + 0.02) * high], wide / 48, 0.007, 'rgba(0,0,0,0.35)'));
// A trail of soot from y0 back to y1, with soft edges and no clear beginning.
const trail = (c, x, y0, y1, width) => {
  const fade = c.createLinearGradient(0, y0, 0, y1), n = 9;
  [0, 0.055, 0.095].forEach((much, i) => fade.addColorStop(i / 2, `rgba(30,25,20,${much})`)), c.fillStyle = fade;
  for (let i = 1; i <= n; ++i) { const w = width * i / n; c.beginPath(), c.moveTo(x - 0.2 * w, y0), c.lineTo(x + 0.2 * w, y0), c.lineTo(x + 0.5 * w, y1), c.lineTo(x - 0.5 * w, y1), c.fill(); }
};
// Merlin 66 in the nose of a Spitfire IX. 1 is half the width of the cowling, taken as 0.42 m.
models.spitfire = ({ blades, clockwise }) => {
  const coat = used('matt', '#454b3a', { rough: 0.45, coat: 0.45, grain: 51.12 }), sky = ['matt', { colour: '#838a77', rough: 0.4 }];
  const rings = [
    { z: 0, wide: 0.7, up: 0.7, down: 0.7 }, { z: -0.02, wide: 0.755, up: 0.755, down: 0.755 }, { z: -0.1, wide: 0.77, up: 0.77, down: 0.775 }, { z: -0.6, wide: 0.845, up: 0.82, down: 0.87, n: 2.15 },
    { z: -1.4, wide: 0.93, up: 0.89, down: 0.97, n: 2.3 }, { z: -2.2, wide: 0.99, up: 0.96, down: 1.04, n: 2.4 }, { z: -2.85, wide: 1.02, up: 1.01, down: 1.07 },
  ], at = depths(rings);
  const cowling = loft({
    stuff: coat, across: 180, along: 6, rings,
    shape: ([x, y, z], a) => {  // the covers of the two camshafts show through the sheet metal
      const side = Math.min(a, TAU - a), k = 0.045 * Math.exp(-(((side - 0.72) / 0.2) ** 2)) * clamp((-z - 0.35) / 0.5) * clamp((z + 2.8) / 0.5);
      return [x * (1 + k), y * (1 + k), z];
    },
    skin(c, { wide, high }) {
      const u = a => (a / 360) * wide, v = z => at(z) * high, line = (...points) => seam(c, points.map(([a, z]) => [u(a), v(z)]), 0.008, 'rgba(0,0,0,0.6)');
      c.fillStyle = '#5f686d';  // dark green and ocean grey above, sea grey below
      for (const [a, z, w, h, t] of [[300, -0.75, 52, 0.28, 0.5], [262, -2.5, 60, 0.5, -0.3], [40, -1.7, 50, 0.35, 0.4], [95, -0.4, 30, 0.35, 0]]) c.beginPath(), c.ellipse(u(a), v(z), u(w), h * high * 0.3, t, 0, TAU), c.fill();
      c.fillStyle = '#7d8688', c.fillRect(u(118), 0, u(124), high);
      for (const s of [1, -1]) {
        const a = x => s > 0 ? x : 360 - x;
        c.fillStyle = 'rgba(24,20,16,0.75)', c.beginPath(), c.rect(Math.min(u(a(69)), u(a(80))), v(-0.6), u(11), v(-2.62) - v(-0.6)), c.fill();
        trail(c, u(a(77)), v(-1), high, u(20));
        for (const x of [64, 82, 118]) {
          line([a(x), -0.24], [a(x), -2.85]);
          for (let z = -0.4; z > -2.8; z -= 0.17) rivets(c, [u(a(x + 2.4)), v(z)], [u(a(x + 2.4)), v(z)], 1, 0.011, 'rgba(20,20,20,0.6)');
        }
      }
      line([0, -0.24], [360, -0.24]), line([82, -1.75], [118, -1.75]), line([242, -1.75], [278, -1.75]), line([-64, -2.7], [424, -2.7]);
      rivets(c, [0, v(-0.17)], [wide, v(-0.17)], 0.1, 0.006);
      seam(c, [[u(334), v(-0.95)], [u(341), v(-0.95)], [u(341), v(-1.15)], [u(334), v(-1.15)], [u(334), v(-0.95)]], 0.007);
    },
  });
  const cone = dome({ stuff: sky, r: 0.74, long: 1.6, z: 0, full: 1.6, skin: joint(0.985) });
  const chin = loft({ stuff: ['matt', { colour: '#7d8688', rough: 0.45 }], cut: true, across: 72, rings: [{ y: -1.035, z: -1.2, wide: 0.2, up: 0.07, down: 0.08, n: 2.6 }, { z: -1.21, wide: 0.3, up: 0.14, down: 0.13 }, { z: -1.3, wide: 0.335, up: 0.17, down: 0.16 }, { y: -1.03, z: -1.8, wide: 0.37, up: 0.2, down: 0.19 }, { y: -0.98, z: -2.85, wide: 0.36, up: 0.2, down: 0.19 }] });
  const exhausts = stubs({ x: 0.83, y: 0.22, z: -0.72, step: 0.36, out: 0.03 });
  const inlet = mouth({ on: chin, y: -1.035, wide: 0.25, high: 0.105, n: 3, lip: 0.025, proud: 0.3, deep: 0.5, taper: 0.9, stuff: ['matt', { colour: '#7d8688', rough: 0.45 }], lining: ['matt', '#33383a'] });
  return {
    view: { away: 14, left: 18, below: 3, to: [0, 0, -0.8] }, fit: [[1.5, -0.9]], middle: [-0.16, -0.14, -0.75], cuts: [inlet.hole],
    parts: [
      cowling, chin, inlet.parts, exhausts, mirrored(exhausts),
      lathe({ stuff: 'dark', line: [[0.76, -0.03], [0.2, -0.035]], along: 1 }), plate({ stuff: 'soot', ring: { y: -1.035, z: -1.65, wide: 0.3, up: 0.14 } }), plate({ stuff: 'soot', ring: { z: -2.8, wide: 0.98, up: 0.96 } }),
    ].flat(),
    rotors: [{
      blades, z: 0.24,
      blade: winged(cone, {
        stuff: black, foot: 0.66, tip: 3.9, z: 0.24, clockwise, blunt: 0.1, along: 44, middle: 0.42, gap: 0.035,  // seen from the side, the spinner hides no feet nearer to the axis
        chord: [0.3, 0.4, 0.52, 0.6, 0.62, 0.6, 0.54, 0.4], stagger: [32, 40, 48, 54, 60, 65, 69, 72], camber: [0, 4, 8, 9, 8, 8, 7, 6],
        thick: [0.9, 0.5, 0.24, 0.15, 0.12, 0.09, 0.07, 0.06], round: [1, 0.5, 0, 0, 0, 0, 0, 0],
        skin(c, { wide }) { c.fillStyle = '#d9a20a', c.fillRect(0, 0, wide, 0.24); },
      }),
      hub: cone,
    }],
  };
};

// Packard Merlin of a P-51D. 1 is half the width of the cowling, taken as 0.44 m.
models.mustang = ({ blades, clockwise }) => {
  const metal = (colour, rough) => ['aluminium', { colour, rough }], red = ['gloss', '#8f1a15'];
  const rings = [
    { z: 0, wide: 0.64, up: 0.64, down: 0.64 }, { z: -0.02, wide: 0.7, up: 0.7, down: 0.7 }, { z: -0.12, wide: 0.725, up: 0.715, down: 0.76 }, { z: -0.6, wide: 0.83, up: 0.76, down: 0.95, n: 2.35 },
    { z: -1.4, wide: 0.94, up: 0.84, down: 1.08, n: 2.8 }, { z: -2.2, wide: 0.99, up: 0.92, down: 1.12, n: 3 }, { z: -2.85, wide: 1.01, up: 0.98, down: 1.14 },
  ], at = depths(rings);
  const cone = dome({ stuff: red, r: 0.68, long: 1.4, z: 0, full: 1.7, skin: joint(0.985) });
  const nose = -0.5, coat = own => (c, { wide, high }) => {  // red paint in front, behind it the gaps between the panels
    const y = own(nose) * high;
    c.fillStyle = '#0d0e0f', c.fillRect(0, y, wide, high), seam(c, [[0, 0.42 * y], [wide, 0.42 * y]], 0.008), rivets(c, [0, 0.36 * y], [wide, 0.36 * y], 0.11, 0.006);
    for (const a of [48, 88, 272, 312]) seam(c, [[a / 360 * wide, 0.42 * y], [a / 360 * wide, y]], 0.008);
  };
  const cowling = loft({ stuff: red, cut: true, across: 180, along: 6, rings, skin: coat(at) });
  const lip = [{ y: -0.85, z: -0.02, wide: 0.3, up: 0.08, down: 0.09, n: 2.5 }, { z: -0.03, wide: 0.42, up: 0.14, down: 0.15 }, { z: -0.12, wide: 0.48, up: 0.18, down: 0.19 }, { y: -0.82, z: -0.6, wide: 0.62, up: 0.3, down: 0.27 }, { y: -0.8, z: -1.4, wide: 0.75, up: 0.3, down: 0.31 }, { z: -2.85, wide: 0.8, down: 0.335 }];
  const chin = loft({ stuff: red, cut: true, across: 96, rings: lip, skin: coat(depths(lip)) });
  // Sheets of bare metal, each a little different, and the quick fasteners along their edges.
  const panel = (from, to, z0, z1, stuff, studs = 0, on = cowling, own = at) => {
    const u = (from + to) / 720, v = (own(z0) + own(z1)) / 2, wide = (to - from) / 720 - 0.0005, high = (own(z1) - own(z0)) / 2 - 0.0007;
    const stud = (a, b) => patch({ on, stuff: 'steel', across: 6, along: 2, u: u + a * (wide - 0.004), v: v + b * (high - 0.006), wide: 0.0017, high: 0.0021, n: 2, proud: 0.009 });
    return [
      patch({ on, stuff, u, v, wide, high, n: 24, across: 64, along: 10, proud: 0.006 }),
      [-1, 1].map(s => Array.from({ length: studs }, (_, i) => [stud(s, (2 * i + 1) / studs - 1), stud((2 * i + 1) / studs - 1, s)])),
    ].flat(4);
  };
  const side = studs => [
    panel(26, 58, nose, -1.55, metal('#eceeef', 0.2), studs), panel(26, 58, -1.55, -2.8, metal('#dfe2e4', 0.25), studs), panel(58, 89, nose, -2.0, metal('#f3f3f1', 0.17), studs), panel(58, 89, -2.0, -2.8, metal('#a59d94', 0.3), studs),
    panel(89, 160, nose, -1.6, metal('#e4e6e8', 0.23), studs), panel(89, 160, -1.6, -2.8, metal('#f0f0ee', 0.19), studs), panel(40, 128, nose, -1.7, metal('#e9ebec', 0.2), 0, chin, depths(lip)), panel(40, 128, -1.7, -2.8, metal('#dcdfe1', 0.24), 0, chin, depths(lip)),
  ].flat();
  // Holes through which the engine can breathe filtered air.
  const sieve = Array.from({ length: 50 }, (_, i) => patch({ on: cowling, stuff: 'hole', across: 8, along: 2, u: (264 - 3.1 * Math.floor(i / 10)) / 360, v: at(-0.8 - 0.055 * (i % 10 + (Math.floor(i / 10) % 2) / 2)), wide: 0.0026, high: 0.0032, n: 2, proud: 0.009 })).flat();
  const shroud = turn(ball({ stuff: metal('#eceeef', 0.2), r: 1, across: 32, along: 24 }), { scale: [0.1, 0.2, 1.22], yaw: -3, to: [0.9, 0.25, -1.72] });
  const exhausts = stubs({ x: 0.92, y: 0.25, z: -0.78, step: 0.35, out: 0.024 });
  const inlet = mouth({ on: chin, y: -0.85, wide: 0.37, high: 0.095, n: 2.6, lip: 0.03, proud: 0.4, deep: 0.8, taper: 0.9, stuff: red, lining: ['matt', '#5d5f60'] });
  return {
    view: { away: 14, left: 18, below: 3, to: [0, 0, -0.8] }, fit: [[1.5, -0.9]], middle: [-0.2, -0.18, -0.8], cuts: [inlet.hole],
    parts: [
      cowling, chin, inlet.parts, plate({ stuff: 'soot', ring: { y: -0.86, z: -0.75, wide: 0.4, up: 0.14 } }), exhausts, mirrored(exhausts), shroud, mirrored(shroud),
      side(0), mirrored(side(7)), sieve, panel(-26, 26, nose, -2.8, ['matt', { colour: '#3a3f2c', rough: 0.6 }]),  // the fasteners only on the side you see
      lathe({ stuff: 'dark', line: [[0.7, -0.03], [0.2, -0.035]], along: 1 }), plate({ stuff: 'soot', ring: { z: -2.8, wide: 0.98, up: 0.96 } }),
    ].flat(),
    rotors: [{
      blades, z: 0.26,
      blade: winged(cone, {
        stuff: black, foot: 0.54, gap: 0.035, tip: 3.87, z: 0.26, clockwise, blunt: 0.05, along: 44, middle: 0.42,
        chord: [0.32, 0.46, 0.5, 0.52, 0.56, 0.57, 0.55, 0.48], stagger: [36, 44, 50, 56, 61, 66, 69, 72], camber: [0, 6, 8, 9, 8, 8, 7, 6],
        thick: [0.9, 0.42, 0.24, 0.15, 0.12, 0.09, 0.07, 0.06], round: [1, 0.4, 0, 0, 0, 0, 0, 0],
        skin(c, { wide, high }) { c.fillStyle = '#d9a20a', c.fillRect(0, 0, wide, 0.24), seam(c, [[0, 0.83 * high], [wide, 0.83 * high]], 0.012); },
      }),
      hub: cone,
    }],
  };
};

// The Huey from the ramp. 1 is 2 m; y = 0 is 2 m above the ground, and the mast at x = z = 0.
models.huey = ({ blades, clockwise }) => {
  const olive = used('matt', '#3b4027', { rough: 0.76, coat: 0.03, grain: 51.2 }), dull = used('matt', '#2f331e', { rough: 0.7 }), steel = used('steel', '#7d7e7a', { rough: 0.48 }), dark = ['matt', { colour: '#1b1d18', rough: 0.45, coat: 0.45 }];
  const outline = (c, points, r) => {
    const n = points.length, [a, b] = [points[n - 1], points[0]];
    c.beginPath(), c.moveTo((a[0] + b[0]) / 2, (a[1] + b[1]) / 2), points.forEach((p, i) => c.arcTo(...p, ...points[(i + 1) % n], r)), c.closePath();
  };
  const shape = (c, points, r, fill) => (outline(c, points, r), c.fillStyle = fill, c.fill());
  const cabin = loft({
    stuff: olive, across: 160, along: 8,
    rings: [
      { y: -0.45, z: 1.66, wide: 1e-3, up: 1e-3, down: 1e-3, n: 2 }, { z: 1.65, wide: 0.12, up: 0.07, down: 0.07 }, { z: 1.58, wide: 0.31, up: 0.15, down: 0.16, n: 2.2 }, { y: -0.43, z: 1.44, wide: 0.47, up: 0.24, down: 0.26, n: 2.5 },
      { y: -0.4, z: 1.22, wide: 0.58, up: 0.4, down: 0.33, n: 2.9 }, { y: -0.36, z: 0.98, wide: 0.635, up: 0.52, down: 0.39, n: 3.4 }, { y: -0.34, z: 0.65, wide: 0.655, up: 0.565, down: 0.42, n: 4 }, { z: 0, wide: 0.66, up: 0.575 }, { z: -1.6, wide: 0.64, up: 0.55 },
    ],
    front(c) {
      for (const s of [-1, 1]) {
        const at = list => list.map(([x, y]) => [s * x, y]), pane = (points, r, draw) => {
          c.save(), shape(c, at(points), r, '#171b19'), c.clip(), draw && draw(), c.restore();
          outline(c, at(points), r), c.lineWidth = 0.022, c.strokeStyle = '#262a1b', c.stroke(), c.lineWidth = 0.006, c.strokeStyle = '#0c0d0a', c.stroke();
        };
        // The windscreen, from the nose to the roof and round to the doors, and what is behind it:
        // light from the doors, a seat, the top of the panel. Over the seats the roof is of green glass.
        pane([[0.018, -0.25], [0.018, 0.1], [0.26, 0.13], [0.47, 0.105], [0.6, -0.05], [0.595, -0.235]], 0.045, () => {
          const g = c.createLinearGradient(0, 0.13, 0, -0.25);
          g.addColorStop(0, '#2c352f'), g.addColorStop(0.45, '#4e5852'), g.addColorStop(1, '#1a1d1a'), c.fillStyle = g, c.fillRect(-1, -1, 2, 2);
          shape(c, at([[0.18, -0.4], [0.18, -0.06], [0.225, 0.045], [0.35, 0.045], [0.39, -0.06], [0.39, -0.4]]), 0.03, '#14170f');
          shape(c, at([[0.425, -0.3], [0.46, 0.2], [0.49, 0.2], [0.465, -0.3]]), 0.01, '#1b1f18');
          shape(c, at([[-0.1, -0.4], [-0.1, -0.16], [0.16, -0.17], [0.22, -0.4]]), 0.03, '#0d0f0c');
        });
        pane([[0.07, 0.15], [0.075, 0.186], [0.35, 0.176], [0.42, 0.142]], 0.012, () => (c.fillStyle = '#3f6d4c', c.fillRect(-1, -1, 2, 2)));
        pane([[0.13, -0.5], [0.1, -0.6], [0.16, -0.7], [0.36, -0.71], [0.47, -0.62], [0.46, -0.5]], 0.075);
        seam(c, at([[0.03, -0.29], [0.6, -0.27]]), 0.005, 'rgba(12,13,9,0.5)'), rivets(c, ...at([[0.03, -0.275], [0.6, -0.255]]), 0.03, 0.004), rivets(c, ...at([[0.52, -0.3], [0.52, -0.72]]), 0.03, 0.004);
      }
      // The lid of the compartment in the nose, and rivets round it.
      outline(c, [[-0.19, -0.315], [0.19, -0.315], [0.21, -0.39], [0.16, -0.49], [-0.16, -0.49], [-0.21, -0.39]], 0.04), c.lineWidth = 0.005, c.strokeStyle = 'rgba(12,13,9,0.6)', c.stroke();
      rivets(c, [0, -0.5], [0, -0.78], 0.035, 0.004), rivets(c, [-0.17, -0.333], [0.17, -0.333], 0.04, 0.005);
    },
  });
  const side = (u, v, wide, high, stuff = ['glass', '#1c2322']) => [u, 1 - u].flatMap(u => patch({ on: cabin, stuff, u, v, wide, high, n: 6, proud: 0.003 }));
  const doghouse = loft({
    stuff: olive, across: 96, rings: [{ y: 0.2, z: 0.5, wide: 0.1, up: 0.02, down: 0.05 }, { z: 0.44, wide: 0.17, up: 0.09, n: 2.5 }, { z: 0.26, wide: 0.21, up: 0.22, n: 3 }, { z: 0, wide: 0.225, up: 0.27, n: 3.4 }, { z: -0.12, wide: 0.23, up: 0.28 }, { z: -0.12, wide: 0.23, up: 0.28 }, { z: -0.14, wide: 0.38, up: 0.33, n: 4 }, { z: -0.19, wide: 0.4, up: 0.35 }, { z: -0.7, wide: 0.41, up: 0.36 }, { z: -1.5, wide: 0.34, up: 0.28 }],
  });
  return {
    view: { away: 7.5, left: 11, below: 3, to: [0, 0, 0.3] }, fit: [[0.98, 0.4]], middle: [0, 0.03, 0.4],
    parts: [
      cabin, doghouse, [-1, 1].map(s => plate({ stuff: ['matt', { colour: '#1d1f1a', rough: 0.7 }], ring: { x: 0.298 * s, y: 0.35, z: -0.1, wide: 0.05, up: 0.1, n: 5 } })), side(0.25 - 0.014, 0.655, 0.056, 0.062), side(0.25 - 0.014, 0.81, 0.056, 0.072), [0.655, 0.81].flatMap(v => side(0.25 + 0.062, v + 0.045, 0.004, 0.012, dark)),
      // Mast, swash plate and control rods.
      tube({ stuff: steel, r: 0.034, path: [[0, 0.4, 0], [0, 1.08, 0]] }), upright(lathe({ stuff: steel, across: 32, line: [[0.05, 0.1], [0.1, 0.09], [0.13, 0.04], [0.13, 0.01], [0.08, 0]] }), [0, 0.49, 0]),
      [-1, 1].map(s => [
        tube({ stuff: dull, r: 0.024, along: 6, path: [[0.64 * s, -0.94, 1.42], [0.65 * s, -1.0, 1.28], [0.655 * s, -1.02, 1.1], [0.655 * s, -1.02, 0], [0.655 * s, -1.02, -1.1]] }),
        [0.72, -0.66].map(z => tube({ stuff: dull, r: 0.026, along: 6, path: [[0.655 * s, -1.0, z], [0.6 * s, -0.9, z], [0.42 * s, -0.79, z], [0, -0.75, z]] })),
        // Wipers.
        wire(dark, 0.007, [[0.07 * s, -0.275, onto(cabin, 0.07 * s, -0.275)], [0.08 * s, -0.12, onto(cabin, 0.08 * s, -0.12) + 0.03], [0.09 * s, 0.05, onto(cabin, 0.09 * s, 0.05) + 0.02]]),
      ]),
    ].flat(4),
    rotors: [{
      free: true, blades, tilt: -90, yaw: 95, to: [0, 0.93, 0],
      blade: [
        ...blade({ stuff: dark, foot: 0.46, tip: 3.66, clockwise, chord: [0.265, 0.265], stagger: [82, 86], thick: [0.13, 0.12], skin(c, { wide }) { c.fillStyle = '#d9a20a', c.fillRect(0, 0, wide, 0.1); } }),
        // Yoke, grip and drag brace; the bolt that holds the blade; the horn that sets its pitch.
        ...turn(box({ stuff: steel, size: [0.15, 0.26, 0.05], round: 0.02 }), { to: [0, 0.1, 0] }),
        ...upright(lathe({ stuff: used('matt', '#565a4c', { rough: 0.55 }), across: 24, line: [[0.04, 0.5], [0.062, 0.49], [0.066, 0.44], [0.055, 0.32], [0.058, 0.2], [0.066, 0.16], [0.066, 0.12], [0.04, 0.11]] })),
        ...tube({ stuff: steel, r: 0.018, path: [[0, 0.46, 0.09], [0, 0.46, -0.09]], ends: 'flat' }),
        ...tube({ stuff: steel, r: 0.012, path: [[0.05, 0.3, 0], [0.11, 0.62, 0.01]] }),
        ...tube({ stuff: steel, r: 0.014, path: [[0, 0.2, 0], [-0.16, 0.16, -0.02], [-0.16, 0.02, -0.2]] }),
        // The stabilizer bar above, at right angles to the blades, in the arms that hold it on the
        // hub; rods lead from it down to the swash plate.
        ...tube({ stuff: steel, r: 0.013, path: [[0, 0, 0.17], [0.66, 0, 0.17]] }), ...tube({ stuff: dull, r: 0.036, path: [[0.6, 0, 0.17], [0.75, 0, 0.17]] }), ...turn(box({ stuff: steel, size: [0.17, 0.09, 0.035] }), { to: [0.085, 0, 0.17] }),
        ...tube({ stuff: steel, r: 0.014, path: [[0.05, 0.05, 0.02], [0.06, 0.05, 0.17]] }), ...tube({ stuff: steel, r: 0.014, path: [[0.05, -0.05, 0.02], [0.06, -0.05, 0.17]] }),
        ...tube({ stuff: steel, r: 0.011, path: [[0.15, 0.03, 0.17], [0.1, 0.03, -0.42]] }),
        ...tube({ stuff: steel, r: 0.036, path: [[0, 0, 0], [0, 0, 0.21]] }),
      ],
    }],
  };
};
}

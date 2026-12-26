// The engine from the front, as large as the stand allows. Everything that turns
// is drawn once at rest and once for each amount of blur, twice as much every
// time; a frame then picks two of them and turns them to the right angle. What
// the eye sees of a fast fan is what remains: an even disc.
const TAU = 2 * Math.PI;
const kEye = 0.045;  // s, over which an eye adds up what it sees

// Colours of the aircraft, sizes in cowl radii. `prop` is the true ratio of
// propeller to cowling, which is why most propellers leave the picture. `carbon`
// for black blades with a metal edge, `belly` for a cowling flattened underneath.
const airliner = { coat: '#efeee8', shade: '#c8c6bd', trim: '#c8141a' };
const looks = {
  b737: { ...airliner, belly: 0.88 },
  b777: { ...airliner, trim: '#3c4347', carbon: true },
  b777x: { ...airliner, trim: '#2f5d8a', carbon: true },
  b787: { ...airliner, trim: '#2f5d8a', carbon: true },
  b747: { ...airliner, trim: '#2f5d8a' },
  a350: { ...airliner, trim: '#3c4347' },
  cessna172: { coat: '#eceae2', shade: '#c9c5b8', trim: '#a5231c', prop: 1.75, chord: 0.17, tip: '#f4f2ea', nose: 0.27 },
  rotax912: { coat: '#f0efe9', shade: '#cfcdc4', trim: '#2f5d8a', prop: 1.8, chord: 0.12, tip: '#c8141a', nose: 0.26 },
  sr22: { coat: '#f0efe9', shade: '#cccac2', trim: '#3c4347', prop: 1.8, chord: 0.15, tip: '#f4f2ea', nose: 0.29 },
  beaver: { coat: '#e3b21c', shade: '#b88a0e', trim: '#1f2322', prop: 2.0, chord: 0.18, tip: '#f4f2ea', nose: 0.13 },
  corsair: { coat: '#2d4257', shade: '#1f2f40', trim: '#d9d7cf', prop: 2.9, chord: 0.3, tip: '#e9b90c', nose: 0.13 },
  spitfire: { coat: '#66705d', shade: '#4a5344', trim: '#a9b39a', prop: 3.1, chord: 0.27, tip: '#e9b90c', nose: 0.5 },
  mustang: { coat: '#bfc3c4', shade: '#90979a', trim: '#a5231c', prop: 3.1, chord: 0.3, tip: '#e9b90c', nose: 0.5 },
  nieuport28: { coat: '#c9b283', shade: '#9f8959', trim: '#a5231c', prop: 2.3, chord: 0.2, tip: '#8a5a2b', nose: 0.12, wood: true },
  pc12: { coat: '#f0efe9', shade: '#cccac2', trim: '#a5231c', prop: 2.6, chord: 0.24, tip: '#f4f2ea', nose: 0.32 },
  c130: { coat: '#8b928c', shade: '#666d68', trim: '#3a403d', prop: 2.9, chord: 0.33, tip: '#e9b90c', nose: 0.36, square: true },
  tu95: { coat: '#c3c7c7', shade: '#969d9e', trim: '#6a7173', prop: 3.2, chord: 0.3, tip: '#c8141a', nose: 0.62, rest: 0.12 },
  huey: { coat: '#5c6344', shade: '#434a31', trim: '#2b301f' },
  v1: { coat: '#5f6b60', shade: '#444f46', trim: '#c8141a' },
  f104: { coat: '#c3c6c6', shade: '#939a9b', trim: '#c8141a' },
  f16: { coat: '#a9afb1', shade: '#7f8789', trim: '#c8141a' },
  concorde: { coat: '#f0efe9', shade: '#cccac2', trim: '#3c4347' },
};

const metal = { light: '#e4e6e5', mid: '#a7adae', dark: '#5d6567', hole: '#121514', deep: '#23282a' };

function disc(c, r, fill, x = 0, y = 0) {
  c.beginPath(), c.arc(x, y, r, 0, TAU), c.fillStyle = fill, c.fill();
}
// A round thing in the light from the upper left: the lit face, and a crescent of shade.
function ball(c, r, light, shade, x = 0, y = 0, off = 0.1) {
  disc(c, r, shade, x, y);
  c.save(), c.beginPath(), c.arc(x, y, r, 0, TAU), c.clip();
  disc(c, r, light, x - off * r, y - off * r);
  c.restore();
}
function shape(c, fill, points, curve = false) {
  c.beginPath(), c.moveTo(...points[0]);
  if (curve) for (let i = 1; i + 1 < points.length; i += 2) c.quadraticCurveTo(...points[i], ...points[i + 1]);
  else points.slice(1).forEach(p => c.lineTo(...p));
  c.closePath(), c.fillStyle = fill, c.fill();
}
function box(c, fill, x, y, w, h, r = 0) {
  c.beginPath(), c.moveTo(x + r, y);  // roundRect() came later than what the engines need
  c.arcTo(x + w, y, x + w, y + h, r), c.arcTo(x + w, y + h, x, y + h, r), c.arcTo(x, y + h, x, y, r), c.arcTo(x, y, x + w, y, r);
  c.closePath(), c.fillStyle = fill, c.fill();
}
function around(c, n, draw, from = 0) {
  for (let i = 0; i < n; ++i) c.save(), c.rotate(from + i * TAU / n), draw(i), c.restore();
}
// A colour of the style sheet as a canvas understands it, for the theme of the moment.
function colourOf(element, css) {
  const probe = element.parentElement.appendChild(document.createElement('i'));
  probe.style.color = css;
  const colour = getComputedStyle(probe).color;
  probe.remove();
  return colour;
}
const polar = (r, a) => [r * Math.cos(a), r * Math.sin(a)];

// ------------------------------------------------------------- fans and compressors

// Blades from r0 to r1, bright edge first. Near the hub you look between them,
// at the tips they all but close the circle. This is for an engine that turns
// anticlockwise; handed() makes the mirror image, as Rolls-Royce does.
const handed = (c, a, draw) => (c.save(), c.scale(1, a.clockwise ? -1 : 1), draw(), c.restore());
function fanBlades(c, n, r0, r1, look, snubber) {
  const { light, mid, dark } = look.carbon ? { light: metal.light, mid: '#4a5154', dark: '#262b2d' } : metal;
  const pitch = TAU / n, steps = 12;
  const edge = s => pitch * (1.5 * s * s - 0.7 * s);
  const wide = s => pitch * (0.42 + 0.48 * Math.sqrt(s));
  const strip = (from, to) => {
    const points = [];
    for (let i = 0; i <= steps; ++i) points.push(polar(r0 + (r1 - r0) * i / steps, edge(i / steps) + from * wide(i / steps)));
    for (let i = steps; i >= 0; --i) points.push(polar(r0 + (r1 - r0) * i / steps, edge(i / steps) + to * wide(i / steps)));
    return points;
  };
  const face = strip(0, 1), lit = strip(0, 0.52), rim = strip(0, 0.09);
  around(c, n, () => (shape(c, dark, face), shape(c, mid, lit), shape(c, light, rim)));
  if (snubber) {
    c.beginPath(), c.arc(0, 0, r0 + 0.62 * (r1 - r0), 0, TAU);
    c.lineWidth = 0.014, c.strokeStyle = metal.dark, c.stroke();
  }
}
// The white comma that tells people on the ground that the fan is turning.
function swirl(c, r, paint) {
  c.beginPath();
  for (let i = 0; i <= 40; ++i) c.lineTo(...polar(r * (0.1 + 0.8 * i / 40), 1.25 * TAU * i / 40));
  c.lineWidth = 0.17 * r, c.lineCap = 'round', c.strokeStyle = paint, c.stroke();
}
function intake(c, look, throat) {
  c.save();
  if (look.belly) c.beginPath(), c.rect(-2, -2, 4, 2 + look.belly), c.clip();  // no room for more under the wing
  ball(c, 1, look.coat, look.shade);
  c.beginPath(), c.arc(0, 0, 0.955, 0, TAU), c.lineWidth = 0.022, c.strokeStyle = look.trim, c.stroke();
  duct(c, throat);
  if (look.belly) box(c, look.shade, -0.46, look.belly - 0.022, 0.92, 0.03);
  c.restore();
}
function duct(c, throat) {
  const shine = c.createLinearGradient(-0.7, -0.7, 0.7, 0.7);
  shine.addColorStop(0, '#fbfbf9'), shine.addColorStop(1, '#8d9496');
  disc(c, 0.92, shine);
  const wall = c.createLinearGradient(-0.6, -0.6, 0.6, 0.6);  // the far side of the duct catches the light
  wall.addColorStop(0, '#30373a'), wall.addColorStop(1, '#7d8587');
  disc(c, throat + 0.055, wall);
  disc(c, throat, metal.hole);
}

const drawFan = (a, look) => ({
  back(c) {
    intake(c, look, 0.8);
    around(c, 40, () => box(c, metal.deep, 0.3, -0.006, 0.5, 0.012));
  },
  glow: { from: 0.2, to: 0.52 },
  rotors: [{ radius: 0.8, paint(c) {
    handed(c, a, () => fanBlades(c, a.blades, 0.2, 0.785, look, a.blades > 30));
    ball(c, 0.225, '#4b5255', '#30363a', 0, 0, 0.14);
    handed(c, a, () => swirl(c, 0.19, '#f5f4ee'));
  } }],
});

// Concorde breathes through a square: sharp lips, and a duct that turns round on its way in.
function squareIntake(c, look) {
  box(c, look.shade, -0.87, -0.87, 1.74, 1.74, 0.05), box(c, look.coat, -0.87, -0.87, 1.68, 1.68, 0.05);
  box(c, look.trim, -0.815, -0.815, 1.63, 1.63, 0.02);
  const far = 0.6, near = 0.8;
  [['#596165', 0], ['#7d8587', 1], ['#8d9496', 2], ['#454c4f', 3]].forEach(([paint, side]) => {
    c.save(), c.rotate(side * TAU / 4), shape(c, paint, [[-near, -near], [near, -near], [far, -far], [-far, -far]]), c.restore();
  });
  disc(c, 0.79, '#30373a'), disc(c, 0.765, metal.hole);
}
// Two ramps in its roof, which come down at speed to slow the air.
function ramps(c) {
  box(c, metal.dark, -0.82, -0.84, 1.64, 0.4);
  shape(c, '#a7adae', [[-0.84, -0.84], [0.84, -0.84], [0.72, -0.56], [-0.72, -0.56]]);
  shape(c, '#6b7376', [[-0.72, -0.55], [0.72, -0.55], [0.68, -0.44], [-0.68, -0.44]]);
  box(c, metal.hole, -0.7, -0.445, 1.4, 0.03);
}
// The F-16's mouth, slung under the belly, which hides the top of the engine.
function mouth(c, look) {
  const lip = k => [[0, -0.5], [0.97 * k, -0.5], [k, -0.2], [1.02 * k, 0.94 * k], [0, 0.97 * k], [-1.02 * k, 0.94 * k], [-k, -0.2], [-0.97 * k, -0.5], [0, -0.5]];
  shape(c, look.shade, lip(1.06), true), shape(c, look.coat, lip(1.02), true), shape(c, metal.light, lip(0.96), true), shape(c, '#3a4144', lip(0.92), true);
  disc(c, 0.8, metal.hole);
}
function belly(c, look) {
  shape(c, look.shade, [[-1.35, -0.6], [-1, -0.68], [1, -0.68], [1.35, -0.6], [1, -0.46], [-1, -0.46]]);  // where the wings begin
  c.save(), c.beginPath(), c.rect(-1, -2, 2, 1.54), c.clip(), ball(c, 0.62, look.coat, look.shade, 0, -0.86), c.restore();
  shape(c, look.coat, [[-1.02, -0.46], [-0.96, -0.6], [-0.6, -0.72], [0.6, -0.72], [0.8, -0.6], [0.84, -0.46]]);
  ball(c, 0.3, '#7f8789', '#5d6567', 0, -0.92, 0.14);  // radar inside
  box(c, metal.hole, -0.95, -0.48, 1.9, 0.05, 0.02);  // the gap that keeps slow air out
}

// Low-bypass engines and turbojets: guide vanes that stand still, and the first row behind them.
const drawJet = (a, look) => ({
  back(c) {
    a.id === 'concorde' ? squareIntake(c, look) : a.id === 'f16' ? mouth(c, look) : intake(c, look, 0.8);
  },
  glow: { from: 0.22, to: a.id === 'concorde' ? 0.75 : 0.8 },
  rotors: [{ radius: 0.8, paint(c) {
    if (a.id === 'concorde') c.scale(0.95, 0.95);
    fanBlades(c, a.blades, 0.24, 0.785, look, a.id === 'b727');
  } }],
  front(c) {
    if (a.id === 'concorde') c.scale(0.95, 0.95);
    around(c, a.vanes, () => {
      box(c, metal.dark, 0.2, -0.004, 0.6, 0.026);
      box(c, metal.light, 0.2, -0.012, 0.6, 0.013);
    }, -TAU / 4);
    ball(c, 0.25, metal.light, metal.mid, 0, 0, 0.14);
    ball(c, 0.09, metal.mid, metal.dark, 0, 0, 0.14);
    if (a.id === 'concorde') ramps(c);
    if (a.id === 'f16') belly(c, look);
  },
});

// ----------------------------------------------------------------------- propellers

// One blade along +x; the lit half leads.
function propBlade(c, look) {
  const R = look.prop, w = look.chord, wood = look.wood;
  const end = look.square ? 0.92 : 0.45;  // of the full width, at the tip
  const half = side => {
    const p = [[0, 0], [0, side * 0.05], [0.16 * R, side * 0.05], [0.3 * R, side * 0.52 * w], [0.5 * R, side * 0.52 * w], [0.86 * R, side * 0.52 * w], [0.985 * R, side * end * 0.5 * w], [R, side * end * 0.4 * w], [R, 0]];
    return p;
  };
  shape(c, wood ? '#8d5b2c' : '#3a4043', half(1), true);
  shape(c, wood ? '#b57a40' : '#596165', half(-1), true);
  c.save(), c.beginPath(), c.rect(0.93 * R, -w, R, 2 * w), c.clip();
  shape(c, look.tip, half(1), true), shape(c, look.tip, half(-1), true);
  c.restore();
}
const propeller = (a, look, hub) => ({ radius: look.prop, paint(c) {
  around(c, a.blades, () => propBlade(c, look), -TAU / 4);
  hub(c);
} });
function spinner(c, look, coat = look.coat, shade = look.shade) {
  ball(c, look.nose, coat, shade, 0, 0, 0.12);
  ball(c, 0.42 * look.nose, '#ffffff55', '#ffffff18', -0.1 * look.nose, -0.1 * look.nose, 0.12);
}
function fins(c, x, y, w, h, n) {
  box(c, metal.hole, x, y, w, h, 0.05);
  for (let i = 0; i < n; ++i) box(c, i % 2 ? '#4a5153' : '#6b7375', x + 0.02, y + h * (i + 0.5) / (n + 0.2), w - 0.04, 0.35 * h / n);
}

const drawFlat = (a, look) => ({
  back(c) {
    const cowl = [[-1, -0.05], [-1, -0.62], [-0.42, -0.66], [0, -0.7], [0.42, -0.66], [1, -0.62], [1, -0.05], [1, 0.5], [0.55, 0.72], [0, 0.82], [-0.55, 0.72], [-1, 0.5], [-1, -0.05]];
    shape(c, look.shade, cowl, true);
    c.save(), c.beginPath(), c.rect(-1.2, -1, 2.08, 1.5), c.clip(), shape(c, look.coat, cowl, true), c.restore();
    box(c, look.trim, -0.985, 0.1, 1.97, 0.05);
    for (const side of [-1, 1]) fins(c, side * 0.6 - 0.27, -0.36, 0.54, 0.34, 5);
    box(c, metal.hole, -0.3, 0.38, 0.6, 0.2, 0.06);
    for (let i = 0; i < 5; ++i) box(c, '#4a5153', -0.27 + i * 0.12, 0.4, 0.05, 0.16);
    ball(c, 0.1, '#fdf6d8', '#cfc7a2', 0.72, 0.36);
    box(c, metal.dark, -0.62, 0.72, 0.15, 0.26, 0.05), box(c, metal.hole, -0.595, 0.9, 0.1, 0.1, 0.04);
  },
  glow: { spots: [[-0.545, 0.95, 0.13]] },
  rotors: [propeller(a, look, c => spinner(c, look))],
});

function cylinder(c, r0, r1, w, light, dark) {
  for (let i = 0; i < 7; ++i) box(c, i % 2 ? dark : light, r0 + (r1 - r0) * i / 7, -w * (0.8 + 0.2 * i / 7), (r1 - r0) / 7 + 0.004, 2 * w * (0.8 + 0.2 * i / 7), 0.01);
  box(c, light, r1 - 0.01, -0.55 * w, 0.07, 1.1 * w, 0.03);
}
const drawRadial = (a, look) => ({
  back(c) {
    ball(c, 1, look.coat, look.shade);
    disc(c, 0.86, metal.hole);
    if (a.id === 'corsair') around(c, 9, () => cylinder(c, 0.4, 0.76, 0.085, '#454c4f', '#2a3033'), -TAU / 4 + TAU / 18);
    around(c, 9, () => {
      box(c, '#767d7f', 0.26, -0.13, 0.5, 0.022), box(c, '#767d7f', 0.26, 0.108, 0.5, 0.022);  // pushrods
      cylinder(c, 0.36, 0.74, 0.1, '#8d9496', '#50585b');
    }, -TAU / 4);
    ball(c, 0.38, '#7f888b', '#555d60', 0, 0, 0.1);
    around(c, 9, () => disc(c, 0.022, metal.light, 0.33, 0), TAU / 18);
  },
  glow: { spots: a.id === 'corsair' ? [-1, 1].flatMap(s => [0.45, 0.62, 0.78].map(y => [s * 0.72, y, 0.11])) : [[-0.42, 0.92, 0.15]] },
  rotors: [propeller(a, look, c => (ball(c, 0.2, '#6b7376', '#474e51'), ball(c, look.nose, metal.light, metal.mid, 0, 0, 0.14)))],
});

const drawVee = (a, look) => ({
  back(c) {
    // Two banks of six under one narrow cowling, their stubs sticking out in the wind.
    for (const side of [-1, 1]) for (let i = 0; i < 6; ++i) {
      const x = side * (0.66 + 0.035 * i), y = -0.42 + 0.09 * i;
      box(c, i % 2 ? '#6b5647' : '#7d6552', side > 0 ? x : x - 0.2, y, 0.2, 0.07, 0.03);
      box(c, metal.hole, side > 0 ? x + 0.15 : x - 0.2, y + 0.012, 0.05, 0.046, 0.015);
    }
    const chin = a.id === 'mustang' ? 0.96 : 0.9;
    const cowl = [[0, -0.92], [0.72, -0.86], [0.78, -0.1], [0.8, 0.6], [0.34, chin], [0, chin + 0.06], [-0.34, chin], [-0.8, 0.6], [-0.78, -0.1], [-0.72, -0.86], [0, -0.92]];
    shape(c, look.shade, cowl, true);
    c.save(), c.beginPath(), c.rect(-1, -1, 1.55, 1.72), c.clip(), shape(c, look.coat, cowl, true), c.restore();
    box(c, look.shade, -0.24, 0.64, 0.48, 0.24, 0.1), box(c, metal.hole, -0.19, 0.68, 0.38, 0.15, 0.07);
  },
  glow: { spots: [-1, 1].flatMap(s => [0, 1, 2, 3, 4, 5].map(i => [s * (0.83 + 0.035 * i), -0.385 + 0.09 * i, 0.1])) },
  rotors: [propeller(a, look, c => spinner(c, look, a.id === 'mustang' ? look.trim : '#a9b39a', a.id === 'mustang' ? '#7c1a15' : '#84906f'))],
});

const drawRotary = (a, look) => ({
  back(c) {
    ball(c, 1, look.coat, look.shade);
    c.beginPath(), c.arc(0, 0, 0.93, 0, TAU), c.lineWidth = 0.05, c.strokeStyle = look.trim, c.stroke();
    disc(c, 0.86, metal.hole);
  },
  glow: { from: 0.5, to: 0.86 },
  // The cylinders go round with the propeller. That is the whole joke of a rotary.
  rotors: [{ radius: look.prop, paint(c) {
    around(c, 9, () => cylinder(c, 0.27, 0.74, 0.105, '#a3a9aa', '#5b6366'), -TAU / 4 + TAU / 36);
    ball(c, 0.3, '#8d9496', '#5b6366', 0, 0, 0.1);
    around(c, a.blades, () => propBlade(c, look), -TAU / 4);
    disc(c, 0.17, '#5f3c1b'), ball(c, look.nose, metal.light, metal.mid);
    around(c, 6, () => disc(c, 0.014, metal.dark, 0.135, 0));
  } }],
});

const drawTurboprop = (a, look) => ({
  back(c) {
    for (const side of a.id === 'pc12' ? [-1, 1] : []) {  // two exhaust stacks, like ears
      shape(c, '#6f7779', [[side * 0.6, -0.16], [side * 1.02, -0.3], [side * 1.1, -0.02], [side * 0.6, 0.2]]);
      shape(c, metal.hole, [[side * 0.98, -0.27], [side * 1.06, -0.27], [side * 1.1, -0.04], [side * 1.0, -0.04]]);
    }
    const chin = a.id === 'pc12' ? 0.94 : 1.0;
    const cowl = [[0, -0.8], [0.76, -0.78], [0.78, 0], [0.76, 0.7], [0.4, chin - 0.06], [0, chin], [-0.4, chin - 0.06], [-0.76, 0.7], [-0.78, 0], [-0.76, -0.78], [0, -0.8]];
    shape(c, look.shade, cowl, true);
    c.save(), c.beginPath(), c.rect(-1, -1, 1.5, 1.6), c.clip(), shape(c, look.coat, cowl, true), c.restore();
    box(c, metal.light, -0.42, 0.44, 0.84, 0.42, 0.2), box(c, metal.hole, -0.36, 0.5, 0.72, 0.31, 0.15);
  },
  glow: a.id === 'pc12' ? { spots: [[-1.04, -0.15, 0.2], [1.04, -0.15, 0.2]] } : { spots: [[0, 0.65, 0.34]] },
  rotors: [propeller(a, look, c => spinner(c, look, a.id === 'c130' ? '#4d5450' : metal.light, a.id === 'c130' ? '#343a37' : metal.mid))],
});

const drawContra = (a, look) => ({
  back(c) {
    ball(c, 1, look.coat, look.shade);
    disc(c, 0.88, metal.hole);
    around(c, 8, () => box(c, metal.dark, 0.6, -0.02, 0.3, 0.04), TAU / 16);
  },
  glow: { from: 0.6, to: 0.88 },
  rotors: [
    { ...propeller(a, { ...look, tip: '#8a1218' }, c => ball(c, 0.7, metal.mid, metal.dark)), against: true, rest: 0.545 },  // which spreads all eight when they stand
    propeller(a, look, c => spinner(c, look, metal.light, metal.mid)),
  ],
});

// ------------------------------------------------------------------ the odd ones out

const drawRotor = (a, look) => ({
  back(c) {
    c.translate(0, -0.06), c.scale(0.9, 0.9);
    box(c, look.trim, -0.62, 0.8, 0.05, 0.36), box(c, look.trim, 0.57, 0.8, 0.05, 0.36);  // skids
    box(c, metal.hole, -0.86, 1.14, 0.42, 0.05, 0.02), box(c, metal.hole, 0.44, 1.14, 0.42, 0.05, 0.02);
    box(c, look.shade, -0.32, -0.62, 0.64, 0.4, 0.12);  // gearbox and engine cowling, intakes either side
    ball(c, 0.12, metal.hole, metal.hole, -0.2, -0.42), ball(c, 0.12, metal.hole, metal.hole, 0.2, -0.42);
    const hull = [[0, -0.36], [0.72, -0.34], [0.84, 0.2], [0.92, 0.8], [0.4, 0.9], [0, 0.94], [-0.4, 0.9], [-0.92, 0.8], [-0.84, 0.2], [-0.72, -0.34], [0, -0.36]];
    shape(c, look.shade, hull, true);
    c.save(), c.beginPath(), c.rect(-1, -1, 1.56, 1.72), c.clip(), shape(c, look.coat, hull, true), c.restore();
    for (const s of [-1, 1]) {  // windscreens, door windows, chin bubbles
      shape(c, '#26302f', [[s * 0.03, -0.24], [s * 0.4, -0.26], [s * 0.6, -0.2], [s * 0.66, 0.1], [s * 0.68, 0.2], [s * 0.3, 0.2], [s * 0.03, 0.2]], true);
      shape(c, '#26302f', [[s * 0.14, 0.52], [s * 0.4, 0.5], [s * 0.6, 0.52], [s * 0.56, 0.72], [s * 0.34, 0.74], [s * 0.16, 0.72], [s * 0.14, 0.52]], true);
    }
    shape(c, '#4b5a58', [[-0.6, -0.16], [-0.44, -0.2], [-0.52, 0.16], [-0.64, 0.16]]);
    box(c, metal.dark, -0.045, -1.0, 0.09, 0.42), box(c, '#70777a', -0.045, -1.0, 0.04, 0.42);
    box(c, metal.dark, -0.4, -0.93, 0.8, 0.035, 0.02);
  },
  glow: { spots: [[-0.18, -0.44, 0.12], [0.18, -0.44, 0.12]] },
  // Seen edge-on the disc is a sliver, so you look at it from slightly below.
  rotors: [{ radius: 3, y: -0.98, tilt: 0.07, paint(c) {
    around(c, 2, () => (box(c, '#33392c', 0.1, -0.17, 2.88, 0.17), box(c, '#4d5540', 0.1, 0, 2.88, 0.16), box(c, '#e9b90c', 2.86, -0.17, 0.12, 0.33)));
    disc(c, 0.2, '#5b6366');
  } }],
});

const drawPulse = (a, look) => ({
  back(c) {
    box(c, look.shade, -0.12, 0.8, 0.24, 0.5);
    ball(c, 1, look.coat, look.shade);
    disc(c, 0.86, metal.light), disc(c, 0.83, metal.hole);
  },
  glow: { from: 0, to: 0.83 },
  rotors: [],
  front(c) {  // the grid that carries the flaps: they let air in, and no pressure out
    c.save(), c.beginPath(), c.arc(0, 0, 0.83, 0, TAU), c.clip();
    for (let i = -5; i <= 5; ++i) box(c, metal.dark, i * 0.15 - 0.022, -0.9, 0.044, 1.8), box(c, metal.mid, i * 0.15 - 0.022, -0.9, 0.016, 1.8);
    for (let i = -2; i <= 2; ++i) box(c, metal.mid, -0.9, i * 0.3 - 0.03, 1.8, 0.06), box(c, metal.light, -0.9, i * 0.3 - 0.03, 1.8, 0.018);
    c.restore();
  },
});

const drawings = { fan: drawFan, jet: drawJet, flat: drawFlat, radial: drawRadial, vee: drawVee, rotary: drawRotary, turboprop: drawTurboprop, contra: drawContra, rotor: drawRotor, pulse: drawPulse };

// ------------------------------------------------------------------- turning pictures

const empty = sheet => { if (sheet) sheet.width = sheet.height = 0; };
class Turning {
  constructor(rotor, unit) {
    Object.assign(this, { y: 0, tilt: 1, rest: 0 }, rotor);
    this.size = Math.min(1100, Math.ceil(2 * unit * (rotor.radius + 0.02)));
    this.scale = this.size / (2 * (rotor.radius + 0.02));
    const still = this.sheet(), c = still.getContext('2d');
    c.translate(this.size / 2, this.size / 2), c.scale(this.scale, this.scale);
    rotor.paint(c);
    this.blurred = [still];  // the one at i is smeared over TAU / 2^(levels - i)
  }
  sheet() {
    const s = document.createElement('canvas');
    s.width = s.height = this.size;
    return s;
  }
  level(i) {
    while (this.blurred.length <= i) {
      const from = this.blurred[this.blurred.length - 1], to = this.sheet(), c = to.getContext('2d');
      const angle = TAU / 2 ** (Turning.levels - this.blurred.length + 1);
      c.globalCompositeOperation = 'lighter', c.globalAlpha = 0.5;
      for (const side of [-0.5, 0.5]) {
        c.setTransform(1, 0, 0, 1, this.size / 2, this.size / 2);
        c.rotate(side * angle), c.drawImage(from, -this.size / 2, -this.size / 2);
      }
      this.blurred.push(to);
    }
    return this.blurred[i];
  }
  // Phones count the memory of pictures long after nobody needs them, unless told.
  free() { this.blurred.forEach(empty); }
  draw(c, angle, smear) {
    // At most one more level a frame, or the first would take half a second.
    const at = Math.min(Turning.levels, this.blurred.length, Math.max(0, Turning.levels + Math.log2(Math.abs(smear) / TAU + 1e-9)));
    const low = Math.floor(at), rest = at - low;
    c.save(), c.translate(0, this.y), c.scale(1, this.tilt), c.rotate(this.against ? -angle - this.rest : angle);
    const r = this.size / 2 / this.scale;
    c.drawImage(this.level(low), -r, -r, 2 * r, 2 * r);
    if (rest > 0.02) c.globalAlpha = rest, c.drawImage(this.level(low + 1), -r, -r, 2 * r, 2 * r);
    c.restore();
  }
}
Turning.levels = 9;

const atRest = { turns: 0, gauges: [] };  // until the engines say something
// Where in the blink of an eye the share x of all light has come in, from -0.5 to 0.5.
const bell = x => { let y = x - 0.5; for (let i = 0; i < 8; ++i) y -= (y + Math.sin(TAU * y) / TAU + 0.5 - x) / (1.05 + Math.cos(TAU * y)); return y; };
const kBlink = 0.06;  // s, over which the eye gathers light for the solid engine, most of it in the middle
// What is left of a flicker of `hertz` once the eye has gathered it.
const left = hertz => { const x = Math.abs(hertz) * kBlink; return x < 1e-3 ? 1 : Math.abs(x - 1) < 1e-3 ? 0.5 : Math.abs(Math.sin(Math.PI * x) / (Math.PI * x) / (1 - x * x)); };

class Picture {
  constructor(canvas) {
    this.canvas = canvas, this.c = canvas.getContext('2d');
    this.angle = 0, this.turns = 0, this.gain = 0, this.heat = 0, this.flash = 0;
    this.lag = 0.7;      // s, by which the drawing trails the engine
    this.quiet = false;  // before there is any sound: no dial, and then a gentle beginning
    this.state = atRest;
    this.finest = 2;  // canvas pixels to a CSS pixel, at most
    this.tries = 3;   // how often the graphics chip may fail us
    this.framed = 0;  // when the page last asked for a picture
    this.slow = 0;    // ms of late frames, more or less in a row
    this.crisp = 1;   // from the pictures of the running fan to the one at rest, 0 to 1
  }
  // `place`: where on the canvas the engine goes, in CSS pixels.
  show(aircraft, place) {
    const look = looks[aircraft.id] || airliner;
    const same = this.aircraft === aircraft;
    this.aircraft = aircraft, this.place = place;
    const sharp = Math.min(this.finest, window.devicePixelRatio || 1);
    this.canvas.width = Math.round(place.width * sharp), this.canvas.height = Math.round(place.height * sharp);
    this.sharp = sharp;
    if (!same) this.angle = this.turns = this.gain = this.heat = this.flash = 0, this.crisp = 1, this.burning = this.held = undefined, this.state = atRest;
    this.font = getComputedStyle(this.canvas).fontFamily;
    this.colour = Object.fromEntries(['ink', 'track', 'line', 'concrete'].map(name => [name, colourOf(this.canvas, `var(--${name})`)]));
    this.drawing = drawings[aircraft.kind](aircraft, look);
    (this.rotors || []).forEach(r => r.free()), empty(this.back), empty(this.front);
    this.rotors = [], this.back = this.front = undefined;
    if (this.solid(!same)) return;
    this.rotors = this.drawing.rotors.map(r => new Turning(r, place.unit * sharp));
    this.back = this.layer(c => {
      c.save(), c.translate(0.09, 0.11), c.globalAlpha = 0.28;  // its shadow on the concrete
      const s = this.layer(this.drawing.back), g = s.getContext('2d');
      g.setTransform(1, 0, 0, 1, 0, 0), g.globalCompositeOperation = 'source-in', g.fillStyle = '#000', g.fillRect(0, 0, s.width, s.height);
      const u = place.unit * sharp;
      c.drawImage(s, -place.x * sharp / u, -place.y * sharp / u, s.width / u, s.height / u);
      empty(s);
      c.restore();
      this.drawing.back(c);
    });
    this.front = this.drawing.front && this.layer(this.drawing.front);
  }

  layer(draw) {
    const s = document.createElement('canvas');
    s.width = this.canvas.width, s.height = this.canvas.height;
    const c = s.getContext('2d');
    this.centre(c), draw(c);
    return s;
  }
  centre(c) {
    const u = this.place.unit * this.sharp;
    c.setTransform(u, 0, 0, u, this.place.x * this.sharp, this.place.y * this.sharp);
  }

  // ------------------------------------------------ the engine from the graphics chip

  // Gets it ready, if this aircraft has one and this device can. False for the plain drawing.
  solid(fresh) {
    const wanted = this.real = this.tries > 0 && Render.knows(this.aircraft);
    if (this.render && (fresh || !wanted)) this.work = this.before = undefined, this.render.free(), this.shown = 0;
    if (!wanted) return false;
    if (!this.render) {
      try {
        this.render = new Render();
      } catch {
        return this.tries = 0, this.real = false;
      }
      this.render.canvas.addEventListener('webglcontextlost', () => this.lost());
      fresh = true;
    }
    if (fresh) this.work = this.prepare(), this.shown = 0;
    else if (this.render.unit && this.render.unit !== this.unit()) clearTimeout(this.later), this.later = setTimeout(() => (this.work = this.resize(), this.warm()), 200);
    this.back = this.layer(c => {
      const shade = c.createRadialGradient(0.1, 0.14, 0.72, 0.1, 0.14, 1.17);
      [0.34, 0.3, 0.17, 0.06, 0].forEach((a, i) => shade.addColorStop(i / 4, `rgba(20,20,16,${a})`)), disc(c, 1.2, shade, 0.1, 0.14);
    });
    this.warm();
    return true;
  }
  unit() { return Math.round(this.place.unit * this.sharp); }
  *prepare() { yield* this.render.prepare(this.aircraft), yield* this.resize(); }
  *resize() {
    const { render } = this;
    if (this.shown) {  // what there was has to do until there is something better
      const c = (this.before = document.createElement('canvas')).getContext('2d');
      this.before.width = this.before.height = render.size, c.drawImage(this.model(), 0, 0);
    }
    render.resize(this.unit());
    let ready = false;
    for (const step of render.paint(this.angle)) {
      if (!ready && render.taken.body && (!this.before || !this.turns || render.taken.even > 11)) ready = true, this.shown = this.shown || 1e-3, empty(this.before), this.before = undefined, this.dirty = true;
      yield step;
    }
  }
  lost() {
    --this.tries, this.render = this.work = this.before = undefined, this.shown = 0;
    const tries = this.tries;
    this.tries = 0, this.show(this.aircraft, this.place), this.repaint();
    setTimeout(() => (this.tries = tries, this.show(this.aircraft, this.place), this.repaint()), 1500);
  }
  repaint() { if (performance.now() - this.framed > 60) this.paint(false); }
  // Works off what is to be done, a little in every frame, until nothing is left.
  warm() { this.warming ||= requestAnimationFrame(() => (this.warming = 0, this.step())); }
  step() {
    const { render } = this, began = performance.now(), most = this.quiet || !this.turns ? 40 : 9;
    if (!render || !this.shown && !this.work) return;
    if (render.fine && this.turns && this.pass > 12) return;  // the last polish can wait until the fan stands
    let more = true;
    try {
      for (let n = 0; more && performance.now() - began < most && (n < 1 || performance.now() - began < most / 2 || this.pass < 4); ++n) {
        const before = performance.now();
        const rough = !this.turns && render.rough(this.angle);
        if (this.work && !(rough && render.fine)) {
          const { done, value } = this.work.next();
          if (done) this.work = undefined;
          if (value === 'wait') break;
        } else if (rough) render.still(this.angle), this.dirty = true;
        else if (render.taken.body < 16) render.add('body', this.angle, render.taken.body + 1), this.dirty = true;
        else more = false;
        render.finish();
        if (render.size) this.pass = (this.pass || performance.now() - before) * 0.8 + 0.2 * (performance.now() - before), render.slow = this.pass > 25;
      }
    } catch (error) {
      if (!render.gl.isContextLost()) this.tries = 0, this.render = this.work = this.before = undefined, this.shown = 0, this.show(this.aircraft, this.place), this.repaint(), console.warn(error);
      return;
    }
    if (this.dirty && (!this.turns || this.shown < 1)) this.dirty = false, this.repaint();
    if (more) this.warm();
  }
  // The engine as it looks now.
  model() {
    if (this.before) return this.before;
    const { render, turns } = this, sweep = TAU * Math.abs(turns) * kBlink, steps = sweep / render.pitch * render.layers;
    // Near rest the blades are drawn afresh, if the device is quick enough: between two pictures would be a blur.
    let drawn = 0;
    if (!turns) {
      drawn = this.crisp * this.crisp * (3 - 2 * this.crisp);
      if (render.stillAt !== this.angle) do render.still(this.angle); while (this.pass < 3 && render.taken.still < 4);
      if (render.rough(this.angle)) this.warm();
    }
    if (turns && steps < 5.5 && this.pass < 3) {
      for (let i = 0; i < 4; ++i) render.add('still', this.angle + sweep * bell((i + 0.5) / 4), i + 1);
      drawn = Math.min(1, (5.5 - steps) / 2);
    }
    const heat = 0.25 * this.heat + this.flash;  // by daylight there is little to see of it once the engine runs
    return render.compose({ angle: this.angle, sweep, drawn, heat, wobble: [0.045, 0.03, 0.03].map((w, i) => w * left((i + 1) * turns)) });
  }

  // One frame, `dt` seconds after the last. False when nothing moves any more.
  frame(dt, calm) {
    if (!this.aircraft) return false;
    const now = performance.now(), gap = now - this.framed;
    this.framed = now;
    // Where even the coarse picture stutters, the plain drawing serves better.
    if (this.real && this.sharp <= 1 && (!this.work || this.render.fine) && this.turns && gap < 1000) this.slow = gap > 60 ? this.slow + gap : Math.max(0, this.slow - 2 * gap);
    if (this.slow > 4000) this.slow = this.tries = 0, this.show(this.aircraft, this.place);
    const moving = this.move(dt, calm);
    this.paint(calm);
    if (this.work && !this.turns) this.warm();
    return moving || this.shown > 0 && this.shown < 1;
  }
  move(dt, calm) {
    const s = this.state, wanted = this.aircraft.kind === 'pulse' ? 0 : s.turns;
    this.lag = this.quiet ? 0.7 : 0.12 + (this.lag - 0.12) * Math.exp(-dt / 0.8);
    // The engines report now and then; a wheel of some weight makes a smooth turn of it.
    // Their last quarter turn a second is left to the wheel itself: friction slows it
    // evenly, the gears behind it take up their play, and it rocks back a hair.
    const free = wanted < 0.25 && this.turns < 0.26 && this.gain <= 0 && this.turns > wanted - 0.05 && (this.turns !== 0 || wanted === 0);
    if (!free) {
      const k = 1 / this.lag, off = this.turns - wanted, by = (this.gain + k * off) * dt, fade = Math.exp(-k * dt);
      this.turns = wanted + (off + by) * fade, this.gain = (this.gain - k * by) * fade, this.held = undefined;
    } else if (this.turns && this.held === undefined) {
      this.gain = Math.min(-0.03, Math.max(-0.2, this.gain)), this.turns = Math.max(0.011, this.turns + this.gain * dt);
      if (this.turns < 0.012) this.held = this.angle, this.gain = 0;
    } else if (this.turns) {
      const push = this.aircraft.clockwise ? 1 : -1, off = (this.angle - this.held) * push;
      for (let i = 0; i < 4; ++i) this.turns -= (1.5 * off + 1.9 * this.turns) * dt / 4;
      if (Math.abs(off) < 4e-4 && Math.abs(this.turns) < 3e-4) this.turns = 0;
    }
    if (Math.abs(this.turns) < 1e-5) this.turns = 0;
    if (!calm) this.angle = (this.angle + (this.aircraft.clockwise ? 1 : -1) * TAU * this.turns * dt) % TAU;
    else if (this.held !== undefined) this.turns = 0;
    // A propeller comes to rest where it hides neither the name nor the dial.
    const pitch = TAU / this.aircraft.blades, rest = (looks[this.aircraft.id] || {}).rest || { 2: 0.5, 3: 0.25, 4: -0.45 }[this.aircraft.blades];
    if (rest && this.turns < 0.15) {
      const target = rest + Math.round((this.angle - rest) / pitch) * pitch;
      this.angle += (target - this.angle) * (this.turns ? 1 - Math.exp(-dt * 1.5) : 1);
    }

    const gas = s.gauges.find(g => g.limit);
    const heat = s.burning && gas ? Math.min(1, 0.25 + 0.75 * gas.fraction) : 0;
    if (s.burning && this.burning === false) this.flash = 1;  // it has lit
    this.burning = s.burning;
    this.flash *= Math.exp(-dt / 0.5);
    this.heat += (heat - this.heat) * (1 - Math.exp(-dt / 0.35));
    if (this.shown) this.shown = Math.min(1, this.shown + dt / 0.25);
    this.crisp = this.turns ? this.pass < 3 ? 1 : 0 : Math.min(1, this.crisp + dt / 0.5);
    return this.turns !== 0 || this.crisp < 1 || wanted > 0 || this.flash > 0.01 || Math.abs(heat - this.heat) > 0.01;
  }
  paint(calm) {
    const { c, canvas } = this;
    c.setTransform(1, 0, 0, 1, 0, 0), c.globalAlpha = 1;
    c.clearRect(0, 0, canvas.width, canvas.height);
    c.drawImage(this.back, 0, 0);
    this.centre(c);
    if (this.real) {
      if (this.quiet && this.shown) this.shown = 1;
      if (!(this.shown >= 1)) this.blurred();
      if (this.shown) c.globalAlpha = this.shown, c.drawImage(this.model(), -Render.margin, -Render.margin, 2 * Render.margin, 2 * Render.margin), c.globalAlpha = 1;
    } else {
      this.glow(Math.min(1, this.heat * (calm ? 1 : 0.92 + 0.08 * Math.random()) + 0.9 * this.flash));
      for (const r of this.rotors) r.draw(c, this.angle, TAU * this.turns * kEye);
      c.setTransform(1, 0, 0, 1, 0, 0);
      if (this.front) c.drawImage(this.front, 0, 0);
      this.centre(c);
    }
    if (!this.quiet) this.scale(this.state);
  }
  // The moment before the first picture is done: the same engine, but out of focus.
  blurred() {
    const { c } = this, g = c.createRadialGradient(-0.02, 0, 0, 0, 0, 1);
    [[0, '#33363a'], [0.16, '#2c2f32'], [0.24, '#3a3b3b'], [0.6, '#5b5a57'], [0.7, '#8c8b86'], [0.78, '#b9bbbb'], [0.86, '#c9d0d8'], [0.93, '#dfe0de'], [0.97, '#dfdfdb'], [1, 'rgba(223,223,219,0)']].forEach(p => g.addColorStop(...p));
    disc(c, 1, g);
  }

  // Fire, or metal hot enough to shine, behind whatever stands in front of it.
  glow(level) {
    if (level < 0.01) return;
    const { c } = this, g = this.drawing.glow;
    const blob = (x, y, from, to) => {
      const fire = c.createRadialGradient(x, y, from, x, y, to);
      fire.addColorStop(0, `rgba(255,196,92,${level})`), fire.addColorStop(0.45, `rgba(240,92,24,${0.85 * level})`), fire.addColorStop(1, 'rgba(160,20,8,0)');
      disc(c, to, fire, x, y);
    };
    if (g.spots) g.spots.forEach(([x, y, r]) => blob(x, y, 0, r));
    else blob(0, 0, g.from, g.to);
  }

  // The dial that matters in a start, painted around the engine: the speed of
  // what the starter turns, and the mark where the fuel belongs.
  scale(s) {
    const { c, colour } = this, from = 0.375 * TAU, sweep = 0.75 * TAU, r = 1.2;
    const g = ['N3', 'N2', 'NG', 'RPM', 'PULSE', 'N1'].map(n => s.gauges.find(g => g.label === n)).find(Boolean);
    if (!g) return;
    const arc = (a, b, width, paint, radius = r) => (c.beginPath(), c.arc(0, 0, radius, from + sweep * a, from + sweep * b), c.lineWidth = width, c.strokeStyle = paint, c.lineCap = 'butt', c.stroke());
    arc(0, 1, 0.075, colour.track);
    if (g.fraction > 0.002) arc(0, g.fraction, 0.075, colour.ink);
    for (let i = 0; i <= 10; ++i) arc(i / 10 - 0.0012, i / 10 + 0.0012, 0.05, colour.ink, r + 0.065);
    if (g.mark) {
      arc(g.mark - 0.009, g.mark + 0.009, 0.2, '#191b1a'), arc(g.mark - 0.0055, g.mark + 0.0055, 0.18, colour.line);
      const at = from + sweep * g.mark, px = 1 / this.place.unit;
      c.font = `700 ${15 * px}px ${this.font}`, c.fillStyle = colour.ink, c.textBaseline = 'middle';
      c.textAlign = Math.cos(at) < 0 ? 'right' : 'left';
      this.letter(s.fuelWord || 'fuel', ...polar(r + 0.14, at));
    }
    const px = 1 / this.place.unit;
    c.fillStyle = colour.ink, c.textAlign = 'center', c.textBaseline = 'middle';
    c.font = `700 ${Math.max(17, 0.13 * this.place.unit) * px}px ${this.font}`;
    this.letter(`${g.label} ${g.value < 100 && g.unit === '%' ? g.value.toFixed(1) : Math.round(g.value)}${g.unit ? ' ' + g.unit : ''}`, 0, 1.2);
  }
  letter(text, x, y) {  // with an edge of concrete, for whatever is behind it
    const { c } = this;
    c.strokeStyle = this.colour.concrete, c.lineWidth = 5 / this.place.unit, c.lineJoin = 'round';
    c.strokeText(text, x, y), c.fillText(text, x, y);
  }
}

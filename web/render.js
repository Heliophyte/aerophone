// The engine as a solid thing in daylight, drawn by the graphics chip. This file holds
// the building blocks, the light, the stuff things are made of, the painting and the
// blur of motion. What the engines look like stands in the files models-*.js.
//
// x points right, y up, z out of the picture towards you. Angles run clockwise from the
// top, as you see them. Every model has a scale of its own.
//
// What stands still is one picture. What turns is kept as a block of numbers: radius x
// place between one blade and the next x direction on the clock face. All blades are
// alike and the light stands still, so that block knows what any point of the disc shows
// at any moment. A running propeller is a sum along the second of these: exactly what an
// eye adds up while the blades pass, at any speed, and sharp again when they stand.
let Render, shapes;
const models = {};
{
const TAU = 2 * Math.PI, rad = Math.PI / 180;

// ----------------------------------------------------------------------- the shapes

// A model is made of parts, a part is a sheet: a function from u and v, both from 0 to 1,
// to a point. Seen from the front, u runs clockwise and v from the tip outwards and back;
// then the sheet faces you. `inside` turns it over. All blocks below return lists of parts.
const mix = (a, b, t) => a + (b - a) * t, clamp = (x, a = 0, b = 1) => Math.min(b, Math.max(a, x));
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const norm = a => { const l = Math.hypot(...a); return a.map(x => x / l); };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];

// A smooth curve through the values of a list, evenly spaced.
const spline = (list, s) => {
  const x = clamp(s) * (list.length - 1), i = Math.min(Math.floor(x), list.length - 2), t = x - i;
  const [a, b, c, d] = [-1, 0, 1, 2].map(k => list[i + k] ?? (k < 0 ? 2 * list[0] - list[1] : 2 * list[list.length - 1] - list[list.length - 2]));
  return b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
};
// The same through points, as far apart as they like. A point given twice is a sharp
// edge, so this returns a list of smooth pieces: functions of 0 to 1.
const curve = points => {
  const runs = [[points[0]]];
  points.slice(1).forEach((p, i) => p.every((x, k) => x === points[i][k]) ? runs.push([p]) : runs[runs.length - 1].push(p));
  return runs.filter(r => r.length > 1).map(r => {
    const n = r.length - 1, end = (a, b) => a.map((x, k) => 2 * x - b[k]), all = [end(r[0], r[1]), ...r, end(r[n], r[n - 1])];
    const gap = all.slice(1).map((p, i) => Math.max(Math.sqrt(Math.hypot(...p.map((x, k) => x - all[i][k]))), 1e-6));
    const f = s => {
      const x = clamp(s) * n, i = Math.min(Math.floor(x), n - 1), t = x - i, [a, b, c, d] = all.slice(i, i + 4), [p, q, o] = gap.slice(i, i + 3);
      return b.map((y, k) => {
        const m = q * ((y - a[k]) / p - (c[k] - a[k]) / (p + q) + (c[k] - y) / q), e = q * ((c[k] - y) / q - (d[k] - y) / (q + o) + (d[k] - c[k]) / o);
        return y + t * (m + t * (3 * (c[k] - y) - 2 * m - e + t * (2 * (y - c[k]) + m + e)));
      });
    };
    return f.steps = n, f;
  });
};
const lengthOf = (f, steps = 24) => { let l = 0, a = f(0); for (let i = 1; i <= steps; ++i) { const b = f(i / steps); l += Math.hypot(...b.map((x, k) => x - a[k])), a = b; } return l; };

const sheet = part => [{ stuff: 'gloss', across: 12, along: 12, size: [1, 1], from: 0, to: 1, ...part }];
// Pieces that follow each other share one skin, by their lengths.
const strung = (list, wide, make) => {
  const long = list.map(f => lengthOf(f)), all = long.reduce((a, b) => a + b);
  let at = 0;
  return list.flatMap((f, i) => sheet({ size: [wide, all], from: at / all, to: (at += long[i]) / all, ...make(f) }));
};

// A body of rotation. line: points [radius, z] from the tip outwards and back, or a
// function of 0 to 1. `part` of the turn: [0, 0.5] is the right half. shape(p, angle, v)
// may move the points.
const lathe = ({ line, across = 96, along = 5, part = [0, 1], shape, ...rest }) => {
  const list = typeof line === 'function' ? [Object.assign(s => line(s), { steps: 1 })] : curve(line);
  const most = Math.max(...list.flatMap(f => [0, 0.25, 0.5, 0.75, 1].map(s => f(s)[0])));
  return strung(list, TAU * most * (part[1] - part[0]), f => ({
    across, along: along * f.steps, ...rest, line: f,
    at(u, v) { const [r, z] = f(v), a = TAU * mix(...part, u), p = [r * Math.sin(a), r * Math.cos(a), z]; return shape ? shape(p, a, v) : p; },
  }));
};
// Skin over rings that need not be round. A ring: { x, y, z } of its middle, half its
// width, how far it reaches up and down, and how square it is above and below: 2 is an
// ellipse, 4 a box with round corners. What a ring does not say it has from the one before.
const loft = ({ rings, across = 96, along = 5, shape, ...rest }) => {
  let last = { x: 0, y: 0, z: 0, wide: 1, n: 2 };
  const full = rings.map(r => {
    last = { ...last, ...r };
    if (r.up !== undefined && r.down === undefined) last.down = r.up;
    if (r.n !== undefined && r.m === undefined) last.m = r.n;
    const { x, y, z, wide, up = wide, down = up, n, m = n } = last;
    return [x, y, z, wide, up, down, n, m];
  });
  return strung(curve(full), TAU * Math.max(...full.map(r => (r[3] + (r[4] + r[5]) / 2) / 2)), f => ({
    across, along: along * f.steps, ...rest, ring: f,
    at(u, v) {
      const [x, y, z, wide, up, down, n, m] = f(v), a = TAU * u, s = Math.sin(a), c = Math.cos(a), k = Math.max(c > 0 ? n : m, 1);
      const r = Math.max(wide, 0) < 1e-6 ? 0 : (Math.abs(s / wide) ** k + Math.abs(c / Math.max(c > 0 ? up : down, 1e-6)) ** k) ** (-1 / k), p = [x + r * s, y + r * c, z];
      return shape ? shape(p, a, v) : p;
    },
  }));
};
// How far forward a loft or lathe reaches at x, y: where to put a screw, a lamp, an intake.
const onto = (parts, x, y) => {
  for (const { ring, line } of parts) {
    const out = v => {
      if (line) return Math.hypot(x, y) - line(v)[0];
      const [a, b, , wide, up, down, n, m] = ring(v), above = y > b, k = above ? n : m;
      return Math.abs((x - a) / Math.max(wide, 1e-6)) ** k + Math.abs((y - b) / Math.max(above ? up : down, 1e-6)) ** k - 1;
    };
    if ((ring || line) && out(0) <= 0) return (line || ring)(0)[line ? 1 : 2];
    for (let i = 0; i < 60 && (ring || line); ++i) if (out(i / 60) > 0 && out((i + 1) / 60) <= 0) {
      let [a, b] = [i / 60, (i + 1) / 60];
      for (let k = 0; k < 20; ++k) out((a + b) / 2) > 0 ? a = (a + b) / 2 : b = (a + b) / 2;
      return (line || ring)(b)[line ? 1 : 2];
    }
  }
  return 0;
};

// A tube along a path of points. r: its radius, or a list of radii. ends: 'round', 'flat',
// 'open' with a dark inside, or nothing. squash: how thick it is the other way. slant: how far
// the edge of its end that is next to you stands back, in radii, so that you look into it.
const tube = ({ path, r = 0.02, across = 16, along = 5, ends = 'round', squash = 1, slant = 0, dark = 'soot', ...rest }) => {
  const line = curve(path)[0], radii = [r].flat(), steps = 40, frames = [];
  let side = [1, 0, 0];
  for (let i = 0; i <= steps; ++i) {  // carried along, so that it does not twist
    const go = norm(line(Math.min(1, i / steps + 1e-3)).map((x, k) => x - line(Math.max(0, i / steps - 1e-3))[k]));
    if (!i && Math.abs(go[0]) > 0.9) side = [0, 1, 0];
    side = norm(side.map((x, k) => x - dot(side, go) * go[k])), frames.push([side, cross(go, side), go]);
  }
  const thick = s => radii.length > 1 ? spline(radii, s) : r, long = lengthOf(line);
  const at = (s, a, k, off = 0) => {  // k: of the radius; off: beyond the end
    const p = line(s), [x, y, z] = frames[Math.round(clamp(s) * steps)], t = thick(s) * k, c = t * Math.cos(a), d = -t * squash * Math.sin(a), back = off - slant * (x[2] * c + y[2] * d) * clamp(2 * s - 1);
    return p.map((q, i) => q + x[i] * c + y[i] * d + z[i] * back);
  };
  const flat = (s, sign) => sheet({ across, along: ends === 'round' ? 4 : 1, size: [1, 1], ...rest, at: (u, v) => {
    const k = ends === 'round' ? Math.sin(v * TAU / 4) : v;
    return at(s, sign * TAU * u, k, ends === 'round' ? sign * Math.cos(v * TAU / 4) * thick(s) : 0);
  } });
  const wall = sheet({ across, along: along * line.steps, size: [TAU * thick(0), long], ...rest, at: (u, v) => at(1 - v, TAU * u, 1) });
  if (ends === 'open') wall.push(
    ...sheet({ across, along: 1, ...rest, at: (u, v) => at(1, TAU * u, mix(0.86, 1, v)) }),
    ...sheet({ across, along: 4, ...rest, skin: undefined, stuff: dark, at: (u, v) => at(mix(0.45, 1, v), TAU * u, 0.86) }),
    ...sheet({ across, along: 1, ...rest, skin: undefined, stuff: dark, at: (u, v) => at(0.45, TAU * u, 0.86 * v) }));
  else if (ends) wall.push(...flat(1, 1), ...flat(0, -1));
  return wall;
};

// A box around the origin with rounded edges.
const box = ({ size: [w, h, d], round = 0.15 * Math.min(w, h, d), ...rest }) => {
  const edge = Math.min(w, h) / 2, prof = [[edge, d / 2], [round, d / 2], ...[1, 2].map(i => [round * (1 - Math.sin(i * TAU / 12)), d / 2 - round * (1 - Math.cos(i * TAU / 12))]), [0, d / 2 - round]];
  const rim = [...prof, ...prof.map(([a, z]) => [a, -z]).reverse()], n = rim.length - 1;
  const at = (u, v) => {
    const j = Math.min(Math.floor(v * n), n - 1), [a, z] = rim[j].map((x, k) => mix(x, rim[j + 1][k], v * n - j)), W = w / 2 - a, H = h / 2 - a, r = clamp(round - a, 0, Math.min(W, H));
    const q = u * 4, side = Math.min(Math.floor(q), 3), t = q - side, X = side % 2 ? H - r : W - r, Y = side % 2 ? W : H, e = clamp((t - 0.3) / 0.4) * TAU / 4;
    // One quarter: along the edge, round the corner, and to the middle of the next edge.
    const a0 = t < 0.3 ? X * t / 0.3 : X + r * Math.sin(e), b0 = t < 0.3 ? Y : t < 0.7 ? Y - r + r * Math.cos(e) : (Y - r) * (1 - (t - 0.7) / 0.3);
    const [x, y] = [[a0, b0], [b0, -a0], [-a0, -b0], [-b0, a0]][side];
    return [x, y, z];
  };
  return sheet({ across: 40, along: n, size: [2 * (w + h), d], ...rest, at });
};
const ball = ({ r = 0.1, across = 24, along = 12, ...rest }) => sheet({ across, along, size: [TAU * r, r * TAU / 2], ...rest, at: (u, v) => { const a = TAU * u, b = v * TAU / 2; return [r * Math.sin(b) * Math.sin(a), r * Math.sin(b) * Math.cos(a), r * Math.cos(b)]; } });
// A flat sheet facing you inside an outline: { x, y, z, wide, up, down, n, m } as in a loft.
const plate = ({ ring = {}, ...rest }) => loft({ rings: [{ ...ring, wide: 1e-4, up: 1e-4 }, ring], along: 1, across: 48, ...rest });

// An opening with a rounded lip in the skin of `on`, a loft or lathe: a superellipse at x, y
// with half widths wide and high. lip: how thick its edge is; proud: how far that stands
// out, in lips; deep: of the duct behind it, which narrows by `taper`. Returns its parts,
// and the hole for the model's `cuts`; the skin it goes through needs `cut: true`.
const mouth = ({ on, x = 0, y = 0, wide, high = wide, n = 3, spin = 0, lip = 0.03, proud = 0.3, deep = 0.5, taper = 0.7, stuff = 'gloss', lining = 'dark' }) => {
  const c = Math.cos(spin * rad), s = Math.sin(spin * rad), steps = 72;
  const at = (a, k) => {  // k: so far outside the edge
    const p = Math.sin(a), q = Math.cos(a), r = (Math.abs(p / (wide + k)) ** n + Math.abs(q / (high + k)) ** n) ** (-1 / n);
    return [x + r * (p * c + q * s), y + r * (q * c - p * s)];
  };
  const [edge, around] = [0, lip].map(k => Array.from({ length: steps }, (_, i) => onto(on, ...at(i / steps * TAU, k)))), back = Math.min(...edge) - deep;
  const level = (u, k = 0) => { const i = u * steps, j = Math.floor(i), z = list => mix(list[j % steps], list[(j + 1) % steps], i - j); return mix(z(edge), z(around), clamp(k, 0, 1.2)); };
  const [rim] = curve([[-1, -2.4], [-0.85, -1], [-0.4, proud - 0.4], [0.25, 0.95 * proud], [0.8, 0.4 * proud], [1.15, -0.2]]);
  return {
    hole: { x, y, wide: wide + 0.3 * lip, high: high + 0.3 * lip, n, spin },
    parts: [
      ...sheet({ stuff, across: steps, along: 14, at: (u, v) => { const [k, z] = rim(v); return [...at(u * TAU, k * lip), level(u, k) + z * lip]; } }),
      ...sheet({ stuff: lining, across: steps, along: 5, at: (u, v) => { const p = at(u * TAU, -lip), t = mix(taper, 1, v); return [x + (p[0] - x) * t, y + (p[1] - y) * t, mix(back, level(u) - 2.2 * lip, v)]; } }),
    ],
  };
};

// A cylinder with cooling fins, standing on the origin and pointing up.
const barrel = ({ r = 0.1, high = 0.4, fins = 14, deep = 0.35 * r, thin = 0.35, across = 32, ...rest }) => turn(lathe({
  across, along: 4 * fins, ...rest,
  line: v => {  // from the top down: disc, then fin after fin
    if (v === 0) return [0, high];
    const x = v * fins, f = x - Math.floor(x), t = Math.min(f, 1 - f) * 2;  // 0 in a gap, 1 on a fin
    return [r - deep * (1 - clamp((t - (1 - thin) + 0.1) / 0.2)), high * (1 - v)];
  },
}), { tilt: -90 });
const bolt = ({ r = 0.012, high = r, stuff = 'steel', ...rest } = {}) => lathe({ stuff, across: 12, along: 1, ...rest, line: [[0, high], [0.8 * r, high], [r, 0.75 * high], [r, 0]] });

// Sets parts down elsewhere: first scaled, then nosing down by `tilt`, swung to the
// right by `yaw`, turned clockwise by `spin` (all in degrees), and moved to `to`.
const turn = (parts, { to = [0, 0, 0], tilt = 0, yaw = 0, spin = 0, scale = 1 }) => {
  const [a, b, c] = [tilt, yaw, -spin].map(x => x * rad), [sa, ca, sb, cb, sc, cc] = [Math.sin(a), Math.cos(a), Math.sin(b), Math.cos(b), Math.sin(c), Math.cos(c)], S = [scale].flat();
  const move = p => {
    let [x, y, z] = p.map((q, i) => q * (S[i] ?? S[0]));
    [y, z] = [y * ca - z * sa, y * sa + z * ca], [x, z] = [x * cb + z * sb, z * cb - x * sb], [x, y] = [x * cc - y * sc, x * sc + y * cc];
    return [x + to[0], y + to[1], z + to[2]];
  };
  return parts.map(p => ({ ...p, at: (u, v) => move(p.at(u, v)), ring: undefined, line: undefined }));
};
// n times around the axis, the first at `from` degrees. parts may be a function of the number.
const ring = (n, parts, from = 0) => Array.from({ length: n }, (_, i) => turn(typeof parts === 'function' ? parts(i) : parts, { spin: from + 360 * i / n })).flat();
// The mirror image, left for right.
const mirrored = parts => parts.map(p => ({ ...p, inside: !p.inside, at: (u, v) => { const [x, y, z] = p.at(u, v); return [-x, y, z]; }, ring: undefined, line: undefined }));

// One blade, pointing up, of a fan or a propeller. Lists run evenly from `foot` to `tip`.
// stagger: the angle of the section to the axis, 0 is edge-on and 90 flat to you; camber:
// its bend, in degrees; thick: of the chord's length; lead: where the front edge stands,
// in radians round the axis, or lean: where the middle does; sweep: how far forward it
// sits; round: 1 for a round shank, 0 for a wing.
// `blunt`: over which share of its length the tip is rounded off.
// u runs from the back edge over the hidden side to the front edge at 0.5, and back over
// the side you see; v from the tip to the foot.
const blade = ({ foot, tip = 1, z = 0, clockwise = false, chord, stagger, camber = [0, 0], thick, lean = [0, 0], lead, sweep = [0, 0], round = [0, 0], middle = 0.46, blunt = 0, across = 26, along = 25, ...rest }) => {
  const hand = clockwise ? 1 : -1;
  const flat = (s, t, shut = 1) => {
    const over = blunt ? Math.max(0, 1 - (1 - s) / blunt) : 0, u = t * t, side = Math.sign(t) * shut, r = mix(foot, tip, s), long = spline(chord, s) * (over > 0 ? Math.sqrt(1.0004 - over * over) : 1), beta = spline(stagger, s) * rad, bend = spline(camber, s) * rad, shank = clamp(spline(round, s));
    const wing = 5 * spline(thick, s) * (0.2969 * Math.sqrt(u) - 0.126 * u - 0.3516 * u * u + 0.2843 * u ** 3 - 0.1036 * u ** 4);
    const x = long * (middle - u), y = long * (bend / 2 * u * (1 - u) + side * mix(wing, Math.sqrt(Math.max(u - u * u, 0)), shank));
    const round_ = (x, y) => (x * Math.sin(beta) - y * Math.cos(beta)) / r;
    return { a: (lead ? spline(lead, s) - round_(long * middle, 0) : spline(lean, s)) + round_(x, y), z: z + spline(sweep, s) + x * Math.cos(beta) + y * Math.sin(beta), r };
  };
  const point = (...how) => { const { a, z, r } = flat(...how); return [hand * r * Math.sin(a), r * Math.cos(a), z]; };
  const common = { across, size: [2 * Math.max(...chord), tip - foot], inside: !clockwise, ...rest };
  const piece = (from, to, along) => sheet({
    ...common, along, from, to, at: (u, v) => point(1 - mix(from, to, v), 2 * u - 1),
    more(u, v) { const s = 1 - mix(from, to, v), here = flat(s, 2 * u - 1), front = flat(s, 0); return [front.a - here.a, front.z - here.z]; },  // for the shade of the next blade
  });
  return [
    ...blunt ? piece(0, blunt, 12) : [], ...piece(blunt, 1, along),
    ...sheet({ ...common, along: 1, to: 1e-3, at: (u, v) => point(1, 2 * u - 1, v) }),  // the end of it
  ];
};

// Everything of an engine in a pod but what turns, from a handful of measures. The fan
// has a radius of 1, z = 0 is the front of the lip.
//   lip: { front, throat, deep, bare }: radius of its foremost line, of the narrowest
//     place behind it, how far behind, and how far back the bare metal goes outside
//   cowl: { radius, length }, face: z of the fan, hub: its radius there
//   nose: how far the tip of the spinner stands before that
//   shape(p, angle): moves the points of lip, cowl and duct, for those that are not round
const pod = ({ lip, cowl, face, hub, nose, shape, paint = 'gloss', wall = 'liner', polish = 'polished', cowlSkin, wallSkin, lipSkin }) => {
  const outer = x => lip.front + (cowl.radius - lip.front) * (1 - (1 - x) ** 2.2) ** 0.52, cut = lip.bare / cowl.length, back = TAU / 5;
  const inner = a => [lip.throat + (lip.front - lip.throat) * (1 - Math.sin(a)), lip.deep * (Math.cos(a) - 1)];
  const [, from] = inner(back), entry = z => z > -lip.deep ? lip.throat + (lip.front - lip.throat) * (1 - Math.sqrt(1 - ((z + lip.deep) / lip.deep) ** 2)) : lip.throat;
  const side = { across: 128, shape };
  return {
    parts: [
      ...lathe({ stuff: 'dark', ...side, along: 2, line: t => [1.005, mix(face - 0.5, face - 0.03, t)] }),
      ...lathe({ stuff: wall, skin: wallSkin, ...side, along: 12, line: t => {
        const z = mix(face - 0.03, from, t), x = clamp((z + lip.deep) / (face + lip.deep));
        return [entry(z) + (1.004 - lip.throat) * x * x * (3 - 2 * x), z];
      } }),
      ...lathe({ stuff: polish, skin: lipSkin, ...side, along: 34, line: t => {
        if (t < 0.55) return inner(back * (1 - t / 0.55));
        const x = ((t - 0.55) / 0.45) ** 2;
        return [outer(cut * x), -lip.bare * x];
      } }),
      ...lathe({ stuff: paint, skin: cowlSkin, ...side, along: 16, line: t => { const x = cut + (1 - cut) * t ** 1.6; return [outer(x), -cowl.length * x]; } }),
    ],
    duct: { mouth: lip.throat + 0.012, wall: 0.985, face, hub, nose },
    fit: Array.from({ length: 21 }, (_, i) => [outer(i / 20), -cowl.length * i / 20]),
  };
};
// A cone with a blunt tip, or rounder with a bulge between 0 and 1.
const spinner = ({ r, long, z = 0, blunt = 0.05, bulge = 0, ...rest }) => lathe({ along: 24, ...rest, line: s => {
  const t = s ** 0.8, h = long * mix(t, 1 - Math.sqrt(Math.max(1 - t * t, 0)), bulge);
  return [r * t, z + long - Math.sqrt(h * h + blunt * blunt) + blunt * (1 - t)];
} });
// The same with a round nose, as most propellers have it: `full` 2 is an ellipse, 1.4 more like a bullet.
const dome = ({ r, long, z, full = 1.6, ...rest }) => lathe({ along: 24, ...rest, line: s => {
  const t = s ** 0.8, up = x => (x * x + 0.02) ** (full / 2), h = (up(t) - up(0)) / (up(1) - up(0));
  return [r * t, z + long * Math.max(1 - h, 0) ** (1 / full)];
} });
// How wide a spinner is at z.
const girth = hub => {
  const line = hub.flatMap(p => Array.from({ length: 33 }, (_, i) => p.line(i / 32)));
  return z => { const i = line.findIndex(p => p[1] <= z); if (i < 1) return line[line.length - 1][0]; const [a, b] = [line[i - 1], line[i]]; return mix(a[0], b[0], (a[1] - z) / (a[1] - b[1] || 1)); };
};
// The gap in a spinner round the foot of a blade: dark, as wide as the blade is there and a
// little more. It is a part of the blade, so that it turns with it.
const socket = (hub, wing, gap) => {
  const out = girth(hub), edge = Array.from({ length: 33 }, (_, i) => {
    let p, v = 0.5;
    do p = wing[1].at(i / 32, v += 0.01); while (v < 1 && Math.hypot(p[0], p[1]) > out(p[2]));
    return [out(p[2]) * Math.atan2(p[0], p[1]), p[2]];
  });
  const [x, z] = [0, 1].map(k => edge.slice(1).reduce((n, e) => n + e[k] / 32, 0)), turned = edge.reduce((n, e, i) => n + (i ? (edge[i - 1][0] - x) * (e[1] - z) - (e[0] - x) * (edge[i - 1][1] - z) : 0), 0) > 0;
  return sheet({ stuff: ['matt', '#1f2122'], across: 32, along: 3, at: (u, v) => {
    const i = 32 * (turned ? 1 - u : u), k = Math.min(31, Math.floor(i)), a = mix(edge[k][0], edge[k + 1][0], i - k) - x, b = mix(edge[k][1], edge[k + 1][1], i - k) - z;
    const more = (1 - 0.9 * v) * (1 + gap / Math.hypot(a, b)), far = z + more * b, r = out(far) + 0.004, at = (x + more * a) / r;
    return [r * Math.sin(at), r * Math.cos(at), far];
  } });
};
// A blade and its gap.
const winged = (hub, { gap = 0.02, ...how }) => { const wing = blade(how); return [...wing, ...socket(hub, wing, gap)]; };

// Room for a skin: a canvas 2D wrapped round a part, x along u and y along v, in the
// lengths of the model. These help to paint on it.
const seam = (c, points, width = 0.006, paint = 'rgba(0,0,0,0.6)') => (c.beginPath(), points.forEach(p => c.lineTo(...p)), c.lineWidth = width, c.strokeStyle = paint, c.stroke());
const rivets = (c, [x0, y0], [x1, y1], gap = 0.05, size = 0.005, paint = 'rgba(0,0,0,0.32)') => {
  const n = Math.max(1, Math.round(Math.hypot(x1 - x0, y1 - y0) / gap));
  c.fillStyle = paint;
  for (let i = 0; i <= n; ++i) c.beginPath(), c.arc(mix(x0, x1, i / n), mix(y0, y1, i / n), size, 0, TAU), c.fill();
};
const screw = (c, x, y, size = 0.012) => {
  c.beginPath(), c.arc(x, y, size, 0, TAU), c.fillStyle = 'rgba(120,124,126,0.9)', c.fill(), c.lineWidth = 0.25 * size, c.strokeStyle = 'rgba(0,0,0,0.6)', c.stroke();
  c.beginPath(), c.moveTo(x - 0.6 * size, y - 0.3 * size), c.lineTo(x + 0.6 * size, y + 0.3 * size), c.stroke();
};

// A piece of the skin of `on` (a single sheet, like a loft), raised by `proud`: a window, a
// hatch. Its middle is at u, v there, `wide` and `high` are half its size in u and v, n how
// square it is; `along` is at least 2.
const patch = ({ on: [{ at }], u, v, wide, high, n = 5, proud = 0.004, along = 6, ...rest }) => {
  const over = (a, b) => at(((a % 1) + 1) % 1, clamp(b));
  return sheet({ across: 48, along, ...rest, at: (s, t) => {  // its last row is the edge, down into the skin
    const a = TAU * s, p = Math.sin(a), q = Math.cos(a), k = t * along / (along - 1), r = Math.min(1, k) * (Math.abs(p) ** n + Math.abs(q) ** n) ** (-1 / n);
    const x = u + wide * r * p, y = v + high * r * q, e = 1e-3, here = over(x, y), h = mix(proud, -proud, clamp(1.25 * (k - 1) * (along - 1) - 0.25));
    const up = norm(cross(over(x + e, y).map((k, i) => k - over(x - e, y)[i]), over(x, y + e).map((k, i) => k - over(x, y - e)[i])));
    return here.map((k, i) => k + h * up[i]);
  } });
};

shapes = {
  TAU, rad, mix, clamp, spline, curve, sheet, lathe, loft, onto, tube, box, ball, plate, mouth, barrel, bolt, turn, ring, mirrored, blade, pod, spinner, seam, rivets, screw,
  patch, dome, girth, winged,
};

// -------------------------------------------------------------- what things are made of

// colour; metal: 1 for bare metal, whose colour is that of its mirror image; rough: 0 a
// mirror, 1 chalk; grain: the number of a pattern in the shader; shine: 0 swallows all
// light; coat: how rough paint is on top of it, where a skin puts some; glow: how much it
// shines when the engine is hot.
const stuffs = {
  polished: { colour: '#f2f3f3', metal: 1, rough: 0.06, grain: 1 },
  aluminium: { colour: '#dfe1e3', metal: 1, rough: 0.3, grain: 2 },
  spun: { colour: '#e2e3e4', metal: 1, rough: 0.2, grain: 3 },
  steel: { colour: '#c9c9c8', metal: 1, rough: 0.27 },
  titanium: { colour: '#cbc8c3', metal: 1, rough: 0.31, grain: 9 },
  cast: { colour: '#a9abac', metal: 0.7, rough: 0.5, grain: 4 },
  iron: { colour: '#4d4c4b', metal: 0.3, rough: 0.6, grain: 4 },
  burnt: { colour: '#8d7a68', metal: 0.8, rough: 0.45, grain: 8 },
  brass: { colour: '#d6b26a', metal: 1, rough: 0.25 },
  gloss: { colour: '#efeee8', rough: 0.12 },
  matt: { colour: '#6b7264', rough: 0.55 },
  composite: { colour: '#24272b', rough: 0.24, grain: 7 },
  carbon: { colour: '#24272a', rough: 0.3, grain: 9 },  // for blades: with a front edge of metal, like titanium
  rubber: { colour: '#1a1a1b', rough: 0.55 },
  liner: { colour: '#92938f', rough: 0.42, grain: 5 },
  wood: { colour: '#8a5426', rough: 0.16, grain: 6 },
  glass: { colour: '#12181c', rough: 0.02 },
  dark: { colour: '#1d1e1f', rough: 0.6, shine: 0.4 },
  soot: { colour: '#141210', rough: 0.9, shine: 0.25 },
  hole: { colour: '#050505', rough: 1, shine: 0 },
  ember: { colour: '#1a1614', rough: 0.8, shine: 0.3, glow: 1 },
};
const linear = hex => [1, 3, 5].map(i => { const x = parseInt(hex.slice(i, i + 2), 16) / 255; return x <= 0.04045 ? x / 12.92 : ((x + 0.055) / 1.055) ** 2.4; });
const kStuffs = 40;
// The number of a stuff in a model's own list. A part says 'gloss', or ['gloss', '#e3b21c']
// for another colour, or ['gloss', { rough: 0.3 }] for more.
const numberOf = (list, stuff) => {
  const key = JSON.stringify(stuff), at = list.keys.indexOf(key);
  if (at >= 0) return at;
  const [name, own = {}] = [stuff].flat(), s = { metal: 0, rough: 0.3, grain: 0, shine: 1, glow: 0, coat: 0.2, ...stuffs[name], ...typeof own === 'string' ? { colour: own } : own };
  if (!stuffs[name]) throw new Error(`no stuff called ${name}`);
  if (list.keys.length === kStuffs) throw new Error('too many different stuffs');
  const n = list.keys.push(key) - 1;
  return list.a.set([...linear(s.colour), s.metal], 4 * n), list.b.set([s.rough, s.grain, s.shine, s.glow], 4 * n), list.c.set([s.coat, 0, 0, 0], 4 * n), n;
};

// Points and triangles from parts, one part at a time. Per point: place, direction the
// surface faces, u and v of its skin and two extra numbers, number of its stuff, flags.
const kEach = 12;
function* weave(parts, list) {
  const groups = new Map();  // parts under one skin are drawn together
  for (const p of parts) { const key = p.skin || p.front || p.hub || (p.cut ? 4 : p.twin ? 5 : 0); groups.has(key) || groups.set(key, []), groups.get(key).push(p); }
  const order = [...groups.values()], count = order.flat().reduce((n, p) => n + (p.across + 1) * (p.along + 1), 0);
  const data = new Float32Array(kEach * count), index = new Uint32Array(order.flat().reduce((n, p) => n + 6 * p.across * p.along, 0)), ranges = [];
  let n = 0, k = 0;
  for (const group of order) {
    const { skin, front, hub = 0, cut, twin, size } = group[0], start = k;
    for (const p of group) {
      const { at, across, along, inside, more, from, to } = p, wide = across + 1, first = n, e = 1e-3, stuff = numberOf(list, p.stuff), flags = (p.hub || 0) + (p.cut ? 4 : 0);
      const facing = (u, v) => {
        const [a, b, c, d] = [at(Math.max(0, u - e), v), at(Math.min(1, u + e), v), at(u, Math.max(0, v - e)), at(u, Math.min(1, v + e))];
        const x = cross(b.map((q, i) => q - a[i]), d.map((q, i) => q - c[i])), l = Math.hypot(...x);
        return l > 1e-11 ? x.map(q => (inside ? -q : q) / l) : undefined;
      };
      for (let j = 0; j <= along; ++j) for (let i = 0; i < wide; ++i, ++n) {
        const u = i / across, v = j / along, off = v < 0.5 ? 0.02 : -0.02, up = facing(u, v) || facing(u, v + off) || facing((u + 0.17) % 1, v + off) || [0, 0, 1];
        data.set(at(u, v), kEach * n), data.set(up, kEach * n + 3), data.set([u, mix(from, to, v), ...more ? more(u, v) : [0, 0], stuff, flags], kEach * n + 6);
        if (j < along && i < across) { const q = first + j * wide + i; index.set([q, q + 1, q + wide, q + 1, q + wide + 1, q + wide], k), k += 6; }
      }
      yield;
    }
    ranges.push({ start, count: k - start, skin, front, hub, cut, twin, size });
  }
  return { data, index, ranges, points: n };
}

// ------------------------------------------------------------------------ the light

const common = `#version 300 es
precision highp float; precision highp int; precision highp sampler2D; precision highp sampler2DArray; precision highp sampler2DShadow;
const float PI = 3.14159265, TAU = 6.2831853;
uniform sampler2D env, duct; uniform sampler2DShadow shade;
uniform vec3 sun, sunlight; uniform mat4 sunView;
uniform vec4 bore;  // radius of the mouth, or 0 for an engine in the open; radius of the duct, z of the fan's face, radius of the hub
uniform vec2 cone;  // z of the spinner's tip, its slope
uniform vec2 odd;  // 0, or the radius of the engine at the end of an intake that is not round; the height of its roof
float turnOf(vec2 q) { return atan(q.x, q.y + 1e-9); }  // clockwise from the top; on the axis itself, where there is no angle, any will do
bool outside(vec3 p, vec3 n) { return odd.x > 0. && (p.z > 0. || p.z > .5 * bore.z && p.y > odd.y || dot(n.xy, p.xy) > 0. && (p.z > .5 * bore.z || length(p.xy) > odd.x)); }  // what is not in such an intake but round it
vec3 turned(vec3 v, float a) { float c = cos(a), s = sin(a); return vec3(v.x * c + v.y * s, v.y * c - v.x * s, v.z); }
float hash(vec2 p) { vec3 q = fract(vec3(p.xyx) * .1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float noise(vec2 p) {
  vec2 i = floor(p), f = p - i; f *= f * (3. - 2. * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + 1.), f.x), f.y);
}
float noise3(vec3 p) { float i = floor(p.z), f = p.z - i; return mix(noise(p.xy + 17.3 * i), noise(p.xy + 17.3 * i + 17.3), f * f * (3. - 2. * f)); }
vec3 around(vec3 d, float rough) { return textureLod(env, vec2(atan(d.x, d.z) / TAU + .5, asin(clamp(d.y, -1., 1.)) / PI + .5), 5. * rough).rgb; }
// Light that comes from inside the intake: three strips, for its wall, the spinner and the fan.
vec4 strip(float k, vec2 q, float t, float lod) { return textureLod(duct, vec2(turnOf(q) / TAU, (16. * k + .5 + 15. * clamp(t, 0., 1.)) / 48.), lod); }
vec3 glow(float k, vec2 q, float t, float lod) { vec4 e = strip(k, q, t, lod); return (k < .5 ? .6 : k < 1.5 ? .07 : .3) * (e.rgb + sunlight * e.a); }
// What a mirror at p sees in direction d. Roughness blurs it, the more the further away it is.
vec3 look(vec3 p, vec3 d, float rough, bool spinner) {
  float rr = dot(p.xy, p.xy);
  if (bore.x == 0. || rr > (p.z > -.3 ? bore.x * bore.x : 1.1)) return around(d, rough);
  float a = max(dot(d.xy, d.xy), 1e-4), b = dot(p.xy, d.xy), c = min(rr - bore.y * bore.y, 0.);
  float t = (sqrt(b * b - a * c) - b) / a, z = p.z + t * d.z, w = .012 + .7 * rough * t, lod = 2. * rough;
  vec3 seen = glow(0., p.xy + t * d.xy, z / bore.z, lod);
  if (d.z > 0.) seen = mix(seen, around(d, rough), smoothstep(-w, w, z));
  else {
    vec2 q = p.xy + d.xy * (bore.z - p.z) / d.z;
    seen = mix(seen, glow(2., q, (length(q) - bore.w) / (1. - bore.w), lod), smoothstep(-w, w, bore.z - z));
    if (p.z > 0.) seen = mix(seen, around(d, rough), smoothstep(-w, w, z));  // past the edge of the mouth
  }
  if (spinner) {
    float kk = cone.y * cone.y, h = cone.x - p.z, A = a - kk * d.z * d.z, B = b + kk * h * d.z, D = B * B - A * (rr - kk * h * h);
    float hit = smoothstep(-rough, rough + .01, D / (B * B + .01));
    if (hit > 0.) {
      float s = (-B - sqrt(max(D, 0.))) / A, down = h - s * d.z;
      if (s > 0. && down > 0. && down < cone.x - bore.z) seen = mix(seen, glow(1., p.xy + s * d.xy, down / (cone.x - bore.z), lod), hit * (1. - .3 * rough));
    }
  }
  return seen;
}
float pastLip(vec3 p, float haze) {  // sunlight that clears the lip
  if (bore.x == 0. || p.z > 0. || dot(p.xy, p.xy) > (p.z > -.3 ? bore.x * bore.x : 1.1)) return 1.;
  float e = .006 - .02 * p.z + haze;
  return 1. - smoothstep(bore.x - e, bore.x + e, length(p.xy - sun.xy * p.z / sun.z) + .03);
}
vec3 mirror(vec3 f0, float rough, float nv) {  // how much of its surroundings a surface throws back
  vec4 r = rough * vec4(-1, -.0275, -.572, .022) + vec4(1, .0425, 1.04, -.04);
  float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
  return f0 * (-1.04 * a + r.z) + 1.04 * a + r.w;
}
vec3 glint(vec3 n, vec3 v, vec3 f0, float rough) {
  float nl = dot(n, sun);
  if (nl <= 0.) return vec3(0);
  vec3 h = normalize(sun + v);
  float nh = max(dot(n, h), 0.), nv = max(dot(n, v), .02), a = rough * rough, a2 = a * a, d = nh * nh * (a2 - 1.) + 1., k = .5 * a;
  return sunlight * nl * a2 / (d * d) * .25 / ((nl * (1. - k) + k) * (nv * (1. - k) + k)) * (f0 + (1. - f0) * pow(1. - max(dot(v, h), 0.), 5.));
}
`;
const most = 3, range = '3.';  // brightest light the eight bits of a picture hold, in whites
const output = `
uniform float seed;

vec4 store(vec3 c, float a) {
  c = min(c, ${range}) / ${range};
  return vec4(max(c + (hash(gl_FragCoord.xy + seed) - .5) * .0094 * pow(c, vec3(.583)), 0.), a);
}`;
const quad = `#version 300 es
void main() { gl_Position = vec4(vec2(gl_VertexID & 1, gl_VertexID >> 1) * 4. - 1., 0, 1); }`;

const skyFrag = common + `uniform float wing; out vec4 o;
float clouds(vec2 p) { float s = 0., a = .5; for (int i = 0; i < 5; ++i) s += a * noise(p), p = p * 2.03 + 7.1, a *= .5; return s; }
void main() {
  vec2 uv = gl_FragCoord.xy / vec2(512, 256);
  float u = (uv.x - .5) * TAU, e = (uv.y - .5) * PI;
  vec3 d = vec3(sin(u) * cos(e), sin(e), cos(u) * cos(e));
  float s = max(dot(d, sun), 0.);
  vec3 low = vec3(.80, .87, .94), c = mix(low, vec3(.17, .32, .64), pow(max(d.y, 0.), .55));
  float cover = clouds(d.xz / (max(d.y, 0.) + .16) * 1.1 + 3.7);
  c = mix(c, vec3(1.12, 1.10, 1.06) * (.62 + .5 * cover), .85 * smoothstep(.42, .72, cover) * smoothstep(.0, .22, d.y));
  c += vec3(1., .92, .78) * (.30 * pow(s, 5.) + 1.1 * pow(s, 40.));
  if (d.y < 0.) {  // two metres of air, then concrete
    float t = 2.15 / max(-d.y, 1e-4);
    vec2 g = d.xz * t;
    float worn = .8 + .4 * clouds(g * .35) + .1 * noise(g * 5.);
    vec2 j = abs(fract(g / 6.4 + vec2(.0, .32)) - .5) * 6.4;
    worn *= 1. - .35 * smoothstep(.09, .03, min(j.x, j.y)) * smoothstep(60., 8., t);
    vec3 ground = vec3(.50, .492, .475) * worn;
    ground = mix(ground, vec3(.26, .27, .28), .8 * smoothstep(9., 12., g.y) * smoothstep(40., 30., g.y));  // a taxiway in front
    ground = mix(ground, vec3(.12, .14, .17), .85 * wing * smoothstep(1.2, .2, abs(g.y + 4. - .3 * g.x) / 3.2));  // under the wing
    ground = mix(ground, vec3(.15, .16, .18), .7 * (1. - wing) * smoothstep(1.6, .5, length(g * vec2(.8, .5) + vec2(0, 1.))));  // under the engine
    c = mix(ground, vec3(.56, .58, .58), smoothstep(12., 160., t));
  }
  float roof = .03 + .07 * step(.5, noise(vec2(u * 3.1 + 2., 1))) * (.4 + noise(vec2(floor(u * 9.), 3))) + .02 * noise(vec2(u * 40., 5));
  c = mix(c, vec3(.075, .09, .10) + .16 * noise(vec2(u * 30., e * 90.)), smoothstep(roof + .004, roof - .004, e) * smoothstep(-.03, -.018, e));  // hangars and trees
  if (d.y > .02) { float t = 2.2 / d.y; c = mix(c, vec3(.33, .335, .34), wing * smoothstep(-1.6, -2.2, d.z * t) * smoothstep(-11., -10., d.z * t + .3 * abs(d.x * t + 7.))); }
  if (d.x < 0.) { float t = -6.5 / d.x, h = d.y * t; c = mix(c, vec3(.46, .49, .53) * (.75 + .1 * h), wing * smoothstep(-1.7, -1.4, h) * smoothstep(3., 2.6, h) * smoothstep(5., 3.5, d.z * t)); }  // the fuselage
  c *= mix(.42, 1., smoothstep(-.75, .1, d.z + .8 * max(d.y - .1, 0.)));  // behind the engine stands the rest of the aircraft
  o = vec4(c, 1);
}`;
const blurFrag = common + `uniform float rough; uniform vec2 size; uniform int rays; out vec4 o;
void main() {
  vec2 uv = gl_FragCoord.xy / size;
  float u = (uv.x - .5) * TAU, e = (uv.y - .5) * PI;
  vec3 n = vec3(sin(u) * cos(e), sin(e), cos(u) * cos(e)), x = normalize(cross(vec3(.02, 1, .01), n)), y = cross(n, x), sum = vec3(0);
  float all = 0., a = rough * rough;
  for (int i = 0; i < rays; ++i) {
    float f = (float(i) + .5) / float(rays), g = float(i) * 2.399963, c = sqrt((1. - f) / (1. + (a * a - 1.) * f + 1e-5)), s = sqrt(1. - c * c);
    vec3 h = s * cos(g) * x + s * sin(g) * y + c * n, l = 2. * c * h - n;
    float w = max(dot(n, l), 0.);
    sum += w * textureLod(env, vec2(atan(l.x, l.z) / TAU + .5, asin(clamp(l.y, -1., 1.)) / PI + .5), rough * 4.5).rgb, all += w;
  }
  o = vec4(sum / all, 1);
}`;
// The surroundings as nine numbers a colour, enough for all light that is not mirrored.
const harmonics = `
float basis(int i, vec3 d) {
  return i == 0 ? .282095 : i == 1 ? .488603 * d.z : i == 2 ? .488603 * d.x : i == 3 ? .488603 * d.y : i == 4 ? .315392 * (3. * d.z * d.z - 1.)
    : i == 5 ? 1.092548 * d.x * d.z : i == 6 ? 1.092548 * d.y * d.z : i == 7 ? 1.092548 * d.x * d.y : .546274 * (d.x * d.x - d.y * d.y);
}`;
const sumFrag = common + harmonics + `out vec4 o;
void main() {
  vec3 sum = vec3(0);
  for (int j = 0; j < 32; ++j) for (int i = 0; i < 64; ++i) {
    float u = (float(i) + .5) / 64. * TAU - PI, e = (float(j) + .5) / 32. * PI - PI / 2.;
    vec3 d = vec3(sin(u) * cos(e), sin(e), cos(u) * cos(e));
    sum += texelFetch(env, ivec2(i, j), 3).rgb * basis(int(gl_FragCoord.x), d) * cos(e) * TAU / 64. * PI / 32.;
  }
  o = vec4(sum, 1);
}`;
const ductFrag = common + `out vec4 o;
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy);
  float a = gl_FragCoord.x / 64. * TAU, t = float(at.y % 16) / 15.;
  vec3 r = vec3(sin(a), cos(a), 0), p, n;
  if (at.y < 16) p = r * bore.y * .995 + vec3(0, 0, t * bore.z), n = -r;
  else if (at.y < 32) p = r * t * bore.w + vec3(0, 0, mix(cone.x, bore.z, t)), n = normalize(r + vec3(0, 0, cone.y));
  else p = r * mix(bore.w, .99, t) + vec3(0, 0, bore.z), n = vec3(0, 0, 1);
  vec3 x = normalize(cross(vec3(.02, .01, 1.1) + n.zxy, n)), y = cross(n, x), sum = vec3(0);
  for (int i = 0; i < 160; ++i) {
    float f = (float(i) + .5) / 160., g = float(i) * 2.399963;
    sum += look(p + .004 * n, sqrt(f) * (cos(g) * x + sin(g) * y) + sqrt(1. - f) * n, .5, at.y / 16 != 1);
  }
  o = vec4(sum / 160., max(dot(n, sun), 0.) * pastLip(p, 0.));
}`;

// ----------------------------------------------------------------------- solid things

const inputs = common + `layout(location = 0) in vec3 at; layout(location = 1) in vec3 up; layout(location = 2) in vec4 more; layout(location = 3) in vec2 kind;
uniform float theta, pitch, first; uniform mat4 pose; uniform vec3 shift;  // shift: to the same engine once more, beside the first
float step_() { return (float(gl_InstanceID) + first) * pitch; }
vec3 posed(vec3 v, float w) { return (pose * vec4(turned(v, theta + step_()), w)).xyz; }`;
// Openings in a cowling: cut out of all parts that say so.
const cuts = `uniform vec4 cutAt[8]; uniform vec2 cutHow[8]; uniform int cutCount;
bool cutOut(vec3 p) {
  for (int i = 0; i < cutCount; ++i) {
    vec2 q = turned(vec3(p.xy - cutAt[i].xy, 0), -cutHow[i].y).xy / cutAt[i].zw;
    if (pow(abs(q.x), cutHow[i].x) + pow(abs(q.y), cutHow[i].x) < 1.) return true;
  }
  return false;
}`;
const shadeVert = inputs + `uniform mat4 cam; out vec3 own, p; flat out int flags;
void main() { own = at, p = posed(at, 1.) + shift, flags = int(kind.y), gl_Position = cam * vec4(p, 1); }`;
const shadeFrag = `#version 300 es
precision highp float; in vec3 own, p; flat in int flags; out vec4 o;
` + cuts.replace('uniform vec4', 'vec3 turned(vec3 v, float a) { float c = cos(a), s = sin(a); return vec3(v.x * c + v.y * s, v.y * c - v.x * s, v.z); }\nuniform vec4') + `
void main() { if ((flags & 4) != 0 && cutOut(own)) discard; o = vec4(p.z, 0, 0, 1); }`;

// What light reaches each point past everything around it is worked out once, as weights
// for the nine numbers of the surroundings: look from many directions, and count.
const reachVert = inputs + harmonics + `uniform vec3 from; uniform float share, slack; uniform vec2 grid; out vec3 a, b, c; out vec3 d;
void main() {
  float cosine = max(dot(up, from), 0.) * share, t = -at.z / from.z;
  vec3 q = (sunView * vec4(at + slack * up, 1)).xyz;
  float seen = cosine * textureLod(shade, vec3(q.xy, q.z - .002), 0.), open = bore.x == 0. || at.z > 0. || dot(at.xy, at.xy) > 1.1 || outside(at, up) ? 1. : from.z <= 0. ? 0. : 1. - smoothstep(-.03, .03, length(at.xy + t * from.xy) - bore.x + .02);
  float s = seen * open;
  a = s * vec3(basis(0, from), basis(1, from), basis(2, from)), b = s * vec3(basis(3, from), basis(4, from), basis(5, from));
  c = s * vec3(basis(6, from), basis(7, from), basis(8, from)), d = vec3(seen * (1. - open), cosine, seen);
  gl_Position = vec4((vec2(gl_VertexID % int(grid.x), gl_VertexID / int(grid.x)) + .5) / grid * 2. - 1., 0, 1), gl_PointSize = 1.;
}`;
const reachFrag = `#version 300 es
precision highp float; in vec3 a, b, c, d; layout(location = 0) out vec4 x; layout(location = 1) out vec4 y; layout(location = 2) out vec4 z;
void main() { x = vec4(a, d.x), y = vec4(b, d.y), z = vec4(c, d.z); }`;

// No two blades are quite alike, or sit quite alike in the hub: how much lighter the one is
// that stands so many radians on from the first.
const unlike = `uniform float weights[12];
float unlike(float x) {
  const vec2 waves[12] = vec2[](vec2(.2, .6), vec2(4.1, .7), vec2(1.3, .8), vec2(5.2, 1.), vec2(.4, 1.), vec2(2.9, 1.), vec2(3.7, 1.), vec2(1.9, .8), vec2(5.8, .8), vec2(3.1, .7), vec2(.9, .7), vec2(4.6, .6));
  float sum = 0.;
  for (int i = 0; i < 12; ++i) sum += weights[i] * waves[i].y * cos(float(i + 1) * x + waves[i].x);
  return sum;
}`;
const lit = harmonics + `uniform vec2 jitter; uniform float loose; uniform highp int want; uniform sampler2D light, reachA, reachB, reachC;
centroid out vec3 p, n, soft; centroid out vec4 w; centroid out float open; out vec3 own, cast_, castN, bend; flat out ivec2 what;  // bend: the direction it faces once more, for its change from pixel to pixel
vec3 L(int i) { return texelFetch(light, ivec2(i, 0), 0).rgb; }
// The light that is not mirrored, for this point of a thing that is turned by a.
void reached(float a) {
  own = at, w = more, what = ivec2(kind), bend = n;
  if (want > 1) return;
  ivec2 g = ivec2(gl_VertexID % 256, gl_VertexID / 256);
  float c = cos(a), s = sin(a), c2 = cos(2. * a), s2 = sin(2. * a);
  vec4 A = texelFetch(reachA, g, 0), B = texelFetch(reachB, g, 0), C = texelFetch(reachC, g, 0);
  soft = L(0) * A.x + L(1) * A.y + L(4) * B.y + (L(2) * c - L(3) * s) * A.z + (L(2) * s + L(3) * c) * B.x
    + (L(5) * c - L(6) * s) * B.z + (L(5) * s + L(6) * c) * C.x + (L(7) * c2 + L(8) * s2) * C.y + (L(8) * c2 - L(7) * s2) * C.z;
  open = clamp(C.w / max(B.w, .001), 0., 1.);
  if (loose > .5) { soft = vec3(0); for (int i = 0; i < 9; ++i) soft += L(i) * basis(i, n) * (i == 0 ? 1. : i < 4 ? .6667 : .25) * open; }  // turns about an axis of its own
  soft = (max(soft, 0.) + (bore.x > 0. ? 2.2 * A.w * glow(0., p.xy, .6, 1.) : vec3(0)) + .02 * open) / (1. - .5 * (1. - open));
}`;
const bodyVert = inputs + lit + unlike + `uniform mat4 cam; uniform float moving; flat out float tone;
void main() {
  p = posed(at, 1.), n = posed(up, 0.), cast_ = p + (moving > .5 ? vec3(0) : shift), castN = n, tone = moving > .5 ? 1. + unlike(step_()) : 1.;
  reached(theta + step_());
  gl_Position = cam * vec4(p + shift, 1), gl_Position.xy += jitter * gl_Position.w;
}`;
// The same thing seen along one direction of the clock face while the engine turns by one
// blade: across is where on its way round it passes there, upwards is the radius.
const sliceVert = inputs + lit + `uniform vec3 eye; uniform vec4 band; flat out float tone;  // band: inner and outer radius, z of the disc all is projected on, widest a blade gets
void main() {
  tone = 1.;
  float here = turnOf(at.xy), c = cos(theta), s = sin(theta), rho = length(at.xy);
  p = vec3(rho * s, rho * c, at.z), n = turned(up, theta - here), cast_ = turned(at, theta), castN = turned(up, theta);
  reached(theta - here);
  vec3 d = p - eye; vec2 q = eye.xy + d.xy * (band.z - eye.z) / d.z;
  float r = length(q), by = here + step_() + turnOf(vec2(q.x * c - q.y * s, q.x * s + q.y * c)), wide = band.w > 0. ? min(pitch, band.w / r) : pitch;
  gl_Position = vec4(2. * by / wide, (r - band.x) / (band.y - band.x) * 2. - 1., (band.z - at.z) * .3, 1), gl_Position.xy += jitter;
}`;

const bodyFrag = common + output + `centroid in vec3 p, n, soft; centroid in vec4 w; centroid in float open; in vec3 own, cast_, castN, bend; flat in ivec2 what; flat in float tone;
uniform vec3 eye, skinned; uniform sampler2D skin; uniform vec4 stuffA[${kStuffs}], stuffB[${kStuffs}], stuffC[${kStuffs}];
uniform float pitch, handed, moving, slack, haze; uniform vec2 fronts; uniform highp int want; out vec4 o;
float sunny() {
  vec3 q = (sunView * vec4(cast_ + slack * normalize(castN), 1.)).xyz;
  float s = 0., n = haze > 0. ? 4. : 2.;
  vec2 at = haze > 0. ? vec2(hash(gl_FragCoord.xy + seed), hash(gl_FragCoord.yx - seed)) : vec2(.5);
  for (float i = 0.; i < n * n; ++i) s += textureLod(shade, vec3(q.xy + ((vec2(mod(i, n), floor(i / n)) + at) / n - .5) * max(haze, .0032), q.z - .003), 0.);
  return s / n / n;
}
vec4 seen_() {
  int hub = what.y & 3;
  if (want == 2) return vec4(hub == 0 && p.z > fronts.x ? 1. : 0., hub == 0 && p.z > fronts.y ? 1. : 0., hub == 1 ? 1. : 0., hub == 2 ? 1. : 0.);
  vec3 v = normalize(eye - p), m = normalize(n);
  if (dot(m, v) < -.2) m = -m;
  vec4 A = stuffA[what.x], B = stuffB[what.x];
  vec3 base = A.rgb, d;
  float metal = A.w, rough = B.x, r = length(p.xy), own_ = 1., a = w.x * TAU;
  int grain = int(B.y);
  // All that asks how something changes from one pixel to the next, before the ways part.
  vec3 bx = dFdx(bend), by = dFdy(bend);
  float curved = min(.6 * (dot(bx, bx) + dot(by, by)), .3), ribs = w.y * fract(B.y) * 100., ribWide = fwidth(ribs), bladeWide = fwidth(w.x);
  vec3 ribWay = dFdx(p) * dFdx(ribs) + dFdy(p) * dFdy(ribs);
  if (grain == 1) {  // polished by hand
    m = normalize(m + .010 * (noise(vec2(a * 9., w.y * 10.)) - .5) * vec3(p.xy / max(r, .01), 1.)), rough += .04 * noise(vec2(a * 60., w.y * 6.));
  } else if (grain == 2) m = normalize(m + .018 * (noise(own.xy * vec2(300., 7.) + own.z * 170.) - .5)), rough += .06 * noise(own.xy * 9.);
  else if (grain == 3) m = normalize(m + .04 * (noise(vec2(w.y * 900., 1.)) - .5) * normalize(vec3(p.xy, .2)));
  else if (grain == 4) {  // out of a sand mould
    vec3 q = own * 160.; float h = noise3(q);
    m = normalize(m + .35 * vec3(h - noise3(q + vec3(.5, 0, 0)), h - noise3(q + vec3(0, .5, 0)), h - noise3(q + vec3(0, 0, .5)))), base *= .85 + .3 * noise3(own * 22.);
  } else if (grain == 5) base *= .97 + .06 * noise(vec2(a * 14., w.y * 5.));  // perforated sheet that swallows noise; the holes are too fine to see
  else if (grain == 6) {  // layers of walnut and ash glued together, cut across by the shape
    float layer = own.z * 38. + 1.3 * noise(vec2(own.y * 3., own.z * 9.)), dark = smoothstep(.3, .7, abs(fract(layer) * 2. - 1.));
    base *= mix(.62, 1.25, dark) * (.82 + .36 * noise(vec2(own.x * 90. + 20. * own.z, own.y * 5.)));
  } else if (grain == 7) rough += .06 * noise(own.xy * 14.), base *= .9 + .2 * noise(own.xy * 6.);
  else if (grain == 8) {  // steel that has been red hot: brown and grey, dull in places
    float t = noise3(own * 7.) + .4 * noise3(own * 31.);
    base = mix(vec3(.23, .17, .125), vec3(.36, .32, .28), smoothstep(.35, 1.1, t)), rough += .2 * noise3(own * 12.);
  }
  // From here on, patterns made for one file of models: 20 and up for the fans, 30 for the jets, 50 for the radials.
  if (grain == 20) {  // a smooth fan blade with a front edge of bare metal: over as much of the chord as stands behind the point of its number, more towards the tip
    // What is painted gets darker backwards and at the root, where the next blade hangs over it and the sun on so thin an edge would only flicker.
    float far = abs(2. * w.x - 1.), f = max(2. * bladeWide, .012), e = sqrt(fract(B.y) * (1.35 - .8 * w.y)), front = 1. - smoothstep(e - f, e + f, far);
    float painted = step(metal, .9), root = painted * (1. - smoothstep(bore.w, bore.w + .4, r)), line = painted * (1. - smoothstep(f, 2. * f, abs(far - e)));
    base *= (.95 + .1 * noise(vec2(w.y * 9., far * 5.))) * mix(1., 1.75 - 1.3 * smoothstep(e, .95, far), painted) * (1. - .4 * line);
    base = mix(base, mix(vec3(.78, .78, .77), vec3(.60, .61, .62) * (1.1 - .55 * min(far / e, 1.)) * (.95 + .1 * noise(vec2(w.y * 30., 2.))), painted), front) * (1. - .75 * root);
    rough = mix(rough + .05 * noise(vec2(w.y * 5., far * 3.)), .16 + .4 * root, front), metal = mix(metal, 1., front);
  }
  if (grain == 30) {  // fire at the end of a tube: brighter in the middle, never even
    float f = noise(own.xy * 3.7 + 5.) * .65 + noise(own.xy * 11.) * .35;
    B.w *= pow(max(1. - r, 0.), 1.4) * smoothstep(.05, .8, f);
  } else if (grain == 31) B.w *= smoothstep(-.3, -.5, p.z);  // what stands before a fire is lit from behind
  if (grain == 50) {  // cooling fins, as many along v as the hundredths of its number say: { grain: 50.24 }
    float f = ribWide, x = abs(fract(ribs) - .5) * 2., fin = mix(smoothstep(.55 - f, .6 + f, x), .42, smoothstep(.5, 1.1, f));
    vec3 along = ribWay - dot(ribWay, m) * m;
    m = normalize(m + .4 * (1. - smoothstep(.25, .7, f)) * sin(TAU * ribs) * along / max(length(along), 1e-6)), base *= mix(.2, 1., fin) * (.7 + .5 * noise3(own * 9.)), rough += .1 * (1. - fin);
  } else if (grain == 51) {  // paint and metal that have seen oil, dust and hands; how much, its decimals say
    float t = noise3(own * 5.) + .5 * noise3(own * 17.) + .25 * noise3(own * 60.);
    base *= 1.04 - fract(B.y) * smoothstep(1.2, .35, t), rough += .5 * fract(B.y) * (noise3(own * 11.) - .4);
  } else if (grain == 52) {  // a carved propeller: a few thick boards glued on each other, oiled and varnished
    float n = noise(own.yz * vec2(1.7, 9.)), layer = own.z * 21. + .5 * n, seam = 1. - smoothstep(.0, .09, abs(fract(layer) - .5));
    base *= mix(.72, 1.12, hash(vec2(floor(layer + .5), 3.))) * (1. - .4 * seam) * (.8 + .22 * noise(own.xy * vec2(150., 5.)) + .2 * noise(own.xy * vec2(40., 1.6) + 9.)), rough += .1 * n;
  }
  bool titan = grain == 9;
  float edge = abs(w.y), nose = 0.;
  if (titan) {  // a fan blade: ground lengthways, its front edge polished by rain and sand
    edge = abs(2. * w.x - 1.), nose = smoothstep(.30, .20, edge);
    float worn = noise(vec2(w.y * 7., edge * 4.)) - .5, rings = noise(vec2(w.y * 34., 3.)) * noise(vec2(w.y * 9., 7.));
    base = mix(base * (.88 + .18 * rings + .05 * worn), vec3(.82, .81, .79), .8 * nose), rough = mix(rough + .05 * worn, .17, nose), metal = mix(metal, 1., nose);
  }
  if (skinned.x > 0.) {
    vec4 s = texture(skin, skinned.x < 1.5 ? w.xy : own.xy / skinned.yz * .5 + .5, -1.5);
    base = base * (1. - s.a) + s.rgb, metal *= 1. - s.a, rough = mix(rough, stuffC[what.x].x, s.a);
  }
  if (grain != 1) rough = clamp(rough, .02, 1.), rough *= rough, rough = sqrt(sqrt(min(rough * rough + curved, 1.)));  // where a surface bends within a pixel, that pixel sees a blur
  float nv = max(dot(m, v), .001), s = max(dot(m, sun), 0.);
  bool inside = bore.x > 0. && p.z < 0. && r < bore.x + .04 + .1 * step(p.z, -.3) && moving < .5 && !outside(p, n);
  vec3 f0 = mix(vec3(.04), base, metal) * B.z, light = soft, seen;
  d = reflect(-v, m);
  if (inside) {  // by strips round the clock; behind the fan it gets dark
    light = r < bore.w + .03 ? strip(1., p.xy, r / bore.w, 0.).rgb : strip(0., p.xy, p.z / bore.z, 0.).rgb;
    own_ = clamp(1. + (p.z - bore.z) * 1.6, .3, 1.), own_ *= own_, light *= own_;
    if (hub == 0 && r < bore.w + .03) light *= .3 + .85 * max(dot(m, vec3(-.25, .45, .857)), 0.);  // a bullet that stands still shows its shape in the light from the mouth
    s *= step(bore.z - .1, p.z) * (hub > 0 ? .6 * pastLip(p, .3) : odd.x > 0. ? sunny() : pastLip(p, 0.));  // a sharp shadow on a spinner looks like paint that does not turn
    seen = look(p, d, rough, false) * own_;
  } else {
    bool out_ = moving < .5 && outside(p, n);
    s *= (out_ ? 1. : pastLip(p, .07 * moving)) * sunny();  // soft on blades, or some of them look stained
    if (moving > .5 && bore.x > 0.) {  // the next blade's front edge hangs over this one
      vec3 back = vec3(p.y, -p.x, 0) / r * -handed;
      float side = dot(d, back), t = max(r * (pitch - w.z), 0.) / max(side, .03), k = .015 + .55 * rough * t;
      float free = min(side < .03 ? 1. : smoothstep(-k, k, d.z * t - w.w), smoothstep(-.5, .05, d.z + .2));
      seen = mix(soft * .5, look(p, d, rough, false) * mix(.5, 1., smoothstep(.1, .8, open)), free);
    } else {  // near other things a mirror sees those rather than the sky
      float free = smoothstep(.0, .6 + .3 * rough, open + .25 * dot(d, m));
      seen = mix(soft * .35, out_ ? around(d, rough) : look(p, d, rough, false), free);
    }
  }
  vec3 bright = sunlight * s * base * (1. - metal) + (s > 0. ? glint(m, v, f0, max(rough, .12)) * min(s / max(dot(m, sun), .05), 1.) * B.z : vec3(0));
  vec3 c = base * (1. - metal) * light + seen * mirror(f0, rough, nv) * B.z + bright;
  // Wanted may be what a passing blade takes away, and no more than a picture holds of it; or the light a painted mark on a hub gets.
  return want == 1 ? store(hub > 0 ? light + sunlight * s : min(bright, max(${range} - (c - bright), 0.)), B.w) : store(c * tone, 1.);
}
void main() { o = seen_(); }`;

// With openings, for the parts that have some: whoever may throw pixels away cannot skip hidden ones.
const cutFrag = bodyFrag.replace('uniform vec3 eye', () => cuts + '\nuniform vec3 eye').replace('void main() { o = seen_(); }', 'void main() { o = seen_(); if (cutOut(own)) discard; }');

// ------------------------------------------------------------------ putting it together

const copyFrag = common + output + `uniform sampler2D from; uniform float gain; uniform bool thin; out vec4 o;
void main() { vec4 c = texelFetch(from, ivec2(gl_FragCoord.xy), 0); o = vec4(c.rgb * gain * (thin ? c.a : 1.), c.a); }`;  // thin: paint counts for as much as it covers
// A rotor whose axis does not point at you, blurred by turning its disc a little to and fro.
const smearFrag = common + output + `uniform sampler2D from; uniform vec3 eye; uniform mat3 aim; uniform mat4 cam, pose; uniform vec4 window; uniform vec2 size; uniform float blur, even; uniform int taps; out vec4 o;
void main() {
  vec2 uv = gl_FragCoord.xy / size, most = 1. - .5 / size;
  vec3 d = aim * vec3(mix(window.xy, window.zw, uv), 1), n = pose[2].xyz, c = pose[3].xyz;
  float t = dot(c - eye, n) / dot(d, n), all = 0.;
  vec3 p = eye + t * d - c;
  bool on = t > 0. && dot(p, p) < 25.;
  o = vec4(0);
  for (int i = 0; i < taps; ++i) {
    float x = (float(i) + .5) / float(taps) - .5, a = x * blur, h = 1. + (1. - even) * cos(TAU * x);
    vec4 q = cam * vec4(c + p * cos(a) + cross(n, p) * sin(a), 1);
    o += h * textureLod(from, clamp(on ? q.xy / q.w * .5 + .5 : uv, vec2(0), most) * size / vec2(textureSize(from, 0)), 0.), all += h;
  }
  o = store(o.rgb / all * ${range}, o.a / all);
}`;
// A slice and, beside it, the same in half as many columns, and so on, for wider blurs.
const packFrag = common + output + `uniform sampler2D from; uniform int wide, closed; out vec4 o;
void main() {
  int x = int(gl_FragCoord.x), n = wide, many = 1;
  while (x >= n + 2) x -= n + 2, n >>= 1, many <<= 1;
  --x;
  if (closed == 1) x = (x + n) % n;
  o = vec4(0);
  if (x >= 0 && x < n) for (int i = 0; i < many; ++i) o += texelFetch(from, ivec2(x * many + i, gl_FragCoord.y), 0) / float(many);
  o = store(o.rgb * ${range}, o.a);
}`;
// What is painted on a hub, round the clock and by radius: first cell by cell, then the sum of
// each and as many before it, so that nine passes give the sum of all from the top round to any
// place. Whole numbers, because those every chip can write exactly.
const windFrag = common + `uniform sampler2D from; uniform highp usampler2D sums; uniform int back; out uvec4 o;
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy);
  if (back > 0) { o = texelFetch(sums, at, 0) + (at.x < back ? uvec4(0) : texelFetch(sums, at - ivec2(back, 0), 0)); return; }
  float far = .5 * float(textureSize(from, 0).x); vec4 s = vec4(0);
  for (int k = 0; k < 4; ++k) {
    float a = (float(at.x) + .25 + .5 * float(k & 1)) / 512. * TAU, r = (float(at.y) + .25 + .5 * float(k >> 1)) / 128. * far;
    vec4 c = texelFetch(from, ivec2(far + r * sin(a), far - r * cos(a)), 0);
    s += vec4(c.rgb * c.a, c.a);
  }
  o = uvec4(s * 1048576.);
}`;
// Light too bright for a lens spreads a little.
const flareFrag = common + `uniform sampler2D from; uniform vec2 along; uniform float least; out vec4 o;
void main() {
  vec3 sum = vec3(0); vec2 at = gl_FragCoord.xy * 4.;
  if (least > 0.) for (int i = 0; i < 16; ++i) sum += max(texelFetch(from, ivec2(at) + ivec2(i & 3, i >> 2), 0).rgb - least, 0.) / 16.;
  else for (int i = -8; i <= 8; ++i) sum += textureLod(from, (gl_FragCoord.xy + float(i) * along) / vec2(textureSize(from, 0)), 0.).rgb * exp(-float(i * i) / 18.) / 7.5;
  o = vec4(sum, 1);
}`;

const view = common + `uniform vec3 eye; uniform mat3 aim; uniform vec3 centre;  // where the middle of the picture is, in pixels, and how many of them a length of 1 has
vec3 ray() { return aim * vec3((gl_FragCoord.xy - centre.xy) / centre.z, 1); }
// The turning parts on their disc, as the eye adds them up while they sweep over an angle.
uniform sampler2DArray block; uniform vec4 band; uniform float pitch, angle, sweep, pixel; uniform int wide, slices, every;
vec4 cell(float x, float row, float level, vec3 way) {
  float n = float(wide) / exp2(level), from = 2. * (float(wide) - n) + 2. * level, all = float(textureSize(block, 0).x);
  float u = (from + 1. + clamp((x + .5) * n, -.5, n + .5)) / all;
  return mix(textureLod(block, vec3(u, row, way.x), 0.), textureLod(block, vec3(u, row, way.y), 0.), way.z);
}
vec4 swept(vec2 q, float least) {
  float r = max(length(q), 1e-4), row = (r - band.x) / (band.y - band.x);
  if (row < 0. || row > 1.) return vec4(0);
  float a = turnOf(q), W = band.w > 0. ? min(pitch, band.w / r) : pitch, dx = W / float(wide), blur = max(sweep, 1.5 * least / r), k = fract(a / TAU) * float(slices / every);
  int k0 = int(k);
  vec3 way = vec3(k0 * every, (k0 + 1) * every % slices, k - float(k0));
  float top = log2(float(wide)), phi = a - angle;
  vec4 sum = vec4(0);
  if (blur > (W < pitch ? 4. * W : 3. * pitch)) {  // a blade is narrow against its blur: only how much of it there is matters
    sum = cell(0., row, top, way);
    if (blur > 3. * pitch) return sum * W / pitch;
    blur = sqrt(blur * blur + W * W);
    float all = 0.;
    for (float m = floor((phi - .5 * blur) / pitch); m <= ceil((phi + .5 * blur) / pitch); ++m) { float x = (phi - m * pitch) / blur; if (abs(x) < .5) all += 1. + cos(TAU * x); }
    return sum * W * all / blur;
  }
  float level = clamp(floor(log2(blur / (6. * dx))), 0., top - 2.), by = dx * exp2(level), all = 0.;
  blur = sqrt(max(blur * blur - 7.6 * by * by, 4. * by * by));  // broad columns blur a little by themselves
  int half_ = int(.5 * blur / by);
  for (int i = -half_; i <= half_; ++i) {
    float x = float(i) * by, h = 1. + cos(TAU * x / blur), y = phi + x;
    y -= pitch * round(y / pitch), all += h;
    if (abs(y) < .5 * W + by) sum += h * cell(y / W, row, level, way);
  }
  return sum / all;
}
// The same for a fan in its duct. Its blades throw light at each other and flex, so once they
// run into each other no edge of light or shade stands still between them; and what is behind
// them shows through, most of all at the root, where the gaps are widest.
// Where the blades are unlike along the radius, like the cooling fins of cylinders, that runs
// together as well. uneven: how far apart the fins are.
uniform sampler2D veil; uniform float veiled, uneven;
vec4 turning(vec2 q, float least) {
  vec4 s = swept(q, least);
  float mingled = uneven > 0. ? smoothstep(.6, 2.5, sweep / pitch) : 0.;
  if (mingled > 0.) {
    vec4 all = vec4(0); vec2 along = uneven * q / max(length(q), 1e-4);
    for (float i = -2.; i < 2.5; ++i) all += (1. + cos(i * PI / 3.)) * swept(q + i / 3. * along, least);
    s = mix(s, all / 6., mingled);
  }
  float run = veiled * smoothstep(.35, 1.6, sweep / pitch), row = (length(q) - band.x) / (band.y - band.x);
  if (run == 0. || row < 0. || row > 1.) return s;
  return max(s + run * textureLod(veil, vec2(turnOf(q) / TAU + .5 / float(slices), row), 0.), 0.) * (1. - run * mix(.42, .12, smoothstep(0., .8, row)));
}`;
// By how much the mean light of the blades has to change, at each radius and all round the
// clock, to be that of a wide sector.
const veilFrag = common + `uniform sampler2DArray block; uniform int slices, column; out vec4 o;
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy); int rows = textureSize(block, 0).y, far = slices / 6; vec4 sum = vec4(0); float all = 0.;
  for (int i = -far; i <= far; ++i) for (int j = -2; j <= 2; ++j) {
    float h = (1. + cos(PI * float(i) / float(far + 1))) * float(3 - abs(j));
    sum += h * texelFetch(block, ivec3(column, clamp(at.y + j * rows / 90, 0, rows - 1), (at.x + i + slices) % slices), 0), all += h;
  }
  o = sum / all - texelFetch(block, ivec3(column, at.y, at.x), 0);
}`;
// What stands still, with the marks painted on the hubs, which turn.
const stageFrag = view + `uniform sampler2D body, bright, marks, place; uniform highp usampler2DArray paint; uniform vec2 corner, angles, paintSize; uniform vec3 under0, under1; uniform float heat; uniform bool entire; out vec4 o;
vec4 ink(int x, int y, int j) { return x < 0 ? vec4(0) : vec4(texelFetch(paint, ivec3(x, y, j), 0)) / 2147483648.; }
vec4 upTo(int j, float row, float a) {  // all paint from the top round to a
  float t = a / TAU, k = floor(t), x = min((t - k) * 512., 511.99), y = clamp(row * 128. - .5, 0., 126.);
  ivec2 g = ivec2(x, y); vec4 s = vec4(0);
  for (int i = 0; i < 2; ++i) s += (k * ink(511, g.y + i, j) + mix(ink(g.x - 1, g.y + i, j), ink(g.x, g.y + i, j), fract(x))) * (i == 0 ? 1. - fract(y) : fract(y));
  return s;
}
void main() {  // entire: body and marks are those of the whole picture, with the blades in it
  ivec2 at = ivec2(gl_FragCoord.xy - corner), here = entire ? ivec2(gl_FragCoord.xy) : at;
  o = vec4(0);
  if (any(lessThan(here, ivec2(0))) || any(greaterThanEqual(here, textureSize(body, 0)))) return;
  o = texelFetch(body, here, 0);
  if (o.a == 0. || any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, textureSize(bright, 0)))) return;
  vec4 lit = texelFetch(bright, at, 0), k = texelFetch(marks, here, 0);
  o.rgb += vec3(1., .33, .07) * heat * lit.a;
  for (int j = 0; j < 2; ++j) if (k[2 + j] > .01 && paintSize[j] > 0.) {
    vec3 d = ray(), q = eye + d * (texelFetch(place, at, 0).r - eye.z) / d.z;
    float r = length(q.xy), a = turnOf(q.xy) - angles[j], blur = max(sweep, 2. * pixel / r), all = 0.;
    vec4 s = vec4(0);
    for (int i = 0; i < 4; ++i) { float h = acos((float(i) + .5) / 2. - 1.) / TAU * blur; s += upTo(j, r / paintSize[j], a + h) - upTo(j, r / paintSize[j], a - h), all += h / PI; }
    if (r < paintSize[j]) s /= all, o.rgb += k[2 + j] * (s.rgb - s.a * (j == 0 ? under0 : under1)) * lit.rgb / o.a;
  }
}`;
// The shadow the blades throw on what stands behind them.
const dimFrag = view + `uniform sampler2D body, bright, marks, place; uniform vec2 corner; out vec4 o;
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy - corner);
  o = vec4(0);
  if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, textureSize(bright, 0)))) return;
  vec4 lit = min(texelFetch(bright, at, 0), texelFetch(body, at, 0)), k = texelFetch(marks, at, 0);  // on the outline of a hub the first may be more than there is
  if (lit.r + lit.g < .01) return;
  vec3 d = ray(), q = eye + d * (texelFetch(place, at, 0).r - eye.z) / d.z;
  float t = (band.z - q.z) / sun.z;
  if (t > 0.) o = vec4(lit.rgb * (1. - k.b - k.a) * turning(q.xy + t * sun.xy, pixel + .04 * t).a, 0);
}`;
// What is left where no sun comes: the shadows of two rotors on one place do not make it darker than that.
const leastFrag = `#version 300 es
precision highp float; precision highp sampler2D; uniform sampler2D body, bright, marks; uniform vec2 corner; out vec4 o;
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy - corner);
  o = vec4(0);
  if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, textureSize(bright, 0)))) return;
  vec4 k = texelFetch(marks, at, 0);
  if (k.b + k.a < .01) o = vec4(max(texelFetch(body, at, 0).rgb - texelFetch(bright, at, 0).rgb, 0.), 0);
}`;
const spinFrag = view + unlike + `uniform sampler2D marks; uniform vec2 corner, which; uniform vec2 flicker; uniform vec3 shift; out vec4 o;
void main() {
  vec3 d = ray(), q = eye + d * (band.z - eye.z) / d.z - shift;
  o = turning(q.xy, pixel);
  if (o.a < .002) { o = vec4(0); return; }
  ivec2 at = ivec2(gl_FragCoord.xy - corner);
  if (all(greaterThanEqual(at, ivec2(0))) && all(lessThan(at, textureSize(marks, 0)))) o *= 1. - dot(texelFetch(marks, at, 0).rg, which);
  // Where the blades run into each other, what is unlike in them goes on shimmering.
  float x = turnOf(q.xy) - angle, other = unlike(mix(round(x / pitch) * pitch, x, smoothstep(.05, .4, sweep / pitch)));
  o.rgb *= ${range};
  // Where the sun glints on them it does not glint evenly, in air that is never quite still.
  other += flicker.x * smoothstep(.12, .5, o.g / o.a) * (noise3(vec3(q.xy / length(q.xy) * 9., flicker.y)) - .5);
  o.rgb *= 1. + other;
}`;
// A rotor whose axis does not point at you: pictures of all its positions, or one of now.
const looseFrag = view + `uniform sampler2D still; uniform vec4 spot; uniform float parts[64], drawn; uniform int first, count, layers; out vec4 o;
void main() {
  vec2 uv = (gl_FragCoord.xy - spot.xy) / spot.zw;
  o = vec4(0);
  if (uv != clamp(uv, 0., 1.)) return;
  if (drawn < 1.) for (int i = 0; i < count; ++i) { int k = (first + i) % layers; if (parts[k] > 0.) o += parts[k] * textureLod(block, vec3(uv, float(k)), 0.); }
  if (drawn > 0.) o = mix(o, textureLod(still, uv, 0.), drawn);
  o.rgb *= ${range};
}`;
const showFrag = view + `uniform sampler2D from, flare; uniform vec2 corner; uniform float exposure; out vec4 o;
void main() {
  vec4 c = texelFetch(from, ivec2(gl_FragCoord.xy), 0);
  vec2 at = (gl_FragCoord.xy - corner) / vec2(textureSize(flare, 0) * 4);
  if (at == clamp(at, 0., 1.)) c.rgb += .35 * c.a * textureLod(flare, at, 0.).rgb;
  vec3 x = max(c.rgb, 0.) / max(c.a, 1e-3) * exposure;
  x = (x * (2.51 * x + .03)) / (x * (2.43 * x + .59) + .14);
  x = mix(12.92 * x, 1.055 * pow(clamp(x, 1e-5, 1.), vec3(1. / 2.4)) - .055, step(.0031308, x));
  o = vec4(x * c.a, c.a);
}`;

// ----------------------------------------------------------------------- the painter

// Parallel light from direction d, on a square of half width `half` around c. Everything
// within `deep` of c counts. As a map from 0 to 1, or for the graphics chip from -1 to 1.
function parallel(d, c, half, deep, clip) {
  const x = norm(cross([0.01, 1, 0.02], d)), y = cross(d, x), k = clip ? 1 / half : 0.5 / half, o = clip ? 0 : 0.5, m = clip ? 1 : 0.5;
  const row = (v, s, o) => [...v.map(e => e * s), o - s * dot(v, c)];
  const [a, b, e] = [row(x, k, o), row(y, k, o), row(d, -m / deep, clip ? 0 : 0.5)];
  return [0, 1, 2, 3].flatMap(i => [a[i], b[i], e[i], i === 3 ? 1 : 0]);
}
const sunAt = norm([-0.5, 0.62, 0.66]), still = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
// The same three numbers for the nth point of an even spread, however many follow.
const spread = (n, k) => (0.5 + n * [0.7548777, 0.5698403, 0.3819660][k]) % 1;

// The programs of the painter: what sets the points, and what paints.
const passes = {
  sky: [quad, skyFrag], blur: [quad, blurFrag], sum: [quad, sumFrag], duct: [quad, ductFrag], copy: [quad, copyFrag], smear: [quad, smearFrag], flare: [quad, flareFrag], wind: [quad, windFrag],
  shade: [shadeVert, shadeFrag], reach: [reachVert, reachFrag], body: [bodyVert, bodyFrag], cut: [bodyVert, cutFrag], slice: [sliceVert, bodyFrag], pack: [quad, packFrag], veil: [quad, veilFrag],
  stage: [quad, stageFrag], dim: [quad, dimFrag], least: [quad, leastFrag], spin: [quad, spinFrag], loose: [quad, looseFrag], show: [quad, showFrag],
};
const trade = (a, b, names) => { for (const n of names) [a[n], b[n]] = [b[n], a[n]]; };

Render = class {
  static knows(aircraft) { return aircraft.id in models; }
  // All points of a model as the chip gets them, and nothing painted: for tests.
  static woven(aircraft) {
    const model = models[aircraft.id](aircraft), list = { keys: [], a: new Float32Array(4 * kStuffs), b: new Float32Array(4 * kStuffs), c: new Float32Array(4 * kStuffs) };
    const whole = parts => { const work = weave(parts, list); for (;;) { const { done, value } = work.next(); if (done) return value; } };
    return { model, body: whole(model.parts), rotors: (model.rotors || []).map(r => ({ ...r, blade: whole(r.blade), hub: whole(r.hub || []) })), stuffs: list.keys };
  }

  constructor() {
    this.canvas = document.createElement('canvas');
    const gl = this.gl = this.canvas.getContext('webgl2', { alpha: true, premultipliedAlpha: true, antialias: false, depth: false });
    if (!gl || !gl.getExtension('EXT_color_buffer_float') && !gl.getExtension('EXT_color_buffer_half_float')) throw new Error('no WebGL2');
    // Every WebGL 2 passes on 15 vectors or more. Firefox says 8 where it is told to resist fingerprinting, and holds us to it; that is too few for `body`.
    if (gl.getParameter(gl.MAX_VARYING_VECTORS) < 15) throw new Error('a WebGL2 of half the size');
    this.parallel = gl.getExtension('KHR_parallel_shader_compile');
    this.vao = gl.createVertexArray();
    this.programs = {}, this.textures = {}, this.meshes = {}, this.rotors = [], this.frame = gl.createFramebuffer();
    this.keep = { sun: sunAt, sunlight: [1.62, 1.50, 1.32], pose: still, shift: [0, 0, 0], theta: 0, first: 0, pitch: 0, jitter: [0, 0], seed: 0, loose: 0, handed: 1, moving: 0, want: 0, haze: 0, thin: false, entire: false, back: 0, fronts: [9, 9], cone: [0, 1], weights: new Float32Array(12).fill(0.016) };
    this.unit = 0, this.samples = Math.min(4, gl.getParameter(gl.MAX_SAMPLES)), this.largest = gl.getParameter(gl.MAX_TEXTURE_SIZE);
  }

  // -------------------------------------------------------- small change of WebGL

  // Has programs made ready, those that are not yet: a chip may take its time over each.
  *need(names) {
    const { gl } = this;
    for (const name of names) if (!this.programs[name]) {
      const program = gl.createProgram();
      for (const [i, type] of [gl.VERTEX_SHADER, gl.FRAGMENT_SHADER].entries()) {
        const s = gl.createShader(type);
        gl.shaderSource(s, passes[name][i]), gl.compileShader(s), gl.attachShader(program, s), gl.deleteShader(s);
      }
      gl.linkProgram(program);
      this.programs[name] = { program };
    }
    for (const name of names) while (this.parallel && !gl.getProgramParameter(this.programs[name].program, this.parallel.COMPLETION_STATUS_KHR)) yield 'wait';
  }
  texture(name, width, height, format, { layers = 0, levels = 1, repeat = false, sharp = false } = {}) {
    const { gl } = this, kind = layers ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D;
    this.drop(name);
    const t = this.textures[name] = { id: gl.createTexture(), kind, width, height };
    gl.bindTexture(kind, t.id);
    layers ? gl.texStorage3D(kind, levels, format, width, height, layers) : gl.texStorage2D(kind, levels, format, width, height);
    gl.texParameteri(kind, gl.TEXTURE_MIN_FILTER, sharp ? gl.NEAREST : levels > 1 ? gl.LINEAR_MIPMAP_LINEAR : gl.LINEAR);
    gl.texParameteri(kind, gl.TEXTURE_MAG_FILTER, sharp ? gl.NEAREST : gl.LINEAR);
    gl.texParameteri(kind, gl.TEXTURE_WRAP_S, repeat ? gl.REPEAT : gl.CLAMP_TO_EDGE);
    gl.texParameteri(kind, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    return t;
  }
  drop(...names) { for (const n of names) if (this.textures[n]) this.gl.deleteTexture(this.textures[n].id), delete this.textures[n]; }
  // Everything a shader wants to know, by name. What the pass does not say comes from `keep`.
  use(name, values = {}) {
    const { gl } = this, p = this.programs[name];
    if (!p.uniforms) {
      if (!gl.getProgramParameter(p.program, gl.LINK_STATUS)) throw new Error(`${name}: ${gl.getAttachedShaders(p.program).map(s => gl.getShaderInfoLog(s)).join(' ')} ${gl.getProgramInfoLog(p.program)}`);
      p.uniforms = Array.from({ length: gl.getProgramParameter(p.program, gl.ACTIVE_UNIFORMS) }, (_, i) => {
        const { name: n, type } = gl.getActiveUniform(p.program, i);
        return { name: n.replace('[0]', ''), type, at: gl.getUniformLocation(p.program, n) };
      });
    }
    gl.useProgram(p.program);
    let unit = 0;
    for (const { name: n, type, at } of p.uniforms) {
      const v = n in values ? values[n] : this.keep[n];
      if (type === gl.FLOAT) typeof v === 'number' ? gl.uniform1f(at, v) : gl.uniform1fv(at, v);
      else if (type === gl.INT || type === gl.BOOL) gl.uniform1i(at, v);
      else if (type === gl.FLOAT_VEC2) gl.uniform2fv(at, v);
      else if (type === gl.FLOAT_VEC3) gl.uniform3fv(at, v);
      else if (type === gl.FLOAT_VEC4) gl.uniform4fv(at, v);
      else if (type === gl.FLOAT_MAT3) gl.uniformMatrix3fv(at, false, v);
      else if (type === gl.FLOAT_MAT4) gl.uniformMatrix4fv(at, false, v);
      else {
        const t = this.textures[v || n];
        gl.activeTexture(gl.TEXTURE0 + unit), gl.bindTexture(type === gl.SAMPLER_2D_ARRAY || type === gl.UNSIGNED_INT_SAMPLER_2D_ARRAY ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D, t ? t.id : null), gl.uniform1i(at, unit++);
      }
    }
  }
  onto(names, { layer, level = 0, depth } = {}) {
    const { gl } = this;
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.frame);
    const list = [names].flat();
    for (let i = 0; i < 3; ++i) {
      const t = this.textures[list[i]], where = gl.COLOR_ATTACHMENT0 + i;
      if (t && layer !== undefined) gl.framebufferTextureLayer(gl.FRAMEBUFFER, where, t.id, level, layer);
      else gl.framebufferTexture2D(gl.FRAMEBUFFER, where, gl.TEXTURE_2D, t ? t.id : null, level);
    }
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, depth ? this.textures[depth].id : null, 0);
    gl.drawBuffers(list[0] ? list.map((_, i) => gl.COLOR_ATTACHMENT0 + i) : [gl.NONE]);
    const t = this.textures[list[0] || depth];
    gl.viewport(0, 0, t.width >> level, t.height >> level);
  }
  // Draws a mesh with a program, skin after skin, and again where there is a second engine.
  // `hub`: only what turns with that rotor.
  draw(program, name, how, { copies = 1, hub } = {}) {
    const { gl } = this, m = this.meshes[name];
    for (const r of m.ranges) {
      if (hub !== undefined && r.hub !== hub) continue;
      for (const shift of hub === undefined && r.twin ? this.places : [this.keep.shift]) {
        this.use(r.cut && program === 'body' ? 'cut' : program, { reachA: name + 'A', reachB: name + 'B', reachC: name + 'C', skin: r.texture, skinned: r.skinned, shift, ...how });
        gl.bindVertexArray(m.vao), gl.drawElementsInstanced(gl.TRIANGLES, r.count, gl.UNSIGNED_INT, 4 * r.start, copies);
      }
    }
  }
  fill() { this.gl.bindVertexArray(this.vao), this.gl.drawArrays(this.gl.TRIANGLES, 0, 3); }
  // The new picture as the nth of an average.
  average(n, draw) {
    const { gl } = this;
    if (n > 1) gl.enable(gl.BLEND), gl.blendColor(0, 0, 0, 1 / n), gl.blendFunc(gl.CONSTANT_ALPHA, gl.ONE_MINUS_CONSTANT_ALPHA);
    draw(), gl.disable(gl.BLEND);
  }
  depthMap(name, size) {
    const { gl } = this;
    this.texture(name, size, size, gl.DEPTH_COMPONENT24);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE), gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_FUNC, gl.LEQUAL);
  }
  // Fills a depth map with what `things` draws.
  shadows(name, things) {
    const { gl } = this;
    this.onto([], { depth: name }), gl.clear(gl.DEPTH_BUFFER_BIT), gl.enable(gl.DEPTH_TEST), gl.enable(gl.POLYGON_OFFSET_FILL), gl.polygonOffset(2, 3);
    things(), gl.disable(gl.DEPTH_TEST), gl.disable(gl.POLYGON_OFFSET_FILL);
  }

  // -------------------------------------------------------------- before the first picture

  // All work that does not depend on the size, in pieces of a few milliseconds.
  *prepare(aircraft) {
    const { gl, keep } = this;
    gl.disable(gl.BLEND);
    const model = this.model = models[aircraft.id](aircraft); this.places = [keep.shift, ...model.twin ? [model.twin] : []];
    const wing = !!model.wing, rotors = model.rotors || [], loose = rotors.some(r => r.free);
    yield* this.need([
      ...this.wing === wing ? [] : ['sky', 'blur', 'sum'], 'copy', 'flare', 'shade', 'reach', 'body', ...model.cuts ? ['cut'] : [], 'stage', 'show',
      ...rotors.some(r => r.paint) ? ['wind'] : [], ...loose ? ['loose', 'smear'] : [], ...rotors.some(r => !r.free) ? ['slice', 'pack', 'spin'] : [], ...model.duct ? ['duct', 'veil'] : ['dim'], ...rotors.length > 1 ? ['least'] : [],
    ]);
    if (this.wing !== wing) this.wing = undefined, yield* this.daylight(wing), this.wing = wing;
    yield;

    const list = { keys: [], a: new Float32Array(4 * kStuffs), b: new Float32Array(4 * kStuffs), c: new Float32Array(4 * kStuffs) }, holes = model.cuts || [];
    this.rotors = (model.rotors || []).map((r, i) => ({ rest: 0, z: 0, hub: [], ...r, name: 'spin' + i, pitch: TAU / r.blades, clockwise: r.against ? !aircraft.clockwise : aircraft.clockwise }));
    keep.fronts = [0, 1].map(i => this.rotors[i] && !this.rotors[i].free ? this.rotors[i].z : 9);
    yield* this.mesh('body', [...model.parts, ...this.rotors.flatMap((r, i) => r.hub.map(p => ({ ...p, hub: i + 1 })))], list);
    for (const r of this.rotors) yield* this.mesh(r.name, r.blade, list), r.free || this.measure(r);
    Object.assign(keep, {
      stuffA: list.a, stuffB: list.b, stuffC: list.c, cutCount: holes.length,
      cutAt: new Float32Array(32).map((_, i) => { const c = holes[i >> 2]; return c ? [c.x, c.y, c.wide, c.high ?? c.wide][i & 3] : 0; }),
      cutHow: new Float32Array(16).map((_, i) => { const c = holes[i >> 1]; return c ? i & 1 ? (c.spin || 0) * rad : c.n ?? 2 : 0; }),
    });
    yield* this.marks(list);

    const d = model.duct;
    keep.bore = d ? [d.mouth, d.wall, d.face, d.hub] : [0, 1, -1, 0], keep.cone = d ? [d.face + d.nose, d.hub / d.nose] : [0, 1], keep.odd = d && d.odd || [0, 0];
    if (d) {  // light goes back and forth between the walls of the intake
      for (const name of ['ductA', 'ductB']) this.texture(name, 64, 48, gl.RGBA16F, { repeat: true });
      for (let i = 0; i < 4; ++i) this.onto(i % 2 ? 'ductB' : 'ductA'), this.use('duct', { duct: i % 2 ? 'ductA' : 'ductB' }), this.fill(), yield;
      this.drop('duct', 'ductA'), this.textures.duct = this.textures.ductB, delete this.textures.ductB;
    }
    this.depthMap('near', 512);
    yield* this.reach('body', d ? 36 : 60);
    for (const r of this.rotors) yield* this.reach(r.name, d ? 48 : 64, r);
    this.drop('near');
    this.depthMap('shadeBody', 1536), this.depthMap('shadeSpin', 640);
    this.stand(model);
  }
  // The sky, the apron, and what they look like in dull mirrors.
  *daylight(wing) {
    const { gl } = this, half = gl.RGBA16F;
    this.texture('raw', 512, 256, half, { levels: 6, repeat: true });
    this.onto('raw'), this.use('sky', { wing: wing ? 1 : 0 }), this.fill();
    gl.bindTexture(gl.TEXTURE_2D, this.textures.raw.id), gl.generateMipmap(gl.TEXTURE_2D);
    yield;
    this.texture('env', 512, 256, half, { levels: 6, repeat: true });
    for (let i = 0; i < 6; ++i) this.onto('env', { level: i }), this.use('blur', { env: 'raw', rough: i / 5, rays: i ? 64 : 1, size: [512 >> i, 256 >> i] }), this.fill(), yield;
    this.texture('light', 9, 1, half, { sharp: true });
    this.onto('light'), this.use('sum', { env: 'raw' }), this.fill();
    this.drop('raw');
  }
  // The box a free rotor stays in, and the way from its own axes to those of the engine.
  sweptBy(r, around) {
    const move = p => turn([{ at: () => p }], r)[0].at(), o = move([0, 0, 0]), { data } = this.meshes[r.name], points = [];
    r.pose = [[1, 0, 0], [0, 1, 0], [0, 0, 1]].flatMap(e => [...move(e).map((x, k) => x - o[k]), 0]).concat(o, 1);
    for (let i = 0; i < data.length; i += 7 * kEach) for (let k = 0; k < 24; ++k) {
      const a = k * TAU / 24, [x, y, z] = data.subarray(i, i + 3), p = move([x * Math.cos(a) + y * Math.sin(a), y * Math.cos(a) - x * Math.sin(a), z]);
      if (dot(p, p) < 16) points.push(p);  // what is further away is out of the picture
    }
    return around(points);
  }
  *mesh(name, parts, list) {
    const { gl } = this, work = weave(parts, list);
    let step;
    while (!(step = work.next()).done) yield;
    const { data, index, ranges, points } = step.value, vao = gl.createVertexArray(), buffers = [gl.createBuffer(), gl.createBuffer()];
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, buffers[0]), gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, buffers[1]), gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, index, gl.STATIC_DRAW);
    [3, 3, 4, 2].reduce((from, n, i) => (gl.enableVertexAttribArray(i), gl.vertexAttribPointer(i, n, gl.FLOAT, false, 4 * kEach, 4 * from), from + n), 0);
    const low = [9, 9, 9], high = [-9, -9, -9];
    for (let i = 0; i < data.length; i += kEach) for (let k = 0; k < 3; ++k) low[k] = Math.min(low[k], data[i + k]), high[k] = Math.max(high[k], data[i + k]);
    const middle = low.map((x, k) => (x + high[k]) / 2);
    this.meshes[name] = { vao, buffers, ranges, points, data, middle, size: Math.hypot(...low.map((x, k) => high[k] - x)) / 2, across: [low, high] };
    yield;
    for (const [i, r] of ranges.entries()) {
      r.texture = undefined, r.skinned = [0, 1, 1];
      if (!r.skin && !r.front) continue;
      let [wide, high_] = r.size;
      if (r.front) {  // painted as you see it, y up
        let most = 0;
        for (let k = r.start; k < r.start + r.count; ++k) { const at = kEach * index[k]; most = Math.max(most, Math.abs(data[at]), Math.abs(data[at + 1])); }
        wide = high_ = 2 * most;
      }
      const c = document.createElement('canvas').getContext('2d'), k = Math.min(2048 / wide, 1024 / high_, 640);
      c.canvas.width = Math.max(8, Math.round(k * wide)), c.canvas.height = Math.max(8, Math.round(k * high_));
      c.setTransform(c.canvas.width / wide, 0, 0, c.canvas.height / high_, 0, 0);
      if (r.front) c.translate(wide / 2, high_ / 2);
      (r.skin || r.front)(c, { wide, high: high_ });
      const t = r.texture = `skin ${name} ${i}`, { width, height } = c.canvas;
      this.texture('fresh', width, height, gl.SRGB8_ALPHA8, { sharp: true }), gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, gl.RGBA, gl.UNSIGNED_BYTE, c.canvas);
      const { id } = this.texture(t, width, height, gl.SRGB8_ALPHA8, { levels: 1 + Math.floor(Math.log2(Math.max(width, height))), repeat: !r.front });
      this.onto(t), this.use('copy', { from: 'fresh', gain: 1, thin: true }), this.fill(), this.drop('fresh');
      gl.bindTexture(gl.TEXTURE_2D, id), gl.generateMipmap(gl.TEXTURE_2D);
      r.skinned = r.front ? [2, wide / 2, high_ / 2] : [1, 1, 1], c.canvas.width = 0;
      yield;
    }
  }
  // Which ring of the disc the blades of a rotor sweep, and how wide one is.
  measure(r) {
    const { data } = this.meshes[r.name];
    let low = 99, high = 0, wide = 0, lean = 0;
    for (let i = 0; i < data.length; i += kEach) {
      const x = data[i], y = data[i + 1], far = Math.hypot(x, y);
      low = Math.min(low, far), high = Math.max(high, far), wide = Math.max(wide, far * Math.abs(Math.atan2(x, y))), lean = Math.max(lean, Math.abs(Math.atan2(x, y)));
    }
    r.inner = Math.max(0, 0.94 * low - 0.02), r.outer = 1.015 * high + 0.01, r.wide = 2 * wide * 1.06 + 0.04;
    if (r.wide > 0.8 * r.pitch * high) r.wide = 0;  // the blades overlap, or nearly so
    r.copies = Math.min(r.blades, 2 * Math.floor(0.55 + lean / r.pitch) + 1);  // so many can be seen between one and the next
  }
  // Paint on the hubs turns with them: kept as running sums round the clock, so that any
  // blur of it costs the same.
  *marks(list) {
    const { gl, keep } = this;
    keep.paintSize = [0, 0], keep.under0 = keep.under1 = [0, 0, 0];
    if (!this.rotors.some(r => r.paint)) return;
    this.texture('paint', 512, 128, gl.RGBA32UI, { layers: 2, sharp: true });
    for (const name of ['sumsA', 'sumsB']) this.texture(name, 512, 128, gl.RGBA32UI, { sharp: true });
    for (const [j, r] of this.rotors.entries()) if (r.paint) {
      const size = 512, c = Object.assign(document.createElement('canvas'), { width: size, height: size }).getContext('2d');
      const far = r.painted || Math.max(...r.hub.flatMap(p => [0, 0.5, 1].map(v => Math.hypot(...p.at(0, v).slice(0, 2)))));
      c.setTransform(size / 2 / far, 0, 0, -size / 2 / far, size / 2, size / 2), r.paint(c);
      this.texture('fresh', size, size, gl.SRGB8_ALPHA8, { sharp: true }), gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, gl.RGBA, gl.UNSIGNED_BYTE, c.canvas), c.canvas.width = 0;
      for (let k = 0; k < 10; ++k) this.onto(k === 9 ? 'paint' : k % 2 ? 'sumsB' : 'sumsA', k === 9 ? { layer: j } : {}), this.use('wind', { from: 'fresh', sums: k % 2 ? 'sumsA' : 'sumsB', back: k && 2 ** (k - 1) }), this.fill();
      const n = 4 * numberOf(list, r.hub[0].stuff);
      keep.paintSize[j] = far, keep['under' + j] = [0, 1, 2].map(i => list.a[n + i] * (1 - list.a[n + 3])), yield;
    }
    this.drop('fresh', 'sumsA', 'sumsB');
  }
  // How much of the light from each direction gets to each point of a mesh.
  *reach(name, rays, rotor) {
    const { gl, keep } = this, m = this.meshes[name], grid = [256, Math.ceil(m.points / 256)], names = ['A', 'B', 'C'].map(x => name + x), half = m.size * 1.02, deep = half + (rotor ? 1.5 : 0.1);
    for (const n of names) this.texture(n, ...grid, gl.RGBA16F, { sharp: true }), this.onto(n), gl.clearColor(0, 0, 0, 0), gl.clear(gl.COLOR_BUFFER_BIT);
    const low = keep.bore[0] ? 0.08 : -1, many = rotor ? Math.min(rotor.blades, 7) : 1, turnOf = rotor ? { pitch: rotor.pitch, first: -(many >> 1) } : {}, slack = 2 * half / 512;
    for (let i = 0; i < rays; ++i) {  // down an intake light comes from the front only
      const z = low + (1 - low) * ((i + 0.5) / rays), a = i * 2.399963, side = Math.sqrt(1 - z * z), from = [side * Math.cos(a), side * Math.sin(a), z], cam = parallel(from, m.middle, half, deep, true);
      this.shadows('near', () => {
        this.draw('shade', name, { cam, ...turnOf }, { copies: many });
        if (rotor && !rotor.free) this.draw('shade', 'body', { cam }, { hub: this.rotors.indexOf(rotor) + 1 });
      });
      this.onto(names), gl.enable(gl.BLEND), gl.blendFunc(gl.ONE, gl.ONE);
      this.use('reach', { shade: 'near', sunView: parallel(from, m.middle, half, deep), from, slack: 1.5 * slack, share: 2 * (1 - low) / rays, grid });
      gl.bindVertexArray(m.vao), gl.drawArrays(gl.POINTS, 0, m.points), gl.disable(gl.BLEND);
      if (i % 6 === 5) yield;
    }
  }
  // Where the viewer stands. `fit`: rings [radius, z]; the circle round them becomes the
  // circle of 1 of the plain drawing. `middle`: what is in the centre, if not that.
  stand({ view: { away = 12, left = 5, below = 1, to = [0, 0, -0.4] } = {}, fit = [[1, 0]], middle }) {
    const { keep } = this, a = left * rad, b = below * rad;
    const eye = keep.eye = [to[0] - away * Math.sin(a) * Math.cos(b), to[1] - away * Math.sin(b), to[2] + away * Math.cos(a) * Math.cos(b)];
    const ahead = norm(to.map((v, i) => v - eye[i])), right = norm(cross(ahead, [0, 1, 0])), up = cross(right, ahead);
    const see = p => { const q = p.map((v, i) => v - eye[i]), w = dot(q, ahead); return [dot(q, right) / w, dot(q, up) / w]; };
    const seen = fit.flatMap(([r, z]) => Array.from({ length: 60 }, (_, i) => see([r * Math.cos(i * TAU / 60), r * Math.sin(i * TAU / 60), z])));
    const [x, y] = [0, 1].map(k => [Math.min(...seen.map(s => s[k])), Math.max(...seen.map(s => s[k]))]), size = Math.max(x[1] - x[0], y[1] - y[0]) / 2;
    this.away = away;
    const [cx, cy] = middle ? see(middle) : [(x[0] + x[1]) / 2, (y[0] + y[1]) / 2];
    this.see = p => { const [x, y] = see(p); return [(x - cx) / size, (y - cy) / size]; };
    keep.aim = [...right.map(v => v * size), ...up.map(v => v * size), ...ahead.map((v, i) => v + right[i] * cx + up[i] * cy)];
    const near = away - 4, far = away + 6, m = (far + near) / (far - near), k = -2 * far * near / (far - near);
    this.cam = ([x0, y0, x1, y1]) => {  // the picture of a part of all that
      const row = (v, half, middle, c) => { const s = 1 / (size * half), shift = c * s + middle / half; return [...v.map((e, i) => e * s - ahead[i] * shift), -s * dot(v, eye) + shift * dot(ahead, eye)]; };
      const X = row(right, (x1 - x0) / 2, (x0 + x1) / 2, cx), Y = row(up, (y1 - y0) / 2, (y0 + y1) / 2, cy), Z = [...ahead.map(e => e * m), k - m * dot(ahead, eye)], W = [...ahead, -dot(ahead, eye)];
      return [0, 1, 2, 3].flatMap(i => [X[i], Y[i], Z[i], W[i]]);
    };
    const around = points => points.map(this.see).reduce(([a, b, c, d], [x, y]) => [Math.min(a, x), Math.min(b, y), Math.max(c, x), Math.max(d, y)], [9, 9, -9, -9]);
    const { data } = this.meshes.body, points = [];
    for (let i = 0; i < data.length; i += 3 * kEach) points.push(data.subarray(i, i + 3));
    this.reaches = around(points.map(p => [...p]));
    for (const r of this.rotors) r.reaches = r.free ? this.sweptBy(r, around) : around(Array.from({ length: 60 }, (_, i) => [r.outer * Math.cos(i * TAU / 60), r.outer * Math.sin(i * TAU / 60), r.z]));
  }

  // --------------------------------------------------------------------- the pictures

  // All that belongs to pictures of one size, exchanged for what was set aside: so the old
  // ones can still be shown while the new ones are made.
  swap() {
    const { aside } = this;
    trade(this, aside, ['corner', 'bodyAt', 'unit', 'windowOf', 'taken', 'most', 'crowd', 'wholes', 'wholeAt']), trade(this.keep, aside.keep, ['centre', 'corner', 'pixel']);
    this.rotors.forEach((r, i) => trade(r, aside.rotors[i], ['band', 'size', 'slices', 'every', 'at', 'small', 'done', 'stills', 'stillAt']));
    trade(this.textures, aside.textures, ['body', 'bright', 'marks', 'place', 'flare', 'stage', 'whole', 'wholeMarks', ...this.rotors.flatMap(r => [' block', ' veil', ' still'].map(x => r.name + x))]);
  }
  setAside() { if (!this.aside) this.relax(), this.aside = { keep: {}, textures: {}, rotors: this.rotors.map(() => ({})) }, this.swap(); }
  forget() {
    for (const t of Object.values(this.aside?.textures || {})) if (t) this.gl.deleteTexture(t.id);
    this.aside = undefined;
  }

  // Memory for pictures of a size: `unit` pixels for the circle of 1, whose centre is at
  // x, y of an area of width by height pixels.
  resize({ unit, x, y, width, height }) {
    const { gl, keep } = this, all = [this.reaches, ...this.rotors.map(r => r.reaches)];
    this.relax();
    const frame = this.frameOf = list => {  // whole pixels, from the left and from the top
      const [x0, y0, x1, y1] = [0, 1].map(i => Math.min(...list.map(r => r[i]))).concat([2, 3].map(i => Math.max(...list.map(r => r[i]))));
      const left = Math.max(0, Math.floor(x + x0 * unit - 2)), top = Math.max(0, Math.floor(y - y1 * unit - 2));
      return { left, top, wide: Math.max(1, Math.min(width, Math.ceil(x + x1 * unit + 2)) - left), high: Math.max(1, Math.min(height, Math.ceil(y - y0 * unit + 2)) - top) };
    };
    const whole = this.corner = frame(all), body = this.bodyAt = frame([this.reaches]);
    this.unit = unit;
    keep.centre = [x - whole.left, whole.high - (y - whole.top), unit];
    this.windowOf = f => { const x0 = (f.left - x) / unit, y1 = (y - f.top) / unit; return [x0, y1 - f.high / unit, x0 + f.wide / unit, y1]; };
    keep.corner = [body.left - whole.left, whole.high - (body.top - whole.top) - body.high];
    keep.pixel = this.away * Math.hypot(...keep.aim.slice(0, 3)) / unit;
    this.farthest = keep.pixel * 1.05 * Math.max(...[0, whole.wide].flatMap(i => [0, whole.high].map(j => Math.hypot(i - keep.centre[0], j - keep.centre[1]))));
    const half = gl.RGBA16F, { wide, high } = body;
    for (const name of ['body', 'bright', 'marks']) this.texture(name, wide, high, half, { sharp: true });
    this.texture('place', wide, high, half, { sharp: true }), this.texture('placeDepth', wide, high, gl.DEPTH_COMPONENT24, { sharp: true });
    this.texture('flare', Math.max(1, wide >> 2), Math.max(1, high >> 2), half);
    this.texture('stage', whole.wide, whole.high, half, { sharp: true });
    const wheels = this.rotors.some(r => !r.free);
    for (const name of wheels ? ['whole', 'wholeMarks'] : []) this.texture(name, whole.wide, whole.high, half, { sharp: true });
    this.most = wheels ? [whole.wide, whole.high] : [wide, high], this.taken = this.wholes = 0;
    for (const r of this.rotors) this.room(r, unit), this.most = this.most.map((n, i) => Math.max(n, r.size[i])), this.onto(r.name + ' block', { layer: 0 }), this.sure();
    this.gather();
    if (gl.getError()) throw new RangeError('the graphics chip has no room for this picture');
  }
  sure() { const { gl } = this; if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) throw new RangeError('the graphics chip has no room for this picture'); }
  // What pictures are painted on, with several samples a pixel. It takes more memory than all
  // the rest and is given back whenever there is nothing to paint.
  gather() {
    const { gl, most } = this, crowd = this.crowd = { frame: gl.createFramebuffer(), colour: gl.createRenderbuffer(), depth: gl.createRenderbuffer() };
    this.texture('flat', ...most, gl.SRGB8_ALPHA8);
    gl.bindFramebuffer(gl.FRAMEBUFFER, crowd.frame);
    for (const [what, format, where] of [['colour', gl.SRGB8_ALPHA8, gl.COLOR_ATTACHMENT0], ['depth', gl.DEPTH_COMPONENT24, gl.DEPTH_ATTACHMENT]]) {
      gl.bindRenderbuffer(gl.RENDERBUFFER, crowd[what]);
      gl.renderbufferStorageMultisample(gl.RENDERBUFFER, this.samples, format, ...most);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, where, gl.RENDERBUFFER, crowd[what]);
    }
    this.sure();
  }
  relax() {
    const { gl, crowd } = this;
    if (crowd) gl.deleteFramebuffer(crowd.frame), gl.deleteRenderbuffer(crowd.colour), gl.deleteRenderbuffer(crowd.depth), this.drop('flat', 'spare', 'placeDepth');
    this.crowd = undefined;
  }

  // Memory for one rotor: columns between two blades, rows from its hub to its tips, and
  // a layer for each direction of the clock face.
  room(r, unit) {
    const { gl, keep } = this;
    if (r.free) return this.freeRoom(r);
    const outer = Math.min(r.outer, Math.max(r.inner + 0.1, this.farthest)), fine = Math.ceil((outer - r.inner) / keep.pixel), slices = this.model.duct ? 128 : 96;
    const across = r.wide || r.pitch * outer, wide = 2 ** Math.round(clamp(Math.log2(across / keep.pixel / 0.85), 5, 8)), columns = 2 * wide - 1 + 2 * (Math.log2(wide) + 1);
    const rows = Math.round(clamp(fine, 48, 64e6 / this.rotors.length / (4 * columns * slices)));  // no more than 64 MB
    r.band = [r.inner, outer, r.z, r.wide], r.size = [wide, rows], r.slices = slices, r.every = 0;
    this.texture(r.name + ' block', columns, rows, gl.SRGB8_ALPHA8, { layers: r.slices });
    if (this.model.duct) this.texture(r.name + ' veil', slices, rows, gl.RGBA16F, { repeat: true });
  }
  // The sun is not a point: every sample of a picture sees it a little elsewhere.
  sunFor(n, much = 0.014) { const a = TAU * spread(n, 0), l = n ? much * Math.sqrt(spread(n, 1)) : 0; return norm([sunAt[0] + l * Math.cos(a), sunAt[1] + l * Math.sin(a), sunAt[2]]); }
  // A picture of `wide` by `high` pixels, left in the lower corner of `flat`.
  scene([wide, high], things) {
    if (!this.crowd) this.gather();
    const { gl, crowd } = this;
    gl.bindFramebuffer(gl.FRAMEBUFFER, crowd.frame), gl.viewport(0, 0, wide, high), gl.enable(gl.DEPTH_TEST), gl.enable(gl.SCISSOR_TEST), gl.scissor(0, 0, wide, high);
    gl.clearColor(0, 0, 0, 0), gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    things(), gl.disable(gl.DEPTH_TEST);
    this.onto('flat'), gl.bindFramebuffer(gl.READ_FRAMEBUFFER, crowd.frame);
    gl.blitFramebuffer(0, 0, wide, high, 0, 0, wide, high, gl.COLOR_BUFFER_BIT, gl.NEAREST), gl.disable(gl.SCISSOR_TEST);
  }
  // How soft shadows on a rotor are, as a share of a map that reaches so far: at least as the slices
  // lie apart, or their edges have teeth; in a duct more, or the blades there look stained.
  soft(r, half) { return (this.model.duct ? 3 : 1) * TAU / r.slices * mix(r.inner, r.outer, 0.3) / 2 / half; }
  hidden(things) { const { gl } = this; gl.colorMask(false, false, false, false), things(), gl.colorMask(true, true, true, true); }  // stands in the way, but is not painted

  // What passes along direction k of the clock face while the engine turns by one blade.
  slice(r, k, round) {
    const { gl } = this, m = this.meshes[r.name], [wide, high] = r.size, many = r.copies, hub = { hub: this.rotors.indexOf(r) + 1 };
    const [a, x, y] = [2, 0, 1].map(i => spread(round, i) - 0.5), theta = (k + a) / r.slices * TAU, c = Math.cos(theta), s = Math.sin(theta), [mx, my, mz] = m.middle;
    const turning = { theta, pitch: r.pitch, first: -(many >> 1) }, box = [this.sunFor(round), [mx * c + my * s, my * c - mx * s, mz], 1.02 * m.size, 1.02 * m.size + 1.5];
    this.shadows('shadeSpin', () => (this.draw('shade', r.name, { cam: parallel(...box, true), ...turning }, { copies: many }), this.draw('shade', 'body', { cam: parallel(...box, true) }, hub)));
    const how = { ...turning, band: r.band, jitter: [2 * x / wide, 2 * y / high], shade: 'shadeSpin', sunView: parallel(...box), slack: 4 * m.size / 640, seed: (k * 7.1 + round * 17.31) % 97, haze: this.soft(r, box[2]) };
    this.scene(r.size, () => {
      this.hidden(() => this.rotors.forEach((q, i) => q.free || q !== r && q.z < r.z || this.draw('slice', 'body', { ...how, first: 0 }, { hub: i + 1 })));  // its own hub, and one that stands before it
      this.draw('slice', r.name, { ...how, moving: 1, handed: r.clockwise ? 1 : -1 }, { copies: many });
    });
    this.average(round + 1, () => (this.onto(r.name + ' block', { layer: k }), this.use('pack', { from: 'flat', wide, closed: r.wide ? 0 : 1 }), this.fill()));
  }
  // Once all slices are there.
  veil(r) { const wide = r.size[0]; this.onto(r.name + ' veil'), this.use('veil', { block: r.name + ' block', slices: r.slices, column: 2 * (wide - 1) + 2 * Math.log2(wide) + 1 }), this.fill(); }
  angleOf(r, angle) { return r.against ? -angle - r.rest : angle; }
  // The wheels at rest, and all round them, painted in one piece where they stand: no edge has to come out of a block.
  entire(angle) {
    const { gl, model } = this, m = this.meshes.body, wheels = this.rotors, { wide, high } = this.corner, size = [wide, high];
    if (this.wholeAt !== angle) this.wholeAt = angle, this.wholes = 0;
    const n = this.wholes, sun = this.sunFor(n), far = Math.min(Math.max(...wheels.map(r => r.outer)), 2.6), middle = [0, 0, wheels.reduce((z, r) => z + r.z / wheels.length, 0)];
    const own = [sun, middle, 1.05 * far, 1.05 * far + 1.5], box = model.duct ? [sun, m.middle, 1.02 * m.size, 1.1 * m.size] : [sun, m.middle, Math.max(1.02 * m.size, far), 1.1 * m.size + far];
    const all = (program, how) => wheels.forEach(r => this.draw(program, r.name, { ...how, handed: r.clockwise ? 1 : -1, haze: this.soft(r, own[2]), theta: this.angleOf(r, angle), pitch: r.pitch }, { copies: r.blades }));
    this.shadows('shadeBody', () => { const cam = parallel(...box, true); this.draw('shade', 'body', { cam }), model.duct || all('shade', { cam }); });
    this.shadows('shadeSpin', () => { const cam = parallel(...own, true); all('shade', { cam }), wheels.forEach((r, i) => this.draw('shade', 'body', { cam }, { hub: i + 1 })); });
    const how = { cam: this.cam(this.windowOf(this.corner)), jitter: [(2 * spread(n, 0) - 1) / wide, (2 * spread(n, 1) - 1) / high], seed: (n * 17.31) % 97 };
    for (const [want, name, times] of [[0, 'whole', 99], [2, 'wholeMarks', wheels.some(r => r.paint) ? 6 : 0]]) if (n < times) {
      this.scene(size, () => {
        this.draw('body', 'body', { ...how, want, shade: 'shadeBody', sunView: parallel(...box), slack: 3 * box[2] / 1536 });
        for (const shift of this.places) all('body', { ...how, want, shift, shade: 'shadeSpin', sunView: parallel(...own), slack: 4 * own[2] / 640, moving: 1 });
      });
      this.average(n + 1, () => (this.onto(name), this.use('copy', { from: 'flat', gain: want ? 1 : most }), this.fill()));
    }
    ++this.wholes;
  }
  // The nth sample of what stands still, in steps.
  *stands(n) {
    const { gl } = this, m = this.meshes.body, { wide, high } = this.bodyAt, size = [wide, high], win = this.windowOf(this.bodyAt), box = [this.sunFor(n), m.middle, 1.02 * m.size, 1.1 * m.size];
    this.shadows('shadeBody', () => this.draw('shade', 'body', { cam: parallel(...box, true) })), yield;
    const how = { cam: this.cam(win), jitter: [(2 * spread(n, 0) - 1) / wide, (2 * spread(n, 1) - 1) / high], shade: 'shadeBody', sunView: parallel(...box), slack: 3 * m.size / 1536, seed: (n * 17.31) % 97 };
    for (const [want, name, times] of [[0, 'body', 99], [2, 'marks', 6], [1, 'bright', 3]]) {
      if (n >= times || !this.rotors.length && want === 2) continue;
      this.scene(size, () => this.draw('body', 'body', { ...how, want })), yield;
      this.average(n + 1, () => (this.onto(name), gl.viewport(0, 0, wide, high), this.use('copy', { from: 'flat', gain: want === 2 ? 1 : most }), this.fill()));
      if (want === 0) {
        const spill = (to, from, along, least) => (this.onto(to), this.use('flare', { from, along, least }), this.fill());
        if (!this.textures.spare) this.texture('spare', Math.max(1, wide >> 2), Math.max(1, high >> 2), gl.RGBA16F);
        spill('flare', 'body', [0, 0], 1.9);
        for (const step of [1, 2.3]) spill('spare', 'flare', [step, 0], 0), spill('flare', 'spare', [0, step], 0);
      }
      yield;
    }
    if (!n && this.rotors.length) this.onto('place', { depth: 'placeDepth' }), gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT), gl.enable(gl.DEPTH_TEST), this.draw('shade', 'body', how), gl.disable(gl.DEPTH_TEST), yield;
    this.taken = n + 1;
  }
  // Pictures for a size: first some that will do, then finer ones. 'still' is enough for an
  // engine at rest, 'seen' for one that turns.
  *paint(angle) {
    const turning = this.rotors.filter(r => !r.free), loose = this.rotors.filter(r => r.free);
    yield* this.stands(0);
    const every = function* (render, round, from, step) {
      for (const r of turning) {
        for (let k = from; k < r.slices; k += step) render.slice(r, k, round), yield;
        if (!round) r.every = from ? step / 2 : step;
        if (r.every === 1 && render.model.duct) render.veil(r), yield;
      }
    };
    if (this.rotors.length) this.settle(angle()), yield 'still';
    yield* every(this, 0, 0, 8);
    yield 'seen';
    yield* this.stands(1), yield* every(this, 0, 4, 8), yield* every(this, 0, 2, 4), yield* this.stands(2), yield* every(this, 0, 1, 2);
    for (const r of loose) yield* this.poses(r);
    for (let n = 3; n < 16; ++n) {
      yield* this.stands(n);
      if (n === 5) yield* every(this, 1, 0, 1);
      if (n === 10) yield* every(this, 2, 0, 1);
    }
  }

  // A rotor with an axis of its own, like that of a helicopter: { free: true, tilt, yaw, to }
  // as in turn(), its blades built around z. There is no block for it, so all positions
  // between one blade and the next are painted, and near rest the one it is in.
  freeRoom(r) {
    const { gl } = this, { wide, high } = r.at = this.frameOf([r.reaches]), k = Math.min(1, 640 / Math.max(wide, high));
    r.size = [wide, high], r.small = [Math.ceil(k * wide), Math.ceil(k * high)], r.slices = 64, r.band = [0, 1, 0, 0], r.done = r.stills = 0;
    this.texture(r.name + ' block', ...r.small, gl.SRGB8_ALPHA8, { layers: r.slices }), this.texture(r.name + ' still', wide, high, gl.RGBA16F, { sharp: true });
  }
  // `blur`: over which angle it turns meanwhile; `even`: 1 if all of that counts the same.
  posed(r, theta, size, n, { blur, even = 0, ...how }) {
    const m = this.meshes[r.name], half = Math.min(2 * m.size, 2.4), box = [this.sunFor(n), r.to || [0, 0, 0], half, half + 1.5], turning = { pose: r.pose, theta, pitch: r.pitch, loose: 1 };
    this.shadows('shadeSpin', () => (this.draw('shade', r.name, { cam: parallel(...box, true), ...turning }, { copies: r.blades }), this.draw('shade', 'body', { cam: parallel(...box, true) })));
    const window = this.windowOf(r.at), cam = this.cam(window), all = { cam, jitter: [(2 * spread(n, 0) - 1) / size[0], (2 * spread(n, 1) - 1) / size[1]], shade: 'shadeSpin', sunView: parallel(...box), slack: 6 * half / 640, seed: (n * 17.31) % 97 };
    this.scene(size, () => (this.hidden(() => this.draw('body', 'body', { ...all, want: 2 })), this.draw('body', r.name, { ...all, ...turning }, { copies: r.blades })));
    this.average(n + 1, () => (this.onto(r.name + how.onto, how), this.gl.viewport(0, 0, ...size), this.use('smear', { from: 'flat', cam, window, pose: r.pose, size, blur, even, taps: blur ? clamp(Math.ceil(blur * 90), 5, 24) : 1 }), this.fill()));
  }
  *poses(r) {
    for (let round = 0; round < 3; ++round, r.done = round) for (let k = 0; k < r.slices; ++k) this.posed(r, (k + (round + 0.5) / 3) / r.slices * r.pitch, r.small, round, { onto: ' block', layer: k, blur: r.pitch / r.slices / 3, even: 1 }), yield;
  }
  // How many samples there are of the wheels where they stand now, and one more of them.
  settled(angle) { return !this.taken || this.aside ? 0 : Math.min(...this.rotors.map(r => r.free ? r.stillAt === angle ? r.stills : 0 : this.wholeAt === angle ? this.wholes : 0)); }
  rough(angle) { return this.taken && !this.aside && this.settled(angle) < 12; }
  settle(angle) {
    if (this.rotors.some(r => !r.free)) this.entire(angle);
    for (const r of this.rotors) if (r.free) { if (r.stillAt !== angle) r.stillAt = angle, r.stills = 0; this.posed(r, angle, r.size, r.stills++, { onto: ' still', blur: 0 }); }
  }
  // Which pictures, and how much of each, make up what the eye sees while it turns by `sweep`.
  loosely(r, angle, sweep, drawn) {
    const layers = r.slices, parts = new Float32Array(64), w = Math.max(sweep / r.pitch, 3 / layers), at = ((angle / r.pitch) % 1 + 1) % 1, turns = Math.ceil(w / 2) + 1;
    const sum = x => (x = clamp(x / w + 0.5), x - Math.sin(TAU * x) / TAU);
    if (w > 3) parts.fill(1 / layers, 0, layers);
    else for (let k = 0; k < layers; ++k) for (let m = -turns; m <= turns; ++m) parts[k] += sum((k + 1) / layers + m - at) - sum(k / layers + m - at);
    const { left, top, wide, high } = r.at, whole = this.corner;
    this.use('loose', { block: r.name + ' block', still: r.name + ' still', spot: [left - whole.left, whole.high - (top - whole.top) - high, wide, high], parts, drawn: r.done ? drawn : 1, first: 0, count: layers, layers });
  }

  // Paints the engine on this.canvas and says where that belongs: its upper left corner as
  // seen from the centre of the engine, and its size, in pixels; `unit` of them are
  // the circle of 1. `angle` of the rotors in radians; `sweep`, how far they turn while the eye
  // looks; `heat` of what glows; `weights` of the differences between blades that are left at
  // this speed; `flicker`: how much the sun's glints do, and when; `quick`, `slow`: what kind of
  // chip this is; `whole`: how much of the picture painted in one piece shows, if they stand;
  // `bare`: nothing that turns.
  compose(how) {
    if (!this.aside) return this.composed(how);
    this.swap();
    const place = this.composed(how);
    return this.swap(), place;
  }
  composed({ angle, sweep, heat, weights, flicker, quick, slow, bare, whole = 0 }) {
    const { gl, keep, corner: { wide, high } } = this, { canvas } = this;
    if (canvas.width !== wide || canvas.height !== high) canvas.width = wide, canvas.height = high;
    const blank = !bare && this.wholes && this.rotors.some(r => !r.free && !r.every), entire = bare || !this.wholes ? 0 : blank ? 1 : sweep || this.wholeAt !== angle ? 0 : whole;
    if (blank) angle = this.wholeAt, sweep = 0;  // nothing yet that could turn
    const angles = [0, 1].map(j => { const r = this.rotors[j]; return r ? this.angleOf(r, angle) : 0; });
    let drawn = 0;
    for (const r of this.rotors) if (r.free && !bare) {
      const steps = sweep / r.pitch * r.slices;
      drawn = clamp((7.5 - steps) / 3);
      if (this.aside && r.stillAt !== angle || slow && sweep && r.done) drawn = 0;
      else if (!sweep) this.rough(angle) && (r.stillAt !== angle || quick) && this.settle(angle), drawn = slow ? whole : 1;
      else if (drawn > 0 || !r.done && !slow) for (let i = 0, n = quick ? 2 : 1; i < n; ++i) r.stillAt = undefined, this.posed(r, angle, r.size, i, { onto: ' still', blur: sweep });
    }
    const over = (equation, from, to, draw) => (gl.enable(gl.BLEND), gl.blendEquation(equation), gl.blendFunc(from, to), draw(), this.fill(), gl.disable(gl.BLEND), gl.blendEquation(gl.FUNC_ADD));
    this.onto('stage'), this.use('stage', { angles, sweep: sweep * (1 + Math.min(1, (sweep / 6) ** 2)), heat }), this.fill();  // a single mark flickers longest
    const ready = bare || entire === 1 ? [] : this.rotors.filter(r => r.free || r.every).sort((a, b) => a.z - b.z);  // the furthest first
    const how = r => ({ block: r.name + ' block', veil: r.name + ' veil', veiled: this.model.duct && r.every === 1 ? 1 : 0, band: r.band, pitch: r.pitch, angle: angles[this.rotors.indexOf(r)], sweep, uneven: r.uneven || 0, wide: r.size[0], slices: r.slices, every: r.every, which: r === this.rotors[0] ? [1, 0] : [0, 1], weights, flicker });
    for (const r of ready) if (!r.free && !this.model.duct) over(gl.FUNC_REVERSE_SUBTRACT, gl.ONE, gl.ONE, () => this.use('dim', how(r)));
    if (ready.length > 1 && !this.model.duct) over(gl.MAX, gl.ONE, gl.ONE, () => this.use('least'));
    for (const r of ready) for (const shift of r.free ? [0] : this.places) over(gl.FUNC_ADD, gl.ONE, gl.ONE_MINUS_SRC_ALPHA, () => r.free ? this.loosely(r, angle, sweep, drawn) : this.use('spin', { ...how(r), shift }));
    if (entire) gl.enable(gl.BLEND), gl.blendColor(0, 0, 0, entire), gl.blendFunc(gl.CONSTANT_ALPHA, gl.ONE_MINUS_CONSTANT_ALPHA), this.use('stage', { body: 'whole', marks: 'wholeMarks', entire: true, angles, sweep: 0, heat }), this.fill(), gl.disable(gl.BLEND);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null), gl.viewport(0, 0, wide, high);
    this.use('show', { from: 'stage', exposure: Render.exposure * (this.model.exposure || 1) }), this.fill();
    return { x: -keep.centre[0], y: keep.centre[1] - high, wide, high, unit: this.unit };
  }
  // Everything needed to run is there, if not yet polished.
  get good() { return this.taken > 3 && this.rotors.every(r => r.free ? r.done : r.every === 1); }
  // Waits for the graphics chip, which else says yes to everything and does it later.
  finish() { const { gl } = this; gl.bindFramebuffer(gl.FRAMEBUFFER, null), gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(4)); }
  free() {
    const { gl } = this;
    this.relax(), this.forget(), this.drop(...Object.keys(this.textures).filter(name => name !== 'env' && name !== 'light'));  // the weather stays
    for (const m of Object.values(this.meshes)) gl.deleteVertexArray(m.vao), m.buffers.forEach(b => gl.deleteBuffer(b));
    this.meshes = {}, this.rotors = [], this.canvas.width = this.canvas.height = 1, this.unit = this.taken = this.wholes = 0;
  }
};
Render.exposure = 0.74;
}

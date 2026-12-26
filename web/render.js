// The engine as a solid thing in daylight, drawn by the graphics chip. Lengths are
// in fan radii; x points right, y up, z out of the intake towards you, and z = 0 is
// the front of the lip. Angles run clockwise from the top, as you see them.
//
// All blades are alike and the light stands still, so everything the fan can look
// like is contained in the turn from one blade to the next. That turn is painted
// once, in `layers` steps, and a running fan is a weighted sum of those pictures:
// exactly what an eye adds up while the blades pass. Near rest, where a step would
// show, the blades are drawn afresh for every frame.
let Render;
{
const TAU = 2 * Math.PI, rad = Math.PI / 180;

// What tells one fan from another. Lists run from hub to tip. `stagger` is the angle
// of a blade to the axis, `camber` its bend, both in degrees; `lean` moves a section
// round the hub, `sweep` along the axis.
const fans = {
  b757: {
    lip: { front: 1.05, throat: 0.965, deep: 0.3, bare: 0.12 },
    cowl: { radius: 1.38, length: 1.6 },
    face: -1.02, hub: 0.3, nose: 0.5,
    blade: {
      stagger: [13, 28, 42, 54, 61], chord: [0.26, 0.29, 0.32, 0.35, 0.355], camber: [46, 30, 18, 9, 4],
      thick: [0.1, 0.066, 0.046, 0.034, 0.028], lean: [0.0, -0.02, -0.02, 0.0, 0.045], sweep: [0, 0.012, 0.012, 0, -0.03],
    },
    vanes: 52, view: { away: 11, left: 4.5, below: 1 },
  },
};

const common = `#version 300 es
precision highp float; precision highp sampler2D; precision highp sampler2DArray; precision highp sampler2DShadow;
const float PI = 3.14159265, TAU = 6.2831853;
uniform sampler2D env, duct; uniform sampler2DShadow shade;
uniform vec3 sun, sunlight; uniform mat4 sunView;
uniform vec4 bore;  // radius of the mouth, radius of the duct, z of the fan's face, radius of the hub
uniform vec2 cone;  // z of the spinner's tip, its slope
vec3 turned(vec3 v, float a) { float c = cos(a), s = sin(a); return vec3(v.x * c + v.y * s, v.y * c - v.x * s, v.z); }
float hash(vec2 p) { vec3 q = fract(vec3(p.xyx) * .1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float noise(vec2 p) {
  vec2 i = floor(p), f = p - i; f *= f * (3. - 2. * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + 1.), f.x), f.y);
}
vec3 around(vec3 d, float rough) { return textureLod(env, vec2(atan(d.x, d.z) / TAU + .5, asin(clamp(d.y, -1., 1.)) / PI + .5), 5. * rough).rgb; }
// Light that comes from inside the intake: three strips, for its wall, the spinner and the fan.
vec4 strip(float k, vec2 q, float t, float lod) { return textureLod(duct, vec2(atan(q.x, q.y) / TAU, (16. * k + .5 + 15. * clamp(t, 0., 1.)) / 48.), lod); }
vec3 glow(float k, vec2 q, float t, float lod) { vec4 e = strip(k, q, t, lod); return (k < .5 ? .4 : k < 1.5 ? .07 : .2) * (e.rgb + sunlight * e.a); }
// What a mirror at p sees in direction d. Roughness blurs it, the more the further away it is.
vec3 look(vec3 p, vec3 d, float rough, bool spinner) {
  float rr = dot(p.xy, p.xy);
  if (rr > (p.z > -.3 ? bore.x * bore.x : 1.1)) return around(d, rough);
  float a = max(dot(d.xy, d.xy), 1e-4), b = dot(p.xy, d.xy), c = min(rr - bore.y * bore.y, 0.);
  float t = (sqrt(b * b - a * c) - b) / a, z = p.z + t * d.z, w = .012 + .7 * rough * t, lod = 2. * rough;
  vec3 seen = glow(0., p.xy + t * d.xy, z / bore.z, lod);
  if (d.z > 0.) seen = mix(seen, around(d, rough), smoothstep(-w, w, z));
  else {
    vec2 q = p.xy + d.xy * (bore.z - p.z) / d.z;
    seen = mix(seen, glow(2., q, (length(q) - bore.w) / (1. - bore.w), lod), smoothstep(-w, w, bore.z - z));
  }
  if (spinner) {
    float kk = cone.y * cone.y, h = cone.x - p.z, A = a - kk * d.z * d.z, B = b + kk * h * d.z, D = B * B - A * (rr - kk * h * h);
    if (D > 0.) {
      float s = (-B - sqrt(D)) / A, down = h - s * d.z;
      if (s > 0. && down > 0. && down < cone.x - bore.z) seen = mix(glow(1., p.xy + s * d.xy, down / (cone.x - bore.z), lod), seen, .3 * rough);
    }
  }
  return seen;
}
float pastLip(vec3 p) {  // sunlight that clears the lip
  if (p.z > 0. || dot(p.xy, p.xy) > bore.x * bore.x) return 1.;
  float e = .006 - .02 * p.z;
  return 1. - smoothstep(bore.x - e, bore.x + e, length(p.xy - sun.xy * p.z / sun.z) + .03);
}
float sunny(vec3 p, vec3 n) {
  vec3 q = (sunView * vec4(p + .012 * n, 1.)).xyz;
  float s = 0.;
  for (int i = 0; i < 4; ++i) s += texture(shade, vec3(q.xy + vec2(i & 1, i >> 1) * .0016 - .0008, q.z - .0045));
  return .25 * s * pastLip(p);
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
float softer(float rough, vec3 n) {  // where a surface bends within a pixel, that pixel sees a blur
  vec3 x = dFdx(n), y = dFdy(n);
  return sqrt(sqrt(min(rough * rough * rough * rough + min(.6 * (dot(x, x) + dot(y, y)), .3), 1.)));
}
vec4 store(vec3 c, float a) {
  c = min(c, ${range}) / ${range};
  return vec4(max(c + (hash(gl_FragCoord.xy + seed) - .5) * .0094 * pow(c, vec3(.583)), 0.), a);
}`;

const quad = `#version 300 es
void main() { gl_Position = vec4(vec2(gl_VertexID & 1, gl_VertexID >> 1) * 4. - 1., 0, 1); }`;

// ---------------------------------------------------------------------- daylight

const skyFrag = common + `out vec4 o;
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
    ground = mix(ground, vec3(.12, .14, .17), .85 * smoothstep(1.2, .2, abs(g.y + 4. - .3 * g.x) / 3.2));  // under the wing
    c = mix(ground, vec3(.56, .58, .58), smoothstep(12., 160., t));
  }
  float roof = .03 + .07 * step(.5, noise(vec2(u * 3.1 + 2., 1))) * (.4 + noise(vec2(floor(u * 9.), 3))) + .02 * noise(vec2(u * 40., 5));
  c = mix(c, vec3(.075, .09, .10) + .16 * noise(vec2(u * 30., e * 90.)), smoothstep(roof + .004, roof - .004, e) * smoothstep(-.03, -.018, e));  // hangars and trees
  if (d.y > .02) { float t = 2.2 / d.y; c = mix(c, vec3(.33, .335, .34), smoothstep(-1.6, -2.2, d.z * t) * smoothstep(-11., -10., d.z * t + .3 * abs(d.x * t + 7.))); }  // the wing
  if (d.x < 0.) { float t = -6.5 / d.x, h = d.y * t; c = mix(c, vec3(.46, .49, .53) * (.75 + .1 * h), smoothstep(-1.7, -1.4, h) * smoothstep(3., 2.6, h) * smoothstep(5., 3.5, d.z * t)); }  // the fuselage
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
  o = vec4(sum / 160., max(dot(n, sun), 0.) * pastLip(p));
}`;

// ------------------------------------------------------------------- solid bodies

// Bodies of revolution. The number of the stuff they are made of travels along.
const latheVert = common + `layout(location = 0) in vec3 at; layout(location = 1) in vec4 along;
uniform mat4 cam; uniform vec2 jitter; centroid out vec3 p, n; centroid out vec2 w; flat out int stuff;
void main() {
  float a = along.w, s = sin(a), c = cos(a);
  p = vec3(at.x * s, at.x * c, at.y), n = vec3(along.x * s, along.x * c, along.y), w = vec2(at.z, a), stuff = int(along.z);
  gl_Position = cam * vec4(p, 1), gl_Position.xy += jitter * gl_Position.w;
}`;
const latheFrag = common + harmonics + output + `centroid in vec3 p, n; centroid in vec2 w; flat in int stuff;
uniform vec3 eye; uniform sampler2D light; uniform float vanes, seam; uniform int want; out vec4 o;
vec3 outside(vec3 n) {
  vec3 e = vec3(0);
  for (int i = 0; i < 9; ++i) e += texelFetch(light, ivec2(i, 0), 0).rgb * basis(i, n) * (i == 0 ? 1. : i < 4 ? .6667 : .25);
  return max(e, 0.);
}
float joint(float x, float width) { float f = max(fwidth(x), 1e-5); return (1. - smoothstep(width - f, width + f, abs(x))) * min(1., width / f * 1.5); }
float rivets(float z, float many) {
  vec2 q = vec2((fract(w.y * many / TAU) - .5) * TAU / many * length(p.xy), (p.z - z) * 1.3);
  float d = length(q), f = max(fwidth(q.x) + fwidth(q.y), 1e-5);
  return smoothstep(.0045 + f, .0045 - f, d) * min(1., .008 / f);
}
void main() {
  vec3 v = normalize(eye - p), m = normalize(n), base = vec3(0), f0 = vec3(.04), light, c;
  float rough = .3, open = 1., r = length(p.xy), a = w.y;
  if (stuff == 0) {  // the lip: bare aluminium, polished by hand
    float wave = noise(vec2(a * 9., w.x * 5.)) - .5;
    m = normalize(m + .010 * wave * vec3(sin(a), cos(a), 1.));
    f0 = vec3(.89, .895, .90) * (1. - .4 * rivets(-seam + .03, 90.)), rough = .06 + .04 * noise(vec2(a * 60., w.x * 3.));
  } else if (stuff == 1) base = vec3(.40, .41, .42) * (1. - .8 * joint(w.x, .016)) * (1. - .35 * rivets(-seam - .035, 150.)) * (1. - .5 * max(joint((a - 2.75) * r, .0025), joint((a - 3.6) * r, .0025))), rough = .12;
  else if (stuff == 2) {  // perforated sheet over honeycomb, which swallows noise; the holes are too fine to see
    float across = (mod(a - .55, TAU / 3.) - .1) * r, splice = smoothstep(.022, .018, abs(across));
    float seams = joint(w.x - .3, .003) + joint(w.x - .92, .004) + joint(abs(across) - .02, .002);
    base = vec3(.285, .29, .285) * (.97 + .06 * noise(vec2(a * 14., w.x * 5.))) * (1. + .12 * splice) * (1. - .5 * min(seams, 1.)), rough = .42 - .12 * splice;
  } else if (stuff == 3) base = vec3(.075, .079, .084) * (1. - .5 * joint(w.x - .9, .006)), rough = .26;
  else if (stuff == 4) base = vec3(.018), rough = .5;
  else if (stuff == 5) base = vec3(.13, .135, .14), rough = .35;
  else if (stuff == 6) base = vec3(.26, .25, .235), rough = .5;
  if (stuff > 1) rough = softer(rough, n);
  float nv = max(dot(m, v), .001);
  vec3 d = reflect(-v, m);
  float s = max(dot(m, sun), 0.);
  if (stuff < 2) light = outside(m), s *= pastLip(p);
  else if (stuff == 2) light = strip(0., p.xy, p.z / bore.z, 0.).rgb, s *= sunny(p, m);
  else if (stuff < 5) light = strip(1., p.xy, r / bore.w, 0.).rgb, s *= sunny(p, m);
  else { open = clamp(1. + (p.z - bore.z) * (stuff == 6 ? 1.6 : 4.), .04, 1.), open *= open, light = strip(stuff == 6 ? 0. : 1., p.xy, 1., 0.).rgb * open, s *= stuff == 6 ? sunny(p, m) : 0.; }
  c = base * (light + sunlight * s) + look(p, d, rough, false) * open * mirror(f0, rough, nv) + (s > 0. ? glint(m, v, f0, max(rough, .12)) * min(s * 20., 1.) : vec3(0));
  float heat = 0.;
  if (stuff == 7) {  // far behind the fan: vanes that stand still, and the way into the core
    float f = fract(a * vanes / TAU + .9 * r), lit = smoothstep(.0, .12, f) * smoothstep(.62, .3, f), core = smoothstep(.60, .57, r);
    c = vec3(.080, .084, .090) * (.25 + 1.5 * lit) * (1. - .55 * core) * mix(1.6, .8, r);
    c += vec3(.07) * joint(r - .585, .012);
    heat = core * (.8 + .2 * lit) * smoothstep(.62, .36, r);
  }
  o = want == 1 ? store(c, heat) : want == 2 ? (stuff == 3 || stuff == 4 ? store(vec3((p.xy / bore.w * .5 + .5) * ${range}, dot(light + sunlight * s, vec3(.3333))), 1.) : vec4(0)) : store(c, 1.);
}`;

// Blades. What light reaches each point of one past its neighbours and down the intake
// is worked out once, as weights for the nine numbers of the surroundings.
const bladeIn = common + `layout(location = 0) in vec3 at; layout(location = 1) in vec3 up; layout(location = 2) in vec4 more;
uniform float theta, pitch, first;`;
const shadeVert = bladeIn + `uniform mat4 cam;
void main() { gl_Position = cam * vec4(turned(at, theta + (float(gl_InstanceID) + first) * pitch), 1); }`;
const nothing = `#version 300 es
void main() {}`;
const reachVert = bladeIn + harmonics + `uniform vec3 from; uniform float share; uniform vec2 grid; out vec3 a, b, c; out vec3 d;
void main() {
  float cosine = max(dot(up, from), 0.) * share, t = -at.z / from.z;
  vec3 q = (sunView * vec4(at + .006 * up, 1)).xyz;
  float seen = cosine * texture(shade, vec3(q.xy, q.z - .004)), open = 1. - smoothstep(-.03, .03, length(at.xy + t * from.xy) - bore.x + .02);
  float s = seen * open;
  a = s * vec3(basis(0, from), basis(1, from), basis(2, from)), b = s * vec3(basis(3, from), basis(4, from), basis(5, from));
  c = s * vec3(basis(6, from), basis(7, from), basis(8, from)), d = vec3(seen * (1. - open), cosine, seen);
  gl_Position = vec4((vec2(gl_VertexID % int(grid.x), gl_VertexID / int(grid.x)) + .5) / grid * 2. - 1., 0, 1), gl_PointSize = 1.;
}`;
const reachFrag = `#version 300 es
precision highp float; in vec3 a, b, c, d; layout(location = 0) out vec4 x; layout(location = 1) out vec4 y; layout(location = 2) out vec4 z;
void main() { x = vec4(a, d.x), y = vec4(b, d.y), z = vec4(c, d.z); }`;

const smoothFrag = common + `uniform sampler2D from; out vec4 o;
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy), end = textureSize(from, 0) - 1; o = vec4(0);
  for (int j = -2; j <= 2; ++j) for (int i = -1; i <= 1; ++i) o += float((5 - j * j) * (2 - i * i)) / 60. * texelFetch(from, clamp(at + ivec2(i, j), ivec2(0), end), 0);
}`;
const bladeVert = bladeIn + `uniform mat4 cam; uniform vec2 jitter, grid; uniform sampler2D light, reachA, reachB, reachC;
centroid out vec3 p, n, soft; centroid out vec4 q;
vec3 L(int i) { return texelFetch(light, ivec2(i, 0), 0).rgb; }
void main() {
  float a = theta + (float(gl_InstanceID) + first) * pitch, c = cos(a), s = sin(a), c2 = cos(2. * a), s2 = sin(2. * a);
  p = turned(at, a), n = turned(up, a), q = more;
  ivec2 g = ivec2(gl_VertexID % int(grid.x), gl_VertexID / int(grid.x));
  vec4 A = texelFetch(reachA, g, 0), B = texelFetch(reachB, g, 0), C = texelFetch(reachC, g, 0);
  soft = L(0) * A.x + L(1) * A.y + L(4) * B.y + (L(2) * c - L(3) * s) * A.z + (L(2) * s + L(3) * c) * B.x
    + (L(5) * c - L(6) * s) * B.z + (L(5) * s + L(6) * c) * C.x + (L(7) * c2 + L(8) * s2) * C.y + (L(8) * c2 - L(7) * s2) * C.z;
  soft = (max(soft, 0.) + 2.2 * A.w * glow(0., p.xy, .6, 1.) + .02) / (1. - .62 * clamp(1. - C.w, 0., 1.));
  gl_Position = cam * vec4(p, 1), gl_Position.xy += jitter * gl_Position.w;
}`;
const bladeFrag = common + output + `centroid in vec3 p, n, soft; centroid in vec4 q;
uniform vec3 eye; uniform float pitch, handed; uniform int want; out vec4 o;
void main() {
  if (want == 2) { o = vec4(0); return; }
  vec3 v = normalize(eye - p), m = normalize(n);
  float r = length(p.xy), edge = abs(q.y), nose = smoothstep(.34, .22, edge);
  float brushed = noise(vec2(q.x * 190., q.y * 5.)) - .5, worn = noise(vec2(q.x * 9., q.y * 4.)) - .5;
  vec3 back = vec3(p.y, -p.x, 0) / r * -handed;  // against the turn, where the neighbour's front edge hangs over this blade
  m = normalize(m + .035 * brushed * vec3(p.xy / r, 0) );
  float nv = max(dot(m, v), .001), rough = softer(mix(.36 + .02 * worn, .22, nose), n);
  vec3 f0 = mix(vec3(.50, .50, .495), vec3(.70, .695, .68), nose) * (1. + .03 * worn), d = reflect(-v, m);
  float side = dot(d, back), t = max(r * (pitch - q.z), .0) / max(side, .03), w = .015 + .55 * rough * t;
  float free = side < .03 ? 1. : smoothstep(-w, w, d.z * t - q.w);
  free = min(free, smoothstep(-.5, .05, d.z + .2));
  float near = 1. - .45 * exp(-(r - bore.w) * 22.) ;
  vec3 seen = mix(soft * .55, look(p, d, rough, false), free), s = vec3(sunny(p, m));
  vec3 c = mirror(f0, rough, nv) * seen * .72 + f0 * soft * .42;
  c += s * (.75 * glint(m, v, f0, rough) + .45 * f0 * sunlight * max(dot(m, sun), 0.));
  c *= near * 1.5;
  o = store(c, want == 1 ? .11 * smoothstep(.62, .3, r) * smoothstep(.2, .8, edge) : 1.);  // the glow of the core licks the backs of the blades
}`;

// ------------------------------------------------------------------ putting it together

const copyFrag = common + output + `uniform sampler2D from; uniform float gain, dither; out vec4 o;
void main() { vec4 c = texelFetch(from, ivec2(gl_FragCoord.xy), 0); o = dither > .5 ? store(c.rgb, c.a) : vec4(c.rgb * gain, c.a); }`;

// Light too bright for a lens spreads a little.
const evenFrag = common + `uniform sampler2DArray turns; uniform int layers, every; out vec4 o;
void main() {
  o = vec4(0);
  for (int k = 0; k < layers; k += every) o += texelFetch(turns, ivec3(gl_FragCoord.xy, k), 0);
  o *= ${range} * vec4(1, 1, 1, ${1 / 3}) * float(every) / float(layers);
}`;
const flareFrag = common + `uniform sampler2D from; uniform vec2 along; uniform float least; out vec4 o;
void main() {
  vec3 sum = vec3(0); vec2 at = gl_FragCoord.xy * 4.;
  if (least > 0.) for (int i = 0; i < 16; ++i) sum += max(texelFetch(from, ivec2(at) + ivec2(i & 3, i >> 2), 0).rgb - least, 0.) / 16.;
  else for (int i = -8; i <= 8; ++i) sum += texture(from, (gl_FragCoord.xy + float(i) * along) / vec2(textureSize(from, 0))).rgb * exp(-float(i * i) / 18.) / 7.5;
  o = vec4(sum, 1);
}`;

const showFrag = `#version 300 es
precision highp float; precision highp sampler2D; precision highp sampler2DArray;
const float TAU = 6.2831853;
uniform sampler2D body, still, even, tip, flare; uniform sampler2DArray turns;
uniform vec4 fanAt, noseAt; uniform vec3 disc; uniform vec2 size;
uniform float parts[64], evenly, handed, spin, smear, drawn, angle, sweep, heat, exposure, wobble[3]; uniform int first, count, layers, taps; out vec4 o;
float hann(float x) { x = clamp(x, 0., 1.); return x - sin(TAU * x) / TAU; }
// How much of the white mark passes a point while the eye looks.
float passed(float from, float to) {
  if (sweep < 1e-4) return 0.;
  float s = 0.;
  for (int k = -6; k <= 6; ++k) s += hann((to + TAU * float(k)) / sweep + .5) - hann((from + TAU * float(k)) / sweep + .5);
  return mix(s, (to - from) / TAU, smoothstep(3.5, 5.5, sweep / TAU));
}
float spiral(float r) { return TAU * clamp((r - .13) * 1.3, 0., 1.05); }  // of the hub's radius
void main() {
  vec2 at = (gl_FragCoord.xy / size * 2. - 1.);
  vec4 c = texture(body, gl_FragCoord.xy / size);
  vec2 uv = (at - fanAt.xy) / fanAt.z * .5 + .5;
  float in_ = smoothstep(disc.z, disc.z - .012, length(at - disc.xy));
  if (in_ > 0.) {
    vec4 f = vec4(0);
    if (drawn < 1.) {
      for (int i = 0; i < taps; ++i) {  // an even disc, smeared as long as pictures are missing
        float b = spin + (float(i) + .5 - .5 * float(taps)) / float(taps) * smear, s = sin(b), k = cos(b);
        vec2 q = at - disc.xy;
        q = (disc.xy + vec2(q.x * k - q.y * s, q.y * k + q.x * s) - fanAt.xy) / fanAt.z * .5 + .5;
        f += (count < 0 ? texture(still, q) : texture(even, q)) * evenly / float(taps);
      }
      for (int i = 0; i < count; ++i) { int k = (first + i) % layers; if (parts[k] > 0.) f += (1. - evenly) * parts[k] * ${range} * vec4(1, 1, 1, ${1 / 3}) * texture(turns, vec3(uv, float(k))); }
    }
    if (drawn > 0.) f = mix(f, texture(still, uv), drawn);
    float a = atan(at.x - disc.x, at.y - disc.y) - angle;
    f.rgb *= 1. + wobble[0] * sin(a + .4) + wobble[1] * sin(2. * a + 2.) + wobble[2] * sin(3. * a + 5.);
    f.rgb += vec3(1., .33, .07) * heat * f.a;
    vec2 nv = (at - noseAt.xy) / noseAt.z * .5 + .5;
    if (all(lessThan(abs(nv - .5), vec2(.5)))) {
      vec4 n = texture(tip, nv);
      if (n.w > .01) {  // the spiral: thin at the tip, broad towards the hub
        n.xyz /= n.w, n.xy = n.xy * 2. / ${range} - 1.;
        float r = length(n.xy), px = fwidth(r) + 1e-4, half_ = mix(.035, .085, r), b = handed * (atan(n.x, n.y) - angle);
        float from = spiral(r - half_) - b, to = spiral(r + half_) - b, k = floor((.5 * (from + to) + TAU / 2.) / TAU) * TAU, soft = 1.2 * px * length(vec2(1. / max(r, .1), 1.3 * TAU));
        from -= k, to -= k;
        float white = sweep > soft ? passed(from, to) : smoothstep(-.5 * soft, .5 * soft, to) * smoothstep(.5 * soft, -.5 * soft, from);
        white *= smoothstep(.17 - px, .17 + px, r) * smoothstep(.92 + px, .92 - px, r);
        f.rgb += white * n.w * n.z * .66;
      }
    }
    c = vec4(mix(c.rgb, f.rgb, in_ * c.a), c.a);
  }
  c.rgb += .35 * c.a * texture(flare, gl_FragCoord.xy / size).rgb;
  vec3 x = c.rgb / max(c.a, 1e-3) * exposure;
  x = (x * (2.51 * x + .03)) / (x * (2.43 * x + .59) + .14);
  x = mix(12.92 * x, 1.055 * pow(clamp(x, 1e-5, 1.), vec3(1. / 2.4)) - .055, step(.0031308, x));
  o = vec4(x * c.a, c.a);
}`;

// ----------------------------------------------------------------------- the shapes

const spline = (list, s) => {  // a smooth curve through the values of a list
  const x = Math.min(Math.max(s, 0), 1) * (list.length - 1), i = Math.min(Math.floor(x), list.length - 2), t = x - i;
  const [a, b, c, d] = [-1, 0, 1, 2].map(k => list[i + k] ?? (k < 0 ? 2 * list[0] - list[1] : 2 * list[list.length - 1] - list[list.length - 2]));
  return b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
};
const across = 14, spans = 26;  // points from the front edge of a blade to the back, and from hub to tip
function bladeMesh(f, handed) {
  const b = f.blade, foot = f.hub - 0.03;
  // t runs from the back edge along the hollow side to the front edge at 0, and back along the bulging side.
  const point = (s, t) => {
    const u = t * t, side = Math.sign(t), r = foot + (1 - foot) * s;
    const chord = spline(b.chord, s), beta = spline(b.stagger, s) * rad, bend = spline(b.camber, s) * rad;
    const thick = 5 * spline(b.thick, s) * (0.2969 * Math.sqrt(u) - 0.126 * u - 0.3516 * u * u + 0.2843 * u ** 3 - 0.1036 * u ** 4);
    const y = chord * (bend / 2 * u * (1 - u) + side * thick), x = chord * (0.46 - u);
    const along = x * Math.sin(beta) - y * Math.cos(beta);
    const a = spline(b.lean, s) + along / r;
    return { a, z: f.face - 0.12 + spline(b.sweep, s) + x * Math.cos(beta) + y * Math.sin(beta), r };
  };
  const solid = ({ a, z, r }) => [handed * r * Math.sin(a), r * Math.cos(a), z];
  const data = [], index = [], wide = 2 * across + 1;
  for (let j = 0; j <= spans; ++j) for (let i = 0; i < wide; ++i) {
    const s = j / spans, t = (i - across) / across, e = 1e-3, here = point(s, t), front = point(s, 0);
    const [p, sa, sb, ta, tb] = [here, point(s - e, t), point(s + e, t), point(s, t - e), point(s, t + e)].map(solid);
    const S = sb.map((v, k) => v - sa[k]), T = tb.map((v, k) => v - ta[k]);
    let n = [T[1] * S[2] - T[2] * S[1], T[2] * S[0] - T[0] * S[2], T[0] * S[1] - T[1] * S[0]];
    const long = handed / Math.hypot(...n);
    data.push(...p, ...n.map(v => v * long), s, t, front.a - here.a, front.z - here.z);
    if (j < spans && i + 1 < wide) { const k = j * wide + i, [a, b] = handed > 0 ? [k + 1, k + wide] : [k + wide, k + 1]; index.push(k, b, a, a, b, k + wide + 1); }
  }
  return { data, index, wide, high: spans + 1 };
}
function latheMesh(f) {
  const { lip, cowl } = f, strips = [];
  // Each strip: what it is made of, and points { r, z, w } with w a length along it for the pattern.
  const strip = (stuff, count, at) => strips.push([stuff, Array.from({ length: count + 1 }, (_, i) => at(i / count))]);
  const outer = x => lip.front + (cowl.radius - lip.front) * (1 - (1 - x) ** 2.2) ** 0.52;
  const cut = lip.bare / cowl.length;
  strip(0, 16, t => ({ r: outer(cut * t * t), z: -lip.bare * t * t, w: t }));
  strip(1, 16, t => { const x = cut + (1 - cut) * t ** 1.6; return { r: outer(x), z: -cowl.length * x, w: 4 * t ** 1.6 }; });
  strip(0, 18, t => { const a = t * TAU / 4 * 0.8, z = lip.deep * (Math.cos(a) - 1); return { r: lip.throat + (lip.front - lip.throat) * (1 - Math.sin(a)), z, w: -t }; });
  const from = lip.deep * (Math.cos(TAU / 5) - 1), start = lip.throat + (lip.front - lip.throat) * (1 - Math.sin(TAU / 5));
  strip(2, 12, t => {
    const z = from + (f.face - 0.03 - from) * t, x = Math.min(1, Math.max(0, (z + lip.deep) / (f.face + lip.deep)));
    const inlet = z > -lip.deep ? lip.throat + (lip.front - lip.throat) * (1 - Math.sqrt(1 - ((z + lip.deep) / lip.deep) ** 2)) : lip.throat;
    return { r: inlet + (1.004 - lip.throat) * x * x * (3 - 2 * x), z, w: z / f.face };
  });
  strip(6, 1, t => ({ r: 1.005, z: f.face - 0.03 - 0.35 * t, w: t }));
  const top = f.face + f.nose, round = 0.05;  // the spinner's tip is blunt
  const nose = s => { const r = f.hub * s, h = f.nose * s; return { r, z: top - Math.sqrt(h * h + round * round) + round - round * s, w: s }; };
  strip(4, 5, t => nose(0.16 * t)), strip(3, 12, t => nose(0.16 + 0.84 * t));
  strip(5, 5, t => ({ r: f.hub - 0.001 + 0.07 * t * t, z: f.face - 0.43 * t, w: t }));
  strip(7, 1, t => ({ r: f.hub + (1.01 - f.hub) * t, z: f.face - 0.75, w: t }));
  const data = [], index = [], turn = 128;
  let inside = 0;
  for (const [k, [stuff, line]] of strips.entries()) {
    if (k === 2) inside = index.length;
    for (let i = 0; i < line.length; ++i) {
      const a = line[Math.max(0, i - 1)], b = line[Math.min(line.length - 1, i + 1)], p = line[i];
      let nr = a.z - b.z, nz = b.r - a.r;
      if ([0, 2].includes(stuff) && p.w < 0 || stuff === 2 || stuff === 6) nr = -nr, nz = -nz;
      if (stuff === 7 || p.r === 0) nr = 0, nz = 1;
      if (stuff === 0 && i === 0) nr = 0, nz = 1;
      const long = Math.hypot(nr, nz);
      for (let k = 0; k <= turn; ++k) data.push(p.r, p.z, p.w, nr / long, nz / long, stuff, k / turn * TAU);
      if (i + 1 < line.length) for (let k = 0; k < turn; ++k) { const at = data.length / 7 - turn - 1 + k; index.push(at, at + 1, at + turn + 1, at + 1, at + turn + 2, at + turn + 1); }
    }
  }
  return { data, index, inside };
}

const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const norm = a => { const l = Math.hypot(...a); return a.map(x => x / l); };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
// Parallel light from direction d, on a square of half width `half` around c, depth from 0 to 1.
function parallel(d, c, half, clip) {
  const x = norm(cross([0.01, 1, 0.02], d)), y = cross(d, x), k = clip ? 1 / half : 0.5 / half, o = clip ? 0 : 0.5, m = clip ? 1 : 0.5;
  const row = (v, s, o) => [...v.map(e => e * s), o - s * dot(v, c)];
  const [a, b, e] = [row(x, k, o), row(y, k, o), row(d, -m / 1.6, clip ? 0 : 0.5)];
  return [0, 1, 2, 3].flatMap(i => [a[i], b[i], e[i], i === 3 ? 1 : 0]);
}
const sunAt = norm([-0.5, 0.62, 0.66]);

Render = class {
  static knows(aircraft) { return aircraft.id in fans; }

  constructor() {
    this.canvas = document.createElement('canvas');
    const gl = this.gl = this.canvas.getContext('webgl2', { alpha: true, premultipliedAlpha: true, antialias: false, depth: false, powerPreference: 'high-performance' });
    if (!gl || !gl.getExtension('EXT_color_buffer_float') && !gl.getExtension('EXT_color_buffer_half_float')) throw new Error('no WebGL2');
    this.parallel = gl.getExtension('KHR_parallel_shader_compile');
    this.vao = gl.createVertexArray();
    const sources = {
      sky: [quad, skyFrag], blur: [quad, blurFrag], sum: [quad, sumFrag], duct: [quad, ductFrag], copy: [quad, copyFrag], show: [quad, showFrag],
      lathe: [latheVert, latheFrag], shade: [shadeVert, nothing], reach: [reachVert, reachFrag], blade: [bladeVert, bladeFrag], smooth: [quad, smoothFrag], flare: [quad, flareFrag], even: [quad, evenFrag],
    };
    this.programs = {};
    for (const [name, [vert, frag]] of Object.entries(sources)) {
      const program = gl.createProgram();
      for (const [type, source] of [[gl.VERTEX_SHADER, vert], [gl.FRAGMENT_SHADER, frag]]) {
        const s = gl.createShader(type);
        gl.shaderSource(s, source), gl.compileShader(s), gl.attachShader(program, s), gl.deleteShader(s);
      }
      gl.linkProgram(program);
      this.programs[name] = { program };
    }
    this.textures = {}, this.meshes = {}, this.frame = gl.createFramebuffer(), this.keep = {};
    this.size = 0, this.samples = Math.min(4, gl.getParameter(gl.MAX_SAMPLES));
  }

  // -------------------------------------------------------- small change of WebGL

  texture(name, width, height, format, { layers = 0, levels = 1, repeat = false, sharp = false } = {}) {
    const { gl } = this, kind = layers ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D;
    if (this.textures[name]) gl.deleteTexture(this.textures[name].id);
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
      else if (type === gl.INT) gl.uniform1i(at, v);
      else if (type === gl.FLOAT_VEC2) gl.uniform2fv(at, v);
      else if (type === gl.FLOAT_VEC3) gl.uniform3fv(at, v);
      else if (type === gl.FLOAT_VEC4) gl.uniform4fv(at, v);
      else if (type === gl.FLOAT_MAT4) gl.uniformMatrix4fv(at, false, v);
      else {
        const t = this.textures[v || n];
        gl.activeTexture(gl.TEXTURE0 + unit), gl.bindTexture(type === gl.SAMPLER_2D_ARRAY ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D, t ? t.id : null), gl.uniform1i(at, unit++);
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
  mesh(name, { data, index, inside = 0 }, sizes) {
    const { gl } = this, vao = gl.createVertexArray(), buffers = [gl.createBuffer(), gl.createBuffer()], stride = sizes.reduce((a, b) => a + b);
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, buffers[0]), gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(data), gl.STATIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, buffers[1]), gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array(index), gl.STATIC_DRAW);
    sizes.reduce((from, n, i) => (gl.enableVertexAttribArray(i), gl.vertexAttribPointer(i, n, gl.FLOAT, false, 4 * stride, 4 * from), from + n), 0);
    this.meshes[name] = { vao, buffers, count: index.length, points: data.length / stride, inside };
  }
  draw(name, copies, inside) {
    const { gl } = this, m = this.meshes[name], from = inside ? m.inside : 0;
    gl.bindVertexArray(m.vao), gl.drawElementsInstanced(gl.TRIANGLES, m.count - from, gl.UNSIGNED_SHORT, 2 * from, copies);
  }
  fill() { this.gl.bindVertexArray(this.vao), this.gl.drawArrays(this.gl.TRIANGLES, 0, 3); }
  // The new picture as the nth of an average.
  average(n, draw) {
    const { gl } = this;
    if (n > 1) gl.enable(gl.BLEND), gl.blendColor(0, 0, 0, 1 / n), gl.blendFunc(gl.CONSTANT_ALPHA, gl.ONE_MINUS_CONSTANT_ALPHA);
    draw(), gl.disable(gl.BLEND);
  }

  // ------------------------------------------------------------------- the engine

  // All work before the first picture, in pieces of a few milliseconds.
  *prepare(aircraft) {
    const { gl, keep } = this, f = this.fan = fans[aircraft.id];
    const half = gl.RGBA16F, handed = aircraft.clockwise ? 1 : -1;
    for (const p of Object.values(this.programs)) while (this.parallel && !gl.getProgramParameter(p.program, this.parallel.COMPLETION_STATUS_KHR)) yield 'wait';
    this.blades = aircraft.blades, this.pitch = TAU / aircraft.blades;
    Object.assign(keep, {
      sun: sunAt, sunlight: [1.62, 1.50, 1.32], bore: [f.lip.throat + 0.012, 0.985, f.face, f.hub], cone: [f.face + f.nose, f.hub / f.nose],
      pitch: this.pitch, handed, vanes: f.vanes, seam: f.lip.bare, first: 0, theta: 0, jitter: [0, 0], seed: 0,
      sunView: parallel(sunAt, [0, 0, f.face], 1.1),
    });
    gl.disable(gl.BLEND);
    this.texture('raw', 512, 256, half, { levels: 6, repeat: true });
    this.onto('raw'), this.use('sky'), this.fill();
    gl.bindTexture(gl.TEXTURE_2D, this.textures.raw.id), gl.generateMipmap(gl.TEXTURE_2D);
    yield;
    this.texture('env', 512, 256, half, { levels: 6, repeat: true });
    for (let i = 0; i < 6; ++i) this.onto('env', { level: i }), this.use('blur', { env: 'raw', rough: i / 5, rays: i ? 64 : 1, size: [512 >> i, 256 >> i] }), this.fill(), yield;
    this.texture('light', 9, 1, half, { sharp: true });
    this.onto('light'), this.use('sum', { env: 'raw' }), this.fill();
    this.drop('raw');
    yield;
    // Light goes back and forth between the walls of the intake.
    for (const name of ['ductA', 'ductB']) this.texture(name, 64, 48, half, { repeat: true });
    for (let i = 0; i < 4; ++i) this.onto(i % 2 ? 'ductB' : 'ductA'), this.use('duct', { duct: i % 2 ? 'ductA' : 'ductB' }), this.fill(), yield;
    this.textures.duct = this.textures.ductB, this.drop('ductA'), delete this.textures.ductB;

    this.mesh('lathe', latheMesh(f), [3, 4]);
    const blade = bladeMesh(f, handed), grid = keep.grid = [blade.wide, blade.high];
    this.mesh('blade', blade, [3, 3, 4]);
    yield;
    this.shadow('near', 256);
    for (const name of ['reachA', 'reachB', 'reachC']) this.texture(name, ...grid, half, { sharp: true }), this.onto(name), gl.clearColor(0, 0, 0, 0), gl.clear(gl.COLOR_BUFFER_BIT);
    const rays = 144, low = 0.1;
    for (let i = 0; i < rays; ++i) {
      const z = low + (1 - low) * (i + 0.5) / rays, a = i * 2.399963, side = Math.sqrt(1 - z * z), from = [side * Math.cos(a), side * Math.sin(a), z];
      const middle = [0.1 * handed, 0.64, f.face - 0.1];
      this.onto([], { depth: 'near' }), gl.clear(gl.DEPTH_BUFFER_BIT), gl.enable(gl.DEPTH_TEST), gl.enable(gl.POLYGON_OFFSET_FILL), gl.polygonOffset(2, 2);
      this.use('shade', { cam: parallel(from, middle, 0.62, true), first: -3 }), this.draw('blade', 7);
      gl.disable(gl.DEPTH_TEST), gl.disable(gl.POLYGON_OFFSET_FILL);
      this.onto(['reachA', 'reachB', 'reachC']), gl.enable(gl.BLEND), gl.blendFunc(gl.ONE, gl.ONE);
      this.use('reach', { shade: 'near', sunView: parallel(from, middle, 0.62), from, share: 2 * (1 - low) / rays });
      gl.bindVertexArray(this.meshes.blade.vao), gl.drawArrays(gl.POINTS, 0, this.meshes.blade.points), gl.disable(gl.BLEND);
      if (i % 8 === 7) yield;
    }
    for (const name of ['reachA', 'reachB', 'reachC']) {  // so many rays are still not enough to be without grain
      const rough = this.textures.rough = this.textures[name];
      delete this.textures[name], this.texture(name, ...grid, half, { sharp: true });
      this.onto(name), this.use('smooth', { from: 'rough' }), this.fill(), gl.deleteTexture(rough.id), delete this.textures.rough;
    }
    this.drop('near');
    this.shadow('shade', 1024);
    this.stand(f);
  }
  shadow(name, size) {
    const { gl } = this;
    this.texture(name, size, size, gl.DEPTH_COMPONENT24);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE), gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_FUNC, gl.LEQUAL);
  }
  // Where the viewer stands, and where things then are in the picture: the cowling fills a circle of 1.
  stand(f) {
    const { away, left, below } = f.view, a = left * rad, b = below * rad, to = [0, 0, -0.4];
    const eye = this.keep.eye = [to[0] - away * Math.sin(a) * Math.cos(b), to[1] - away * Math.sin(b), to[2] + away * Math.cos(a) * Math.cos(b)];
    const ahead = norm(to.map((v, i) => v - eye[i])), right = norm(cross(ahead, [0, 1, 0])), up = cross(right, ahead);
    this.see = p => { const q = p.map((v, i) => v - eye[i]), w = dot(q, ahead); return [dot(q, right) / w, dot(q, up) / w]; };
    const round = rings => {  // the circle around some circles
      const seen = rings.flatMap(([r, z]) => Array.from({ length: 60 }, (_, i) => this.see([r * Math.cos(i * TAU / 60), r * Math.sin(i * TAU / 60), z])));
      const [x, y] = [0, 1].map(k => [Math.min(...seen.map(s => s[k])), Math.max(...seen.map(s => s[k]))]);
      return [(x[0] + x[1]) / 2, (y[0] + y[1]) / 2, Math.max(x[1] - x[0], y[1] - y[0]) / 2];
    };
    const cowl = [];
    for (let i = 0; i <= 20; ++i) cowl.push([f.lip.front + (f.cowl.radius - f.lip.front) * (1 - (1 - i / 20) ** 2.2) ** 0.52, -f.cowl.length * i / 20]);
    const [cx, cy, size] = round(cowl), view = ([x, y, r]) => [(x - cx) / size, (y - cy) / size, r / size];
    this.disc = view(round([[1.002, f.face + 0.02], [1.002, f.face - 0.3]]));
    const nose = view(round([[f.hub, f.face], [0.01, f.face + f.nose]]));
    const near = away - 3, far = away + 4, m = (far + near) / (far - near), k = -2 * far * near / (far - near);
    this.cam = ([x, y, half]) => {  // the picture of a square part of all that
      const s = 1 / (size * half), row = (v, scale, shift) => [...v.map((e, i) => e * scale - ahead[i] * shift), -scale * dot(v, eye) + shift * dot(ahead, eye)];
      const X = row(right, s, cx * s + x / half), Y = row(up, s, cy * s + y / half), Z = [...ahead.map(e => e * m), k - m * dot(ahead, eye)], W = [...ahead, -dot(ahead, eye)];
      return [0, 1, 2, 3].flatMap(i => [X[i], Y[i], Z[i], W[i]]);
    };
    this.windows = { body: [0, 0, Render.margin], fan: [this.disc[0], this.disc[1], this.disc[2] + 0.012], tip: [nose[0], nose[1], nose[2] + 0.02] };
  }

  // Memory for pictures in which the cowling is `unit` pixels in radius.
  resize(unit) {
    const { gl, windows } = this, size = part => 2 * Math.ceil(windows[part][2] * unit);
    this.unit = unit, this.size = size('body');
    this.canvas.width = this.canvas.height = this.size;
    const fan = this.fanSize = size('fan'), small = this.turnSize = Math.min(640, fan), tip = size('tip');
    this.layers = Math.min(64, Math.max(24, 4 * Math.round(this.pitch * small / 2 / 1.7 / 4)));
    this.texture('flat', this.size, this.size, gl.SRGB8_ALPHA8, { sharp: true });
    this.texture('body', this.size, this.size, gl.RGBA16F), this.texture('still', fan, fan, gl.RGBA16F);
    this.texture('even', small, small, gl.RGBA16F), this.texture('tip', tip, tip, gl.RGBA16F);
    for (const name of ['flare', 'spare']) this.texture(name, this.size >> 2, this.size >> 2, gl.RGBA16F);
    this.texture('turns', small, small, gl.SRGB8_ALPHA8, { layers: this.layers });
    this.crowd ||= { frame: gl.createFramebuffer(), colour: gl.createRenderbuffer(), depth: gl.createRenderbuffer() };
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.crowd.frame);
    for (const [what, format, where] of [['colour', gl.SRGB8_ALPHA8, gl.COLOR_ATTACHMENT0], ['depth', gl.DEPTH_COMPONENT24, gl.DEPTH_ATTACHMENT]]) {
      gl.bindRenderbuffer(gl.RENDERBUFFER, this.crowd[what]);
      gl.renderbufferStorageMultisample(gl.RENDERBUFFER, this.samples, format, this.size, this.size);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, where, gl.RENDERBUFFER, this.crowd[what]);
    }
    this.parts = new Float32Array(64), this.done = new Uint8Array(this.layers), this.taken = { body: 0, still: 0, tip: 0, even: 0 }, this.stillAt = this.fine = 0;
  }

  // One picture of the engine with the fan at `theta`, left in `flat`.
  scene(part, size, theta, n) {
    const { gl, crowd } = this, want = { fan: 1, tip: 2 }[part] || 0;
    if (this.shadowAt !== theta) {
      this.onto([], { depth: 'shade' }), gl.clear(gl.DEPTH_BUFFER_BIT), gl.enable(gl.DEPTH_TEST), gl.enable(gl.POLYGON_OFFSET_FILL), gl.polygonOffset(2.5, 4);
      this.use('shade', { cam: parallel(sunAt, [0, 0, this.fan.face], 1.1, true), theta }), this.draw('blade', this.blades), gl.disable(gl.POLYGON_OFFSET_FILL);
      this.shadowAt = theta;
    }
    const jitter = [(n * 0.7549 + 0.5) % 1 - 0.5, (n * 0.5698 + 0.5) % 1 - 0.5].map(j => j * 2 / size), how = { cam: this.cam(this.windows[part]), jitter, theta, want, seed: (n * 17.31) % 97 };
    gl.bindFramebuffer(gl.FRAMEBUFFER, crowd.frame), gl.viewport(0, 0, size, size), gl.enable(gl.DEPTH_TEST), gl.enable(gl.SCISSOR_TEST), gl.scissor(0, 0, size, size);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT), gl.enable(gl.CULL_FACE), gl.cullFace(gl.BACK);
    this.use('blade', how), this.draw('blade', this.blades), gl.disable(gl.CULL_FACE);
    this.use('lathe', how), this.draw('lathe', 1, part !== 'body');
    gl.disable(gl.DEPTH_TEST);
    this.onto('flat'), gl.bindFramebuffer(gl.READ_FRAMEBUFFER, crowd.frame);
    gl.blitFramebuffer(0, 0, size, size, 0, 0, size, size, gl.COLOR_BUFFER_BIT, gl.NEAREST), gl.disable(gl.SCISSOR_TEST);
  }

  // The nth sample of one of the pictures that stand still.
  add(name, theta, n) {
    this.scene({ body: 'body', still: 'fan', tip: 'tip' }[name], this.textures[name].width, theta, n);
    this.average(n, () => (this.onto(name), this.use('copy', { from: 'flat', gain: most, dither: 0 }), this.fill()));
    this.taken[name] = n;
    if (name === 'body') {
      const spread = (to, from, along, least) => (this.onto(to), this.use('flare', { from, along, least }), this.fill());
      spread('flare', 'body', [0, 0], 1.9);
      for (const step of [1, 2.3]) spread('spare', 'flare', [step, 0], 0), spread('flare', 'spare', [0, step], 0);
    }
    if (name === 'still') this.stillAt = theta;
  }
  // Pictures for a size: first one that will do, then finer ones, and in between all the fan needs to run.
  *paint(theta) {
    const { gl, layers } = this;
    this.add('still', theta, 1), yield, this.add('tip', theta, 1), yield, this.add('body', theta, 1);
    yield 'seen';
    for (let n = 2; n <= 4; ++n) this.add('body', theta, n), yield, this.rough(theta) && this.still(theta), yield;
    for (let n = 2; n <= 6; ++n) this.add('tip', theta, n), yield;
    const rounds = 3, every = this.slow && layers > 30 ? 2 : 1, many = this.many = layers / every;
    const common = (a, b) => b ? common(b, a % b) : a;
    let step = Math.round(many * 0.382);  // far apart first, so that few of them make an even disc already
    while (common(step, many) > 1) ++step;
    for (let round = 0; round < rounds; ++round) {
      for (let i = 0; i < many; ++i) {
        const layer = i * step % many * every;
        this.scene('fan', this.turnSize, (layer + every * ((round * 2 + 1) % rounds + 0.5) / rounds) / layers * this.pitch, round + 1);  // all shifted alike, or the blades would tremble
        this.average(round + 1, () => (this.onto('turns', { layer }), this.use('copy', { from: 'flat', gain: 1, dither: 0 }), this.fill()));
        if (!round) this.average(++this.taken.even, () => (this.onto('even'), this.use('copy', { from: 'flat', gain: most, dither: 0 }), this.fill()));
        this.done[layer] = 1;
        yield;
        if (i % 4 === 3 && this.taken.body < 16) this.add('body', theta, this.taken.body + 1), yield;
      }
      this.onto('even'), this.use('even', { every, layers }), this.fill(), this.fine = round + 1;
      yield;
    }
  }
  // One more sample of the fan at rest, and whether that would help.
  still(theta) { this.add('still', theta, this.stillAt === theta ? this.taken.still + 1 : 1); }
  rough(theta) { return this.stillAt !== theta || this.taken.still < 16; }

  // The engine on this.canvas. `angle` in radians; `sweep`, how far the fan turns while the eye looks.
  compose({ angle, sweep, drawn, heat, wobble }) {
    const { gl, layers, parts, done, pitch } = this;
    let first = 0, count = 0, evenly = 1;
    parts.fill(0);
    const wide = sweep / pitch, have = this.taken.even;
    if (have < 8) count = -1;
    else if (drawn < 1 && wide < 5) {
      const w = Math.max(wide, 3 / layers), at = ((angle / pitch) % 1 + 1) % 1, sum = x => (x = Math.min(1, Math.max(0, x / w + 0.5)), x - Math.sin(TAU * x) / TAU);
      const turns = Math.ceil(w / 2) + 1;
      evenly = Math.min(1, Math.max(0, (w - 3.5) / 1.5));
      for (let k = 0; k < layers; ++k) {
        let part = 0;
        for (let m = -turns; m <= turns; ++m) part += sum((k + 1) / layers + m - at) - sum(k / layers + m - at);
        let there = k;  // a picture that is not painted yet leaves its share to the nearest one
        for (let d = 1; !done[there] && d < 2 * layers; ++d) there = (k + (d % 2 ? -1 : 1) * ((d + 1) >> 1) + layers) % layers;
        parts[there] += part;
      }
      while (first < layers && parts[first] < 1e-5 || parts[(first + layers - 1) % layers] >= 1e-5 && first < layers) ++first;  // the busy ones are neighbours, but may run past the end
      if (first === layers) first = 0, count = layers;
      else for (count = layers; count > 1 && parts[(first + count - 1) % layers] < 1e-5;) --count;
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null), gl.viewport(0, 0, this.size, this.size), gl.disable(gl.BLEND);
    const part = ([x, y, r]) => [x / Render.margin, y / Render.margin, r / Render.margin];
    this.use('show', { fanAt: [...part(this.windows.fan), 0], noseAt: [...part(this.windows.tip), 0], disc: part([this.disc[0], this.disc[1], this.disc[2] + 0.010]), size: [this.size, this.size],
      parts, first, count, layers, drawn, angle, sweep, spin: count < 0 ? angle - this.stillAt : 0, smear: count < 0 ? Math.min(sweep, pitch) : 1.2 * pitch / Math.min(have, this.many), taps: count < 0 ? 12 : !evenly ? 0 : this.fine < 3 ? 6 : 1, evenly, heat, wobble, exposure: Render.exposure });
    this.fill();
    return this.canvas;
  }
  // Waits for the graphics chip, which else says yes to everything and does it later.
  finish() { const { gl } = this; gl.bindFramebuffer(gl.FRAMEBUFFER, null), gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(4)); }
  free() {
    const { gl, crowd } = this;
    this.drop(...Object.keys(this.textures));
    for (const m of Object.values(this.meshes)) gl.deleteVertexArray(m.vao), m.buffers.forEach(b => gl.deleteBuffer(b));
    if (crowd) gl.deleteFramebuffer(crowd.frame), gl.deleteRenderbuffer(crowd.colour), gl.deleteRenderbuffer(crowd.depth);
    this.meshes = {}, this.crowd = undefined, this.shadowAt = undefined, this.canvas.width = this.canvas.height = this.size = this.unit = 0;
  }
};
Render.margin = 1.03, Render.exposure = 0.74;
}

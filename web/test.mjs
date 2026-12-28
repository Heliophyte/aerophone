// Checks the finished page without a browser: node web/test.mjs
// The engines in it are the native ones, tested by tests/. This looks after what
// lies between them and the page.
import { readFileSync } from 'node:fs';

const html = readFileSync(new URL('dist/index.html', import.meta.url), 'utf8');
// Ignore just the source link in the network check. Keep the length for the size check.
const sourceLink = '<a href="https://github.com/Heliophyte/aerophone">';
const page = html.replace(sourceLink, ' '.repeat(sourceLink.length));
const fleet = JSON.parse(page.match(/const fleet = (.*);\n/)[1]);
const references = JSON.parse(page.match(/const references = (.*);\n/)[1]);
const code = Buffer.from(page.match(/const engineBytes = '(.*)';/)[1], 'base64');
const silent = new Function(`return ${page.match(/const silent = (\{.*?\})\[/)[1]}`)();  // by kind of engine, the parts without a button

let failures = 0;
const check = (fine, what) => { if (!fine) ++failures, console.error(`FAILED: ${what}`); };

check(html.includes(sourceLink), 'the page links to the Aerophone source on GitHub');

// A cockpit of its own: one more instance of the engines.
async function cockpit(aircraft, running) {
  const { instance: { exports: e } } = await WebAssembly.instantiate(code, { env: { emscripten_notify_memory_growth() {} } });
  e._initialize();
  references.forEach((views, i) => views.forEach((pascals, view) => e.know(i, view, pascals)));
  e.begin(aircraft, running);
  const text = at => {
    const memory = new Uint8Array(e.memory.buffer);
    return new TextDecoder().decode(memory.slice(at, memory.indexOf(0, at)));
  };
  const state = () => JSON.parse(text(e.state()));
  const render = frames => {
    const at = e.render(frames);
    return new Float32Array(e.memory.buffer.slice(at, at + 8 * frames));
  };
  return { ...e, state, render };
}
const loudest = sound => sound.reduce((most, x) => Math.max(most, Math.abs(x)), 0);

check(fleet.length === 25, 'there are 25 aircraft');
check(page.length < 950 * 1024, 'the page is under 950 KB');
const counter = /<script type="module" src="https:\/\/static\.cloudflareinsights\.com\/beacon\.min\.js" data-cf-beacon='\{"token": "[0-9a-f]{32}", "spa": false\}'><\/script>\n/;
const own = page.replace(counter, '').replace(/<!--[^]*?-->/g, '').replace(/<(link rel="canonical"|meta property="og:)[^>]*>|<a href="[^"]*">/g, '');  // what names an address without fetching it
check(!/(https?:)?\/\/[a-z0-9-]+\.[a-z]/i.test(own.replace(/^\s*\/\/.*$/gm, '')), 'nothing is fetched from anywhere, but for the counter of a page that says so');
check(counter.test(page) === page.includes('Visits are counted'), 'a page that counts its visits says so, and no other');
check(page.match(/font\/woff2;base64/g)?.length === 4, 'the page brings its lettering');
// The solid models, without a graphics chip: their points, before anything is painted.
const drawing = [...page.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m => m[1]).filter(script => /^(\/\/.*\n)*(let Render|{)/.test(script) && script.includes('models')).join('\n');
const { Render, models } = new Function(`${drawing}; return { Render, models };`)();
check(Object.keys(models).length > 1, 'there are solid models');
for (const id of Object.keys(models)) {
  const a = fleet.find(a => a.id === id);
  check(a, `${id}: a solid model needs an aircraft`);
  if (!a) continue;
  const { model, body, rotors } = Render.woven(a), all = [body, ...rotors.flatMap(r => [r.blade, r.hub])], count = all.reduce((n, m) => n + m.points, 0);
  check(count < 70000, `${id}: has ${count} points, which takes too long`);
  check(all.every(m => m.data.every(Number.isFinite)), `${id}: all its points are somewhere`);
  check(rotors.length < 3 && rotors.every(r => r.blades > 1) && (a.blades === 0 || rotors.some(r => r.blades === a.blades)), `${id}: has ${a.blades} blades, like the plain drawing`);
  check((model.cuts || []).length <= 8, `${id}: has no more than eight openings`);
  check(!model.duct || model.duct.hub < model.duct.mouth && model.duct.face < 0, `${id}: its spinner fits through its mouth`);
  for (const [k, r] of rotors.entries()) if (!r.free) {
    const { data } = r.blade;
    let astray = 0;
    for (let i = 0; i < data.length; i += 12) if (Math.hypot(data[i], data[i + 1]) > 0.02 && data[i + 1] < 0) ++astray;
    check(!astray, `${id}, rotor ${k}: its blade points up and stays on its side of the axis`);
    const lopsided = (model.rotors[k].hub || []).some(p => [0.2, 0.7].some(v => { const [[x, y, z], [X, Y, Z]] = [p.at(0.1, v), p.at(0.6, v)]; return Math.abs(Math.hypot(x, y) - Math.hypot(X, Y)) + Math.abs(z - Z) > 1e-6; }));
    check(!lopsided, `${id}, rotor ${k}: its hub is round, all else belongs to the blade`);
  }
}
for (const [i, a] of fleet.entries()) {
  const fact = a.facts.map(f => f.join(' ')).find(f => /^(Fan|Propellers?|Main rotor) /.test(f));
  if (fact) check(Number(fact.match(/\d+/)[0]) === a.blades, `${a.id}: draws ${a.blades} blades, but its facts say "${fact}"`);
  check(a.kind !== 'pulse' ? a.blades > 1 : true, `${a.id}: has blades`);
  check(a.name && a.engine && a.description && a.starter && a.fuel && a.lamp && a.note && a.mark, `${a.id}: has all its texts`);

  const c = await cockpit(i, 1);
  for (const view of [0, 2, 1]) {
    c.view(view);
    for (let n = 0; n < 20; ++n) c.render(512);  // time for the old view to fade out
    const level = loudest(c.render(48000)), s = c.state();
    check(level > 0.005 && level <= 1, `${a.id}, view ${view}: peaks at ${level.toFixed(3)}`);
    check(s.running === s.fitted && s.turns > 1 && s.gauges.length > 1, `${a.id}, view ${view}: runs and turns`);
  }
  for (const part of silent[a.kind] || []) {
    const alone = await cockpit(i, 1);
    for (let k = 0; k < 5; ++k) alone.mute(k, k === part ? 0 : 1);
    alone.render(24000);
    check(loudest(alone.render(24000)) < 1e-5, `${a.id}: part ${part}, which has no button, can be heard`);
  }
}

const find = id => fleet.findIndex(a => a.id === id);
const wait = (c, seconds) => { for (let n = 0; n < 10 * seconds; ++n) c.render(4800); };
// Does what the coach says, and nothing else, until the engines run that the switches work on.
function obey(c, engine) {
  let alarms = 0, seconds = 0;
  for (; seconds < 150; seconds += 0.1) {
    const s = c.state();
    if (engine < 0 ? s.running === s.count : s.engines[engine].phase === 2) break;
    alarms += s.tone === 2;
    check(engine >= 0 || !/next|Left|Right|Engine \d/.test(s.say + (s.needySays || '')), `together, nobody speaks of a single engine: "${s.say}"`);
    if (s.key === ' ') c.starter(engine);
    if (s.key === 'f') c.fuel(engine);
    c.render(4800);
  }
  return { alarms, seconds };
}
for (const [i, a] of fleet.entries()) {
  const c = await cockpit(i, 0);
  const { alarms, seconds } = obey(c, -1), s = c.state();
  check(s.selected === -1 && s.running === a.engines.length && !alarms, `${a.id}: starts by hand, all engines together (${seconds.toFixed(0)} s, ${alarms} alarms)`);
}
for (const id of ['b757', 'spitfire', 'huey']) {
  const c = await cockpit(find(id), 0), { count } = c.state();
  for (let i = 0; i < count; ++i) {
    c.select_engine(i);
    const { alarms, seconds } = obey(c, i);
    check(c.state().running === i + 1 && !alarms, `${id}: engine ${i + 1} starts by itself (${seconds.toFixed(0)} s, ${alarms} alarms)`);
  }
}
for (const [id, engine] of [['b757', 0], ['b757', -1]]) {
  const c = await cockpit(find(id), 0);
  c.select_engine(engine), c.starter(engine), c.fuel(engine);
  let worst = 0;
  for (let n = 0; n < 300; ++n) c.render(4800), worst = Math.max(worst, c.state().tone);
  check(worst === 2 && c.state().running === 0, `${id}: fuel at once goes wrong${engine < 0 ? ', together, too' : ''}`);
  if (engine < 0) check(obey(c, -1).seconds < 150, `${id}: and whoever listens to the coach still gets it going`);
}
{  // the switches, the crew, and an engine that goes its own way
  const c = await cockpit(find('b747'), 0);
  c.starter(-1), c.render(4800);
  check(c.state().engines.every(e => e.phase === 1) && c.state().starter, 'together, the starter turns all four');
  c.starter(-1), c.render(4800);
  check(!c.state().starter, 'and lets go of all four');
  c.crew(), c.render(4800);
  check(c.state().engines.every(e => e.phase === 1) && c.state().crewed, 'the crew starts them together, too');
  c.crew(), c.render(4800);
  check(c.state().engines.every(e => e.phase !== 1), 'and can be called off');
  c.restart(0), wait(c, 1), c.select_engine(0), c.crew(), c.render(4800);
  check(c.state().engines.filter(e => e.phase === 1).length === 1, 'one at a time, the crew begins with the first');
  c.restart(1), wait(c, 1), c.fuel(1), c.select_engine(-1), wait(c, 60);
  check(c.state().running === 3 && c.state().phase !== 2 && c.state().key === ' ', 'one of four stands still: the coach speaks for that one');
  const { alarms } = obey(c, -1);
  check(c.state().running === 4 && !alarms, 'and the common switches start it without a word to the other three');
  c.lever(1), c.crew(), c.render(4800);
  check(c.state().running === 0 && c.state().lever === 0, 'the crew pulls the lever back when it shuts down');
}
{  // on a device that carries two of four
  const c = await cockpit(find('b747'), 0);
  c.most(2), wait(c, 1);
  const { alarms } = obey(c, -1), s = c.state();
  check(s.count === 2 && s.fitted === 4 && s.running === 2 && !alarms, 'two of four start together');
  c.most(1), wait(c, 1), c.fuel(-1), wait(c, 0.1);
  check(c.state().count === 1 && c.state().running === 0, 'and the last one obeys the same switch');
}
{  // nothing flies past on engines that stand still, and nobody starts them unasked
  const c = await cockpit(find('b757'), 0);
  c.view(1), wait(c, 1);
  check(c.state().asks && c.state().view === 'ramp' && c.state().running === 0 && c.state().lever === 0, 'a fly-by with cold engines: asks, and leaves all as it is');
  c.view(2), wait(c, 1);
  check(!c.state().asks && c.state().view === 'cockpit' && c.state().running === 0, 'cold engines stay cold in the cockpit');
  c.view(1), c.fly(), wait(c, 1);
  check(c.state().view === 'flyby' && c.state().running === 2 && c.state().raised && c.state().lever > 0.8, 'told to, it starts them and flies past, with the lever up');
  c.view(0), wait(c, 1);
  check(c.state().view === 'ramp' && c.state().running === 2 && c.state().lever === 0 && c.state().turns < 0.3 * 75, 'and is back on the ramp at idle');
  c.lever(0.6), c.view(1), wait(c, 1);
  check(c.state().view === 'flyby' && c.state().lever === 0.6 && !c.state().raised, 'with power on, the lever stays where it is');
  c.lever(1), c.view(0), wait(c, 1);
  check(c.state().lever === 0.6, 'and comes back to where it was before the fly-by');
  c.crew(), c.render(4800), c.view(1), wait(c, 1);
  const falling = c.state();
  check(falling.asks && falling.view === 'ramp' && falling.engines.every(e => e.phase === 3), 'engines running down go on running down');
  c.view(2), wait(c, 1);
  check(c.state().turns > 0 && c.state().turns < falling.turns && c.state().engines.every(e => e.phase === 3), 'in the cockpit, too');
  c.crew(), wait(c, 0.1);
  c.view(0), wait(c, 1);
  check(c.state().engines.every(e => e.phase === 1), 'and engines on their way up go on with that');
  c.view(1), c.lever(0.3), wait(c, 0.1);
  check(c.state().asks, 'a lever that moves does not answer the question');
  c.aircraft(find('v1')), wait(c, 1);
  check(!c.state().asks && c.state().running === 0, 'another aircraft does');
}
{
  const [a, b] = [await cockpit(5, 1), await cockpit(5, 1)];
  check(Buffer.from(a.render(48000).buffer).equals(Buffer.from(b.render(48000).buffer)), 'the same engine twice sounds the same');
}
{  // the old aircraft is still fading out when the next one's fourth engine gets its orders
  const c = await cockpit(find('cessna172'), 0);
  c.render(4800);
  c.aircraft(find('b747')), c.select_engine(3), c.starter(3), c.lever(0.5), c.mute(2, 1);
  check(c.state().aircraft === find('cessna172') && c.state().count === 1, 'until then the dials are those of the old one');
  for (let n = 0; n < 40; ++n) c.render(512);
  const s = c.state();
  check(s.selected === 3 && s.starter && s.lever === 0.5 && s.muted[2], 'orders given during a change are kept');
  c.aircraft(find('v1')), c.fuel(0), c.aircraft(find('pc12'));
  for (let n = 0; n < 40; ++n) c.render(512);
  check(!c.state().fuel, 'orders for an aircraft that was skipped are not');
}
{  // every hundredth of a second, the two ought to meet: sample 441 there is sample 480 here
  const [a, b] = [await cockpit(find('v1'), 1), await cockpit(find('v1'), 1)];
  b.rate(44100);
  const here = a.render(48000), there = b.render(44100);
  let sound = 0, error = 0;
  for (let k = 5; k < 100; ++k) {
    const x = here[2 * (480 * k - 9)], y = there[2 * (441 * k - 1)];
    sound += x * x, error += (x - y) * (x - y);
  }
  check(error < 1e-4 * sound, `at 44.1 kHz the sound is the same (${(10 * Math.log10(error / sound)).toFixed(0)} dB off)`);
}
{
  const c = await cockpit(0, 1);
  for (let n = 0; n < 2 * fleet.length; ++n) {
    c.aircraft((7 * n) % fleet.length);
    for (let k = 0; k < 10; ++k) c.render(512);
  }
  check(c.memory.buffer.byteLength < 32e6, `fifty aircraft later the memory is ${(c.memory.buffer.byteLength / 1e6).toFixed(0)} MB`);
}
console.log(failures ? `${failures} failed` : 'all well');
process.exitCode = failures ? 1 : 0;

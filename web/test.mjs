// Checks the finished page without a browser: node web/test.mjs
// The engines in it are the native ones, tested by tests/. This looks after what
// lies between them and the page.
import { readFileSync } from 'node:fs';

const page = readFileSync(new URL('dist/index.html', import.meta.url), 'utf8');
const fleet = JSON.parse(page.match(/const fleet = (.*);\n/)[1]);
const references = JSON.parse(page.match(/const references = (.*);\n/)[1]);
const code = Buffer.from(page.match(/const engineBytes = '(.*)';/)[1], 'base64');
const silent = new Function(`return ${page.match(/const silent = (\{.*?\})\[/)[1]}`)();  // by kind of engine, the parts without a button

let failures = 0;
const check = (fine, what) => { if (!fine) ++failures, console.error(`FAILED: ${what}`); };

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
  const state = () => JSON.parse(text(e.state(0)));
  const render = frames => {
    const at = e.render(frames);
    return new Float32Array(e.memory.buffer.slice(at, at + 8 * frames));
  };
  return { ...e, state, render };
}
const loudest = sound => sound.reduce((most, x) => Math.max(most, Math.abs(x)), 0);

check(fleet.length === 25, 'there are 25 aircraft');
check(page.length < 1.5e6, 'the page is under 1.5 MB');
check(!/https?:\/\/(?!fonts\.(googleapis|gstatic)\.com)/.test(page), 'nothing is fetched but the lettering');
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

// By hand, doing what the coach says, and nothing else.
for (const id of ['b757', 'spitfire', 'huey']) {
  const c = await cockpit(fleet.findIndex(a => a.id === id), 0);
  let alarms = 0, seconds = 0;
  for (; seconds < 120 && c.state().phase !== 2; seconds += 0.1) {
    const s = c.state();
    alarms += s.tone === 2;
    if (s.key === ' ') c.starter(0);
    if (s.key === 'f') c.fuel(0);
    c.render(4800);
  }
  check(c.state().phase === 2 && !alarms, `${id}: starts by hand (${seconds.toFixed(0)} s, ${alarms} alarms)`);
}
{
  const c = await cockpit(fleet.findIndex(a => a.id === 'b757'), 0);
  c.starter(0), c.fuel(0);
  let worst = 0;
  for (let n = 0; n < 300; ++n) c.render(4800), worst = Math.max(worst, c.state().tone);
  check(worst === 2 && c.state().phase !== 2, 'b757: fuel at once goes wrong');
}
{
  const [a, b] = [await cockpit(5, 1), await cockpit(5, 1)];
  check(Buffer.from(a.render(48000).buffer).equals(Buffer.from(b.render(48000).buffer)), 'the same engine twice sounds the same');
}
const find = id => fleet.findIndex(a => a.id === id);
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

// Draws what the engines say, listens to the controls, hands the sound to the
// browser. What an engine does, and what the coach says about it, comes from C++.
{
const $ = id => document.getElementById(id);
const make = (tag, props = {}, ...children) => {
  const e = Object.assign(document.createElement(tag), props);
  e.append(...children);
  return e;
};
const say = (e, text) => { if (e.textContent !== text) e.textContent = text; };
const saying = (e, text) => say(e, text.replace(/ (\S{1,8})$/, '\u00a0$1'));  // leaves no word alone on the last line
// Type numbers and units stay in one piece: neither "Tu-95" nor "Mk IX" is a place for a line to end.
const words = (e, text) => e.replaceChildren(...text.replace(/ (\S{1,3})$/, '\u00a0$1').split(' ').flatMap(word => [...word.match(/[^/]+\/?/g).map(part => make('span', {}, part)), ' ']));
const clamp = (x, low, high) => Math.min(high, Math.max(low, x));
const capital = s => s[0].toUpperCase() + s.slice(1);
const onSwitch = s => capital(s.replace(/^the /, '').replace(/ (\S{1,2})$/, '\u00a0$1'));
const calm = matchMedia('(prefers-reduced-motion: reduce)');
const noKeys = matchMedia('(any-hover: none)');  // nobody with a keyboard, as far as one can tell

const Phase = { off: 0, starting: 1, running: 2, stopping: 3 };
const views = ['ramp', 'flyby', 'cockpit'];  // the order of the enum
const fromHash = () => fleet.findIndex(a => '#' + a.id === location.hash.toLowerCase());

let index = Math.max(0, fromHash());
if (fromHash() < 0) index = fleet.findIndex(a => a.id === 'b757');
let state = null;       // what the engines last said
let view = 0, selected = 0, seed = 1;
let mode = 'fresh';     // fresh, playing or stopped
let shown = -1;         // the aircraft on the page, which may be a frame behind
const picture = new Picture($('engine'));

// ------------------------------------------------------------- the engines' own thread

// Orders wait in line until the engines are there to take them. The engines count
// what they obey, so an answer that knows of all orders is up to date.
let post = null, line = [], asked = 0;
let ready;  // resolves when the first engine is there to be heard
function send(name, value, transfer = []) {
  deliver();
  ++asked;
  post ? post(name, value, transfer) : line.push([name, value, transfer]);
}
// Building an aircraft takes a moment, and an arrow key held down asks for thirty a
// second: only the last of a burst gets built, as in the native cockpit.
let wish = null, wishing = 0, wished = 0;
function order(aircraft, cold) {
  wish = [aircraft, cold];
  clearTimeout(wishing);
  const now = performance.now(), burst = now - wished < 120;
  wished = now;
  burst ? wishing = setTimeout(deliver, 120) : deliver();
}
function deliver() {
  if (!wish) return;
  const [aircraft, cold] = wish;
  wish = null;
  send('aircraft', aircraft);
  if (cold) send('restart', 0);
}

function engineCode() {
  const text = atob(engineBytes), bytes = new Uint8Array(text.length);
  for (let i = 0; i < text.length; ++i) bytes[i] = text.charCodeAt(i);
  return bytes;
}

// A script of this page as an address of its own. Which kind a browser takes depends
// on where the page came from: Chromium wants no blob for a worklet in a file.
async function firstOf(source, use) {
  try {
    return await use(URL.createObjectURL(new Blob([source], { type: 'text/javascript' })));
  } catch {
    return use('data:text/javascript,' + encodeURIComponent(source));
  }
}

function inWorker() {
  const source = `${engineHost}\nself.onmessage = engineHost(m => self.postMessage(m));\nself.postMessage({ hello: true });`;
  return firstOf(source, address => new Promise((resolve, reject) => {
    const worker = new Worker(address);
    const giveUp = setTimeout(() => (worker.terminate(), reject(new Error('no answer'))), 3000);
    worker.onerror = reject;
    worker.onmessage = ({ data }) => {
      if (!data.hello) return hear(data);
      clearTimeout(giveUp);
      worker.onerror = event => broken(event.message);
      resolve((name, value, transfer = []) => worker.postMessage([name, value], transfer));
    };
  }));
}
function onThisThread() {
  const host = engineHost(hear);
  return (name, value) => host({ data: [name, value] });
}

let isReady, onHere = () => {};
async function startEngines() {
  const loaded = new Promise(resolve => isReady = resolve);
  try {
    post = await inWorker();
  } catch {  // the page's policy forbids it, most likely
    sound.apart = false;
    post = onThisThread();
  }
  send('touch', noKeys.matches);
  send('load', { code: engineCode(), references, aircraft: index });
  for (const early of line) post(...early);
  await loaded;
}

// Everything drawn waits for the next frame, and then only the last word counts. A
// page that cannot keep up shows less that way, and does not fall behind.
let news = null, drawingSoon = 0;
function soon() {
  if (!drawingSoon) drawingSoon = requestAnimationFrame(() => {
    drawingSoon = 0;
    if (shown !== index) show();
    const message = news;
    news = null;
    if (message) apply(JSON.parse(message.state), message);
  });
}
function hear(message) {
  if (message.state) news = message, soon();
  if (message.ready) isReady();
  if (message.here) onHere();
  if (message.slow) tooSlow(message.slow);
  if (message.failed) broken(message.failed);
}

// -------------------------------------------------------------------- the sound

const sound = { context: null, gain: null, player: null, apart: true, wanted: false };

const level = () => (Number($('volume').value) / 100) ** 1.5;

// From wherever the volume is at this moment, so that it never jumps.
function fade(to, seconds, wait = 0) {
  const now = sound.context.currentTime, gain = sound.gain.gain;
  gain.cancelScheduledValues(now), gain.setTargetAtTime(to, now + wait, seconds);
}

// Must run inside a tap or a key press, or browsers keep the sound back.
function openSound() {
  try { navigator.audioSession.type = 'playback'; } catch {}  // iPhones: heard with the ring switch off, too
  const Context = window.AudioContext || window.webkitAudioContext;
  if (!Context) throw new Error('no Web Audio');
  let context;
  try {
    context = new Context({ sampleRate: 48000, latencyHint: 'balanced' });
  } catch {
    context = new Context();  // this device has a rate of its own; the engines will follow
  }
  sound.context = context;
  sound.gain = context.createGain();
  sound.gain.gain.value = 0;
  sound.gain.connect(context.destination);
  context.onstatechange = stateChanged;
  sound.opened = connect(context);
}

const longer = { frames: 2048, blocks: 7, most: 15 };  // 300 ms, up to 640: this way depends on a thread that draws, too
async function connect(context) {
  const { port1, port2 } = new MessageChannel();
  const order = { rate: context.sampleRate, frames: 512, blocks: 10, most: 24 };  // 107 ms, up to 256
  let player;
  try {
    player = await workletPlayer(context, port2);
  } catch {
    Object.assign(order, longer);
    player = scheduledPlayer(context, port2, order);
  }
  sound.player = player;
  send('round', order);
  send('play', port1, [port1]);
  if (player.answers && !await player.answers()) {  // the port got lost on the way: start again without
    player.leave();
    const again = new MessageChannel();
    Object.assign(order, longer);
    sound.player = scheduledPlayer(context, again.port2, order);
    send('round', order);
    send('play', again.port1, [again.port1]);
  }
}

async function workletPlayer(context, port) {
  await firstOf(`(${registerPlayer})();`, address => context.audioWorklet.addModule(address));
  const node = new AudioWorkletNode(context, 'player', { numberOfInputs: 0, outputChannelCount: [2] });
  const here = new Promise(resolve => onHere = () => resolve(true));
  node.connect(sound.gain);
  node.port.postMessage(port, [port]);
  return {
    flush: () => node.port.postMessage('flush'),
    leave: () => node.disconnect(),
    async answers() {  // by way of the engines, so those must be up first, which a slow phone takes its time over
      await ready;
      return Promise.race([here, new Promise(resolve => setTimeout(resolve, 2000, false))]);
    },
  };
}

// Without a worklet: one little recording after another, each due on the very
// sample where the last one ends.
function scheduledPlayer(context, port, { frames, rate }) {
  let next = 0, resting = true, begins = true;  // `next` in samples since the context began
  const under = new Set();
  const rim = context.createGain();
  rim.connect(sound.gain);
  port.onmessage = ({ data }) => {
    if (data === 'rest') return void (resting = true);
    const now = context.currentTime * rate;
    if (next < now + 0.01 * rate) {  // ran dry, or just beginning
      if (!resting) port.postMessage('dry');
      next = Math.ceil(now + 0.1 * rate), begins = true;
    }
    resting = false;
    const block = new Float32Array(data), buffer = context.createBuffer(2, frames, rate);
    for (let ear = 0; ear < 2; ++ear) {
      const channel = buffer.getChannelData(ear);
      for (let i = 0; i < frames; ++i) channel[i] = block[2 * i + ear] * (begins ? Math.min(1, i / 240) : 1);
    }
    const source = context.createBufferSource();
    source.buffer = buffer;
    source.connect(rim);
    source.onended = () => (under.delete(source), port.postMessage(data, [data]));
    source.start(next / rate);
    under.add(source);
    // Should this turn out to be the last, it ends softly.
    if (!begins) rim.gain.cancelScheduledValues(context.currentTime);
    rim.gain.setValueAtTime(1, begins ? next / rate : context.currentTime);
    next += frames, begins = false;
    rim.gain.setValueAtTime(1, next / rate - 0.005), rim.gain.linearRampToValueAtTime(0, next / rate);
  };
  return { flush: () => (under.forEach(s => s.stop()), next = 0, resting = true) };
}

let stopping = 0;
async function go() {
  if (grounded) return location.reload();
  if (sound.wanted) return;
  sound.wanted = true;
  clearTimeout(stopping);
  setMode('playing');
  try {
    if (!sound.context) openSound();
    sound.context.resume().catch(() => {});  // before the first await, while the tap still counts
    await ready;
    await sound.opened;
  } catch (error) {
    return broken(error);
  }
  const runs = await running(sound.context);
  if (!sound.wanted) return;
  if (!runs) return halt('The browser holds the sound back. Tap once more.');
  send('flow', true);
  fade(level(), 0.25, 0.05);
}
// Not every browser says no: some leave you waiting for good.
function running(context) {
  return new Promise(resolve => {
    const done = runs => (context.removeEventListener('statechange', look), clearTimeout(enough), resolve(runs));
    const look = () => { if (context.state === 'running') done(true); };
    const enough = setTimeout(done, 4000, false);
    context.addEventListener('statechange', look), look();
  });
}

// Silence, with everything as it stands: the engines wait where they were.
function halt(reason = 'Paused.') {
  if (!sound.wanted) return;
  sound.wanted = false;
  setMode('stopped', reason);
  if (!sound.context) return;
  fade(0, 0.04);
  clearTimeout(stopping);
  stopping = setTimeout(() => {
    send('flow', false);
    if (sound.player) sound.player.flush();
    sound.context.suspend();
  }, 250);
}

// A phone call, another app, headphones pulled out: the system may take the sound away.
let checking = 0;
function stateChanged() {
  clearTimeout(checking);
  if (sound.wanted && sound.context.state !== 'running') checking = setTimeout(() => {
    if (sound.wanted && sound.context.state !== 'running') halt('Something interrupted the sound.');
  }, 700);
}
let away = 0, returning = false;
document.addEventListener('visibilitychange', () => {
  clearTimeout(away);
  if (document.hidden) {
    // Timers on this thread all but stop in the background, so without a worker there is no going on.
    if (sound.wanted) away = setTimeout(() => (halt('Paused while you were away.'), returning = true), sound.apart ? 60000 : 1000);
  } else if (returning) {
    returning = false;
    go();
  }
});
addEventListener('pagehide', () => halt());

$('volume').addEventListener('input', () => {
  if (sound.wanted && sound.gain) fade(level(), 0.03);
});

function tooSlow(load) {
  if (!state || mode !== 'playing') return;  // about to change anyway
  const count = state.count, most = Math.max(1, Math.floor(0.8 * count / load));
  if (count > 1) {
    send('most', most);
    notice(`Your device needs ${load.toFixed(1)} seconds to work out one second of ${count} engines. From now on you hear ${most === 1 ? 'one of them' : `${most} of them`}.`);
  } else {
    const lighter = { v1: 'No engine here is lighter.', f104: 'Try a lighter one: the V-1.' }[fleet[shown].id] || 'Try a lighter one: the V-1 or the Starfighter.';
    halt(`Your device needs ${load.toFixed(1)} seconds for one second of this engine. ${lighter}`);
  }
}

let grounded = false;
function broken(error) {
  if (grounded) return;  // what fails next is a consequence
  grounded = true;
  console.error(error);
  sound.wanted = false;
  if (sound.context) sound.context.suspend();
  const [, reason] = [
    [/unsafe-eval|CSP/, 'The engines are made of WebAssembly, and the site that shows this page forbids it.'],
    [/WebAssembly|CompileError/, 'The engines are made of WebAssembly with vector instructions, and this browser runs none. Any from 2023 or later should do.'],
    [/no Web Audio/, 'This browser cannot play a sound that is computed on the way.'],
  ].find(([mark]) => mark.test(String(error))) || [0, 'Something broke that should not.'];
  setMode('stopped', reason);
  say($('go').firstChild, 'Grounded');
  say($('promise'), 'Tap to load the page afresh.');
}

function setMode(now, reason) {
  mode = now, noticed = '';
  document.body.dataset.mode = mode;
  picture.quiet = mode === 'fresh';
  $('stop').disabled = mode !== 'playing';
  if (mode === 'stopped') {
    say($('go').firstChild, 'Go on listening');
    say($('promise'), 'Turns the sound back on.');
    $('coach').dataset.tone = 0;
    say($('says'), reason);
    next('');
  }
  wake();
}

// ------------------------------------------------------------------ what you see

function show() {
  const a = fleet[shown = index];
  document.title = `${a.name}, Aerophone`;
  words($('name'), a.name);
  words($('type'), a.engine);
  say($('number'), a.mark);
  $('number').style.setProperty('--length', a.mark.length);
  $('engine').setAttribute('aria-label', `The engine of the ${a.name}, seen from the front`);
  say($('starter').children[1], onSwitch(a.starter));
  say($('fuel').firstChild, capital(a.lamp));
  say($('fuel').children[1], onSwitch(a.fuel));
  $('special').hidden = !a.special;
  if (a.special) say($('special').firstChild, capital(a.special)), say($('special').children[1], a.specialDoes);
  $('engines').hidden = a.engines.length < 2;
  $('engines').dataset.count = a.engines.length;
  $('engines').style.setProperty('--across', a.engines.length === 4 ? '' : a.engines.length);
  $('engines').replaceChildren(...a.engines.map((name, i) => {
    const b = make('button', {}, make('i'), name);
    b.onclick = () => select(i);
    return b;
  }));

  const [ramp, cockpit, flyby] = $('views').children;
  const place = (b, name, text) => b.replaceChildren(make('b', { textContent: name }), make('span', { textContent: text }));
  place(ramp, 'On the ramp', `${a.rampDistance} m away, ${a.rampBearing}° off the nose`);
  place(cockpit, 'In the cockpit', 'At the controls, insulation and all');
  place(flyby, 'Under a fly-by', `${a.height} m up, ${Math.round(3.6 * a.speed)} km/h`);

  const [motor, ...about] = a.engine.split(', ');
  words($('engineName'), motor);
  say($('about'), capital(about.join(', ')));
  say($('description'), a.description);
  say($('note'), a.note.replace(/(\d) C\b/g, '$1\u00a0°C'));
  const silent = { flat: [3], radial: [3], vee: [3], rotary: [3], fan: [0], jet: [0], pulse: [0] }[a.kind] || [];
  [...$('stems').children].forEach((b, k) => b.hidden = silent.includes(k));  // a jet has no propeller to switch off
  $('facts').replaceChildren(...a.facts.map(([label, value]) => make('div', {}, make('dt', { textContent: label }), make('dd', { textContent: value.replace(/(\d) (?=\d{3}\b|m\b|rpm|Hz)/g, '$1\u00a0') }))));
  document.querySelectorAll('#families button').forEach(b => Number(b.dataset.index) === index ? b.setAttribute('aria-current', 'true') : b.removeAttribute('aria-current'));
  $('dials').replaceChildren();
  if (mode === 'playing') say($('says'), 'One moment, it is rolling out.'), $('coach').dataset.tone = 0, next('');
  layOut();
}

// The canvas covers the whole stand, because propellers do.
function layOut() {
  const stand = $('engine').parentElement.getBoundingClientRect(), room = $('window').getBoundingClientRect();
  if (!stand.width) return;
  picture.show(fleet[index], {
    width: stand.width, height: stand.height,
    x: room.left - stand.left + room.width / 2, y: room.top - stand.top + room.height / 2,
    unit: Math.min(room.width, room.height) / 2 / 1.3,
  });
  drawSpectrum();
  wake();
}
const resized = new ResizeObserver(layOut);
resized.observe($('window')), resized.observe($('engine').parentElement);
new MutationObserver(layOut).observe(document.documentElement, { attributes: true, attributeFilter: ['data-theme'] });
matchMedia('(prefers-color-scheme: dark)').addEventListener('change', layOut);
if (document.fonts) document.fonts.ready.then(layOut);

let last = 0, drawing = 0, heavy = 0;
function wake() {
  if (!drawing) last = performance.now(), drawing = requestAnimationFrame(frame);
}
function frame(now) {
  const dt = clamp((now - last) / 1000, 0, 0.1);
  last = now;
  heavy = dt > 0.045 ? heavy + dt : Math.max(0, heavy - dt);
  if (heavy > 2 && picture.finest > 1) picture.finest = 1, heavy = 0, layOut();  // no help from a graphics chip, it seems
  const still = mode !== 'playing';
  const moving = picture.frame(still ? 0 : dt, calm.matches);
  drawing = moving && !still ? requestAnimationFrame(frame) : 0;
}

let bands = new Float32Array(217), dragging = false, applied = 0, reheat = false;
function apply(s, { bands: heard, load, obeyed }) {
  if (s.aircraft !== index) return;  // the last words of the one before
  state = s;
  if (heard) bands = heard;
  picture.state = { ...s, fuelWord: fleet[index].lamp };
  if (obeyed === asked) {  // or it would undo what was just pressed
    selected = s.selected, view = views.indexOf(s.view), reheat = s.special;
    if (!dragging) setGrip(s.lever);
  }
  document.body.dataset.view = s.view;
  document.body.dataset.load = (load || 0).toFixed(3);

  const button = (id, on, key) => {
    $(id).setAttribute('aria-pressed', on);
    $(id).dataset.now = mode === 'playing' && s.key === key && s.tone ? s.tone : 0;
  };
  button('starter', s.starter, ' '), button('fuel', s.fuel, 'f'), button('special', s.special, 'x');
  const allGoing = s.running === s.count;
  say($('crew').children[1], s.crew ? 'has it in hand' : `${allGoing ? 'shuts' : 'starts'} ${s.count === 1 ? 'it' : 'them all'}${allGoing ? ' down' : ''}`);

  [...$('engines').children].forEach((b, i) => {
    const e = s.engines[i];
    b.disabled = !e;
    b.setAttribute('aria-pressed', i === s.selected);
    b.dataset.phase = e ? (e.alarm ? 'alarm' : e.phase) : 0;
  });
  [...$('views').children].forEach(b => b.setAttribute('aria-pressed', views[b.dataset.view] === s.view));
  $('pass').hidden = s.view !== 'flyby';
  if (s.view === 'flyby') {
    $('pass').firstChild.style.left = `${50 + 48 * s.along}%`;
    say($('pass').lastChild, `${Math.round(s.distance / 10) * 10} m away`);
  }

  if (mode === 'playing') {
    $('coach').dataset.tone = s.busy ? 0 : s.tone;
    saying($('says'), s.needySays ? `${s.say.replace(/[^.!]$/, '$&.')} ${s.needySays}.` : s.say);
  }
  if (load) say($('cost'), `Your device spends about ${Math.max(1, Math.round(100 * load))} % of one processor core on ${s.count === 1 ? 'this engine' : `these ${s.count} engines`}.`);
  dials(s.gauges);
  lead(s);
  drawSpectrum();
  wake();
}

function dials(gauges) {
  const list = $('dials');
  if (list.children.length !== gauges.length)
    list.replaceChildren(...gauges.map(g => make('li', {}, make('span', { textContent: g.label === 'MAP' ? 'Boost' : g.label.length < 5 && g.label !== 'PIPE' && g.label !== 'PEAK' && g.label !== 'FUEL' && g.label !== 'PROP' ? g.label : capital(g.label.toLowerCase()) }), make('div', {}, make('i'), make('u')), make('b'))));
  gauges.forEach((g, i) => {
    const [, bar, value] = list.children[i].children, [fill, mark] = bar.children;
    fill.style.transform = `scaleX(${g.fraction.toFixed(4)})`;
    mark.hidden = !g.mark;
    mark.className = g.limit ? 'limit' : '';
    mark.style.left = `${100 * g.mark}%`;
    fill.className = g.limit && g.mark && g.fraction > g.mark ? 'over' : '';
    say(value, `${Math.abs(g.value) < 100 ? g.value.toFixed(1) : Math.round(g.value)} ${g.unit === 'C' ? '°C' : g.unit}`);
  });
}

// ------------------------------------------------- one thing at a time, for a newcomer

let pushed = 0, byHand = false, noticed = '';
const chain = { b757: ['spitfire', 'Now a Spitfire', 'a Merlin: fuel as it fires'], spitfire: ['f104', 'Now a Starfighter', 'a J79: fuel at a tenth of full speed'] };
function notice(text) {
  noticed = text;
  setTimeout(() => { if (noticed === text) noticed = ''; }, 12000);
}
function next(text, button, action) {
  const box = $('next');
  box.hidden = !text;
  // While there is nothing to do, the coach leaves the floor to the guide.
  $('coach').toggleAttribute('data-led', Boolean(text) && !state.tone && !state.needySays && state.phase !== Phase.starting);
  if (!text) return;
  saying(box.firstChild, text);
  box.lastChild.hidden = !button;
  if (button) say(box.lastChild, button), box.lastChild.onclick = e => (action(), hand(e, 'starter'));
}
function lead(s) {
  const a = fleet[index], stopping = s.engines.some(e => e.phase === Phase.stopping);
  const now = performance.now(), since = Math.min(0.2, (now - applied) / 1000);
  applied = now;
  if (s.lever > 0.75 && s.running && mode === 'playing') pushed += since;
  if (s.phase === Phase.starting && !s.crew) byHand = true;
  if (noticed) return next(noticed);
  if (mode !== 'playing' || s.busy) return next('');
  if (s.view === 'flyby') return next(s.along < 0 ? `Here it comes, at ${Math.round(3.6 * a.speed)}\u00a0km/h. The note drops as it passes.` : 'There it goes. It will be back.', 'Back to the ramp', () => look(0));
  if (byHand && s.phase === Phase.running && chain[a.id] && s.lever < 0.05) {
    const [id, button, text] = chain[a.id];
    return next(`That start was yours. ${s.running < s.count ? 'Next one, or' : 'Now'} ${text}.`, button, () => choose(fleet.findIndex(f => f.id === id), true));
  }
  if (byHand && s.phase === Phase.running && !chain[a.id] && s.lever < 0.05) return next('That start was yours. Now stand under it.', 'Hear a fly-by', () => look(1));
  // Jets idle some 15 dB below full power. Whoever turns the volume up now regrets it later.
  if (s.running === s.count && pushed === 0) return next(`${a.kind === 'pulse' ? '' : 'Idle is quiet. Leave the volume alone, and '}slide the power lever to full.`.replace(/^s/, 'S'));
  const buzzes = a.id === 'b757' && s.lever > 0.75;
  if (s.running && buzzes && s.turns < 60) return next('Wait for it. The whine is about to turn into a growl.');
  if (s.running && buzzes && pushed < 14) return next(`There it is, the buzz: about ${5 * Math.round(s.turns / 5)} growls a second.`);
  if (s.running && pushed > 4 && !byHand) {
    return next(`Now shut ${s.count > 1 ? 'them down, and start one' : 'it down, and start it'} by hand.`, 'Shut down', () => { setLever(0), send('crew'); });
  }
  if (stopping && !s.running) return next('Listen to it run down, or get on with it.', 'Skip to a cold engine', () => send('restart', 0));
  next('');
}

// ------------------------------------------------------------------------ spectrum

function drawSpectrum() {
  const canvas = $('spectrum'), sharp = Math.min(2, devicePixelRatio || 1);
  const w = Math.round(canvas.clientWidth * sharp), h = Math.round(canvas.clientHeight * sharp);
  if (!w || !h) return;
  if (canvas.width !== w || canvas.height !== h) canvas.width = w, canvas.height = h;
  const c = canvas.getContext('2d'), style = getComputedStyle(canvas);
  const ink = style.color, line = style.borderBottomColor, foot = 24 * sharp;
  c.clearRect(0, 0, w, h);
  const x = hz => w * Math.log2(hz / 25) / 9;
  c.fillStyle = ink;
  c.beginPath(), c.moveTo(0, h - foot);
  bands.forEach((b, i) => c.lineTo(w * i / (bands.length - 1), (h - foot) * (1 - 0.92 * b)));
  c.lineTo(w, h - foot), c.fill();
  c.fillRect(0, h - foot, w, 2 * sharp);
  c.font = `${13 * sharp}px ${style.fontFamily}`, c.textBaseline = 'bottom', c.textAlign = 'center';
  const narrow = w < 450 * sharp;
  for (let hz = 50; hz <= 6400; hz *= narrow ? 4 : 2) c.fillText(hz < 1000 ? hz : `${hz / 1000}k${hz === (narrow ? 3200 : 6400) ? ' Hz' : ''}`, x(hz), h);

  const a = fleet[index], turns = state ? state.turns : 0, marks = [];
  if (a.kind === 'pulse') marks.push([turns, 'the pulse']);
  else {
    marks.push([turns, a.blades ? 'one turn' : '']);
    marks.push([turns * a.blades, a.kind === 'fan' || a.kind === 'jet' ? `${a.blades} fan blades` : `${a.blades} propeller blades`.replace('propeller', a.kind === 'rotor' ? 'rotor' : 'propeller')]);
  }
  const heard = marks.filter(([hz]) => hz > 25 && hz < 12000);
  c.fillStyle = line;
  for (const [hz] of heard) c.fillRect(x(hz) - sharp, 0, 2 * sharp, h - foot);
  const hertz = hz => hz < 1000 ? `${Math.round(hz)} Hz` : `${(hz / 1000).toFixed(2)} kHz`;
  say($('lines'), heard.length ? `The mark${heard.length > 1 ? 's' : ''}: ${heard.map(([hz, name]) => `${name} at ${hertz(hz)}`).join(', ')}.` : 'What you hear, low notes on the left.');
}

// ------------------------------------------------------------------------ controls

const playing = action => (...args) => mode === 'playing' ? action(...args) : go();  // the first touch of anything brings the sound

function setGrip(t) {
  const lever = $('lever');
  lever.value = 100 * t;
  lever.setAttribute('aria-valuetext', `${Math.round(100 * t)} percent`);
  $('track').style.setProperty('--at', t);
  say($('power'), `${Math.round(100 * t)}`);
}
function setLever(t) {
  t = clamp(t, 0, 1);
  setGrip(t);
  send('lever', t);
}
const leverNow = () => Number($('lever').value) / 100;

const track = $('track');
const follow = e => {
  const box = track.getBoundingClientRect(), half = $('grip').offsetWidth / 2;
  setLever((e.clientX - box.left - half) / (box.width - 2 * half));
};
track.addEventListener('pointerdown', e => {
  if (e.button) return;
  dragging = true;
  try { track.setPointerCapture(e.pointerId); } catch {}
  follow(e);
});
track.addEventListener('pointermove', e => { if (dragging) follow(e); });
for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) track.addEventListener(type, e => {
  if (!dragging) return;
  dragging = false;
  if (type === 'pointerup' && mode !== 'playing') go();
});
$('lever').addEventListener('input', () => setLever(leverNow()));

function choose(i, cold = false) {
  index = (i + fleet.length) % fleet.length;
  state = null, selected = 0, reheat = false, pushed = 0, byHand = false, noticed = '';
  order(index, cold);
  soon();
  clearTimeout(naming);  // browsers have a limit to how often an address may change
  // The whole address, because in a frame made from text a mere '#id' belongs to the page around it, and would load that.
  naming = setTimeout(() => { if (fromHash() !== index) try { location.replace(location.href.replace(/#.*|$/, '#' + fleet[index].id)); } catch {} }, 300);
}
let naming = 0;
addEventListener('hashchange', () => { if (fromHash() >= 0 && fromHash() !== index) choose(fromHash()); });
function select(i) { selected = i, send('select_engine', i); }
function look(which) { view = which, send('view', which); if (mode !== 'playing') go(); }

const starter = playing(() => send('starter', selected));
const fuel = playing(() => send('fuel', selected));
let crewCalled = -1e4;
const crew = playing(() => {  // twice in a row counts once, or the second would send them home
  const now = performance.now();
  if (now - crewCalled > 800) send('crew');
  crewCalled = now;
});
const special = playing(() => { if (fleet[index].special) reheat = !reheat, send('special', reheat ? 1 : 0); });
const mutes = [false, false, false, false, false];
function mute(k) {
  mutes[k] = !mutes[k];
  $('stems').children[k].setAttribute('aria-pressed', !mutes[k]);
  send('mute', [k, mutes[k]]);
}

// Whoever presses these with a key finds the focus where the next move is.
const hand = (e, id) => { if (!e.detail) $(id).focus({ preventScroll: true }); };
$('go').onclick = e => (go(), hand(e, 'lever'));
$('stop').onclick = e => (halt(), hand(e, 'go'));
$('starter').onclick = starter, $('fuel').onclick = fuel, $('crew').onclick = crew, $('special').onclick = special;
$('before').onclick = () => choose(index - 1), $('after').onclick = () => choose(index + 1);
$('all').onclick = e => {
  $('apron').scrollIntoView({ behavior: calm.matches ? 'auto' : 'smooth' });
  if (!e.detail) document.querySelector('#families [aria-current]').focus({ preventScroll: true });
};
[...$('views').children].forEach(b => b.onclick = () => look(Number(b.dataset.view)));
$('another').onclick = () => {
  send('seed', ++seed);
  say($('serial'), `No two engines leave the factory quite alike. This is number ${seed}.`);
  say($('another'), `Roll out number ${seed + 1}`);
};
$('stems').append(...['Propeller', 'Exhaust', 'Inlet', 'Jet', 'Mechanical'].map((name, k) => {
  const b = make('button', { ariaKeyShortcuts: 'PEIJM'[k] }, name, make('kbd', { textContent: 'peijm'[k], ariaHidden: true }));
  b.setAttribute('aria-pressed', true);
  b.onclick = () => mute(k);
  return b;
}));
// A button that was clicked lets go of the keyboard, so that space stays the starter.
document.addEventListener('click', e => { if (e.detail > 0 && e.target.closest('button')) document.activeElement.blur(); });

for (const family of new Set(fleet.map(a => a.family))) {
  const members = fleet.flatMap((a, i) => a.family === family ? [i] : []);
  $('families').append(make('div', {}, make('h3', { textContent: family }), make('ul', {}, ...members.map(i => {
    const b = make('button', {}, make('b', { textContent: fleet[i].mark }), make('span', { textContent: fleet[i].name }));
    b.dataset.index = i;
    b.onclick = () => (choose(i), scrollTo({ top: 0, behavior: calm.matches ? 'auto' : 'smooth' }));
    return make('li', {}, b);
  }))));
}

// The keys of the native cockpit.
$('keys').append(...[['space', 'starter'], ['f', 'fuel; also shuts a running engine down'], ['a', 'crew starts all engines, or stops them'], ['n', 'next engine'], ['up, down', 'power lever'], ['1 to 9, 0', 'idle to nearly full, full'], ['left, right', 'another aircraft'], ['v', 'listen from somewhere else'], ['x', 'reheat, or the blip switch'], ['p e i j m', 'propeller, exhaust, inlet, jet, mechanical'], ['q', 'stop the sound']]
  .map(([key, what]) => make('div', {}, make('dt', { textContent: key }), make('dd', { textContent: what }))));
addEventListener('keydown', e => {
  if (e.ctrlKey || e.metaKey || e.altKey) return;
  const at = e.target, key = e.key.length === 1 ? e.key.toLowerCase() : e.key;
  if (at.id === 'volume' && /^Arrow|Home|End|Page/.test(key)) return;
  if (at.tagName === 'BUTTON' && (key === ' ' || key === 'Enter')) return;
  const lever = at.id === 'lever';
  const once = action => { if (!e.repeat) action(); };  // held down, a switch is one press
  const stemKey = 'peijm'.indexOf(key);
  if (key === 'ArrowUp' || key === 'w' || (lever && key === 'ArrowRight')) setLever(leverNow() + 0.04);
  else if (key === 'ArrowDown' || key === 's' || (lever && key === 'ArrowLeft')) setLever(leverNow() - 0.04);
  else if (/^[0-9]$/.test(key)) setLever(key === '0' ? 1 : (key - 1) / 9);
  else if (key === ' ') once(starter);
  else if (key === 'Enter' && mode !== 'playing') once(go);
  else if (key === 'f') once(fuel);
  else if (key === 'a') once(crew);
  else if (key === 'n') once(() => select((selected + 1) % (state ? state.count : 1)));
  else if (key === 'x') once(special);
  else if (key === 'v') once(() => look([2, 0, 1][view]));
  else if (key === 'ArrowRight') choose(index + 1);
  else if (key === 'ArrowLeft') choose(index - 1);
  else if (key === 'q' || key === 'Escape') once(() => halt());
  else if (stemKey >= 0) once(() => mute(stemKey));
  else return;
  e.preventDefault();
});

show();
setMode('fresh');
ready = startEngines();
ready.catch(broken);
}

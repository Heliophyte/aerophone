// Runs the engines ahead of time and sends the sound on in small blocks. Empty
// blocks come back from whoever plays them, so the number of blocks in the round
// is the slack: about a tenth of a second to begin with, more once it ran dry.
//
// The page hands this function to a Worker. Where it is not allowed one, it calls
// it directly and pays for the engines on its own thread.
function engineHost(tell) {
  let engine = null;     // the exports of bridge.cpp
  let player = null;     // where full blocks go
  let empty = [];
  let blocks = 0, most = 0, frames = 0, rate = 48000;
  let flowing = false, touch = 0;
  let spent = 0, played = 0, load = 0;  // seconds of work, seconds of sound, their ratio
  let behind = 0, told = false;         // seconds the engines have fallen behind in all, and whether the page knows
  let untold = 0, obeyed = 0;

  const text = at => {
    const memory = new Uint8Array(engine.memory.buffer);
    return new TextDecoder().decode(memory.slice(at, memory.indexOf(0, at)));
  };

  function report() {
    const at = engine.spectrum();
    tell({ state: text(engine.state(touch)), load, blocks, obeyed, bands: new Float32Array(engine.memory.buffer, at, engine.bands()).slice() });
    untold = 0;
  }

  // Fills every block at hand, but stops now and then to hear if there are orders.
  const again = new MessageChannel();
  let going = false;
  again.port1.onmessage = () => (going = false, fromPlayer({ data: 'go on' }));
  function pump() {
    const until = performance.now() + 30;
    while (flowing && player && empty.length) {
      if (performance.now() > until) {
        if (!going) going = true, again.port2.postMessage(0);
        break;
      }
      const building = engine.building();
      if (building) player.postMessage('rest');  // a silence we know of, which the player must not take for a hitch
      const block = empty.pop(), began = performance.now();
      const at = engine.render(frames);
      new Float32Array(block).set(new Float32Array(engine.memory.buffer, at, 2 * frames));
      if (!building) measure((performance.now() - began) / 1000);
      player.postMessage(block, [block]);
      untold += frames / rate;
      if (building) startOver(), report();  // another load from here on
    }
    if (untold > 0.035) report();
  }

  // Clocks in browsers are blunt on purpose, hence the long average. A hitch can take
  // a third of a second and be made good. Whoever is further behind than that will not
  // catch up, however many blocks go round.
  function measure(seconds) {
    const sound = frames / rate;
    spent += seconds, played += sound, behind = Math.max(0, behind + seconds - 0.95 * sound);
    if (behind > 0.6 && spent > 0.95 * played && !told) told = true, tell({ slow: spent / played });
    if (played > 0.5) load = spent / played, spent = played = 0;
  }

  const startOver = () => { spent = played = behind = 0, told = false; };

  function fromPlayer({ data }) {
    try {
      take(data);
    } catch (error) {
      tell({ failed: String(error) });
    }
  }
  function take(data) {
    if (data instanceof ArrayBuffer) {
      if (data.byteLength === 8 * frames) empty.push(data);
      pump();
    } else if (data === 'go on') {
      pump();
    } else if (data === 'here') {
      tell({ here: true });
    } else if (data === 'dry' && blocks < most) {
      for (let i = 0; i < 4; ++i, ++blocks) empty.push(new ArrayBuffer(8 * frames));
    }
  }

  const orders = {
    async load({ code, references, aircraft }) {
      const { instance } = await WebAssembly.instantiate(code, { env: { emscripten_notify_memory_growth() {} } });
      engine = instance.exports;
      engine._initialize();
      references.forEach((views, i) => views.forEach((pascals, v) => engine.know(i, v, pascals)));
      engine.begin(aircraft, 1);
      tell({ ready: true });
      report();
    },
    play(port) { player = port; port.onmessage = fromPlayer; },
    round(order) {  // how many blocks of how many frames go round, at which rate
      ({ blocks, most, frames, rate } = order);
      engine.rate(rate);
      empty = Array.from({ length: blocks }, () => new ArrayBuffer(8 * frames));
    },
    flow(on) { flowing = on, startOver(), pump(); },
    touch(on) { touch = on ? 1 : 0; },
  };

  async function obey([name, value]) {
    ++obeyed;  // the page counts, too, and so knows whether an answer is older than its last order
    try {
      if (orders[name]) return await orders[name](value);
      engine[name](...[value].flat());  // the rest are controls, by the names bridge.cpp gives them
      if (!flowing) engine.hurry();
      report();
    } catch (error) {
      tell({ failed: String(error) });
    }
  }
  let done = Promise.resolve();
  return ({ data }) => { done = done.then(() => obey(data)); };  // in order, whatever takes its time
}

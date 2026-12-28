// Builds dist/index.html, the whole browser version in one file:
//   source /path/to/emsdk/emsdk_env.sh && node web/build.mjs [https://the.site/where/it/goes/ [options]]
// Emscripten turns the engines and bridge.cpp into WebAssembly. The facts about
// the aircraft and their reference levels are then asked of the result, so that
// the page has them at once. With an address, the page also says where it lives and which
// picture stands for it where a link to it is shared; that picture and the licences then lie beside it.
//   --by "Name: what they do"   signs the page, with a link to the front page of that site
//   --cloudflare TOKEN          has Cloudflare Web Analytics count the visits, and says so at the bottom of the page
import { execFileSync } from 'node:child_process';
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';

const { values: { by, cloudflare }, positionals: [where, ...lost] } = parseArgs({ allowPositionals: true, options: { by: { type: 'string' }, cloudflare: { type: 'string' } } });
if (lost.length) throw new Error(`what is "${lost[0]}"? A name with spaces needs quotes around it`);
if ((by ?? cloudflare) !== undefined && !where) throw new Error('--by and --cloudflare need the address of the page before them');
if (cloudflare !== undefined && !/^[0-9a-f]{32}$/.test(cloudflare)) throw new Error('the token of Cloudflare Web Analytics has 32 characters, 0 to 9 and a to f');
const [, name, trade] = by?.match(/^\s*([^:\n]*[^:\s])\s*(?::\s*(\S.*?)?\s*)?$/) || [];
if (by !== undefined && !name) throw new Error('--by wants a name, or "Name: what they do"');
if (name?.length > 25) throw new Error('--by: more than 25 letters of name leave no room for the volume on a phone');

const here = dirname(fileURLToPath(import.meta.url));
const at = (...path) => join(here, ...path);
const read = name => readFileSync(at(name), 'utf8');

const units = ['catalog', 'coach', 'core_start', 'fan_noise', 'helicopter', 'jet_noise', 'piston', 'propeller', 'pulsejet', 'scene', 'spectrum', 'turbine'];
mkdirSync(at('dist'), { recursive: true });
const wasm = at('dist', 'engine.wasm');
execFileSync(process.platform === 'win32' ? 'em++.bat' : 'em++', [
  '-std=c++20', '-O3', '-msimd128', '-Wall', '-Wextra', '-I', at('..', 'src'),
  at('bridge.cpp'), ...units.map(u => at('..', 'src', u + '.cpp')),
  '-sSTANDALONE_WASM', '--no-entry', '-sALLOW_MEMORY_GROWTH', '-o', wasm,
], { stdio: 'inherit' });

const code = readFileSync(wasm);
rmSync(wasm);
const { instance: { exports: engine } } = await WebAssembly.instantiate(code, { env: { emscripten_notify_memory_growth() {} } });
engine._initialize();
const text = from => {
  const memory = new Uint8Array(engine.memory.buffer);
  return new TextDecoder().decode(memory.slice(from, memory.indexOf(0, from)));
};
const aircraft = JSON.parse(text(engine.describe()));
const references = aircraft.map((_, i) => [0, 1, 2].map(view => Number(engine.reference(i, view).toPrecision(9))));

// A function as the replacement, because `$&` and its kind are special in a string.
const put = (page, mark, content) => {
  if (!page.includes(mark)) throw new Error(`index.html has no ${mark}`);
  return page.replace(mark, () => content);
};
const escaped = value => JSON.stringify(value).replaceAll('<', '\\u003c');
const address = where && new URL(where.replace(/\/?$/, '/')).href;
const html = value => value.replace(/[&"<>]/g, c => `&#${c.charCodeAt()};`);
const abroad = address ? [
  `<link rel="canonical" href="${html(address)}">`,
  ...Object.entries({
    type: 'website', url: address, title: 'Aerophone: the sound of 25 aircraft engines',
    description: 'Start them, open them up, stand under a fly-by. Worked out live in your browser, no recordings.',
    image: address + 'preview.png', 'image:width': '1200', 'image:height': '630', 'image:alt': 'The front of a Boeing 757 engine beside the name Aerophone',
  }).map(([name, value]) => `<meta property="og:${name}" content="${html(value)}">`),
  '<meta name="twitter:card" content="summary_large_image">',
].join('\n') : '';
const face = (family, weight, file) => `@font-face { font-family: "${family}"; font-weight: ${weight}; font-display: block; src: url(data:font/woff2;base64,${readFileSync(at('fonts', file)).toString('base64')}) format("woff2"); }`;
let page = put(read('index.html'), '<!-- address -->\n', abroad && abroad + '\n');
const home = name && `<a href="${html(new URL('/', address).href)}">${html(name)}</a>`;
const lines = [
  home && `  <p>Aerophone is made by ${home}${trade ? `, ${html(trade)}` : ''}.</p>`,
  cloudflare && '  <p>Visits are counted with Cloudflare Web Analytics, which sets no cookies.</p>',
].filter(Boolean);
page = put(page, '<!-- by -->\n', home ? `    <p class="by">by ${home}</p>\n` : '');
page = put(page, '<!-- maker -->\n', lines.map(line => line + '\n').join(''));
// One visit is one page view: the address changes with every aircraft, and would be counted each time without "spa": false.
page = put(page, '<!-- counter -->\n', cloudflare ? `<script type="module" src="https://static.cloudflareinsights.com/beacon.min.js" data-cf-beacon='{"token": "${cloudflare}", "spa": false}'></script>\n` : '');
page = put(page, '/* fonts */', [
  face('B612', 400, 'b612-400.woff2'), face('B612', 700, 'b612-700.woff2'),
  face('Big Shoulders Stencil', '700 900', 'big-shoulders-stencil.woff2'), face('Big Shoulders', '700 900', 'big-shoulders-4.woff2').replace('; }', '; unicode-range: U+34; }'),
].join('\n'));
page = put(page, '/* page.css */', read('page.css'));
page = put(page, '/* data */', `const fleet = ${escaped(aircraft)};\nconst references = ${escaped(references)};\nconst engineBytes = '${code.toString('base64')}';`);
for (const script of ['worker.js', 'worklet.js', 'render.js', ...['fans', 'jets', 'props', 'radials'].map(family => `models-${family}.js`), 'picture.js', 'page.js']) page = put(page, `/* ${script} */`, read(script));
writeFileSync(at('dist', 'index.html'), page);
for (const name of ['preview.png', 'licenses.txt']) rmSync(at('dist', name), { force: true });
if (address) {
  copyFileSync(at('preview.png'), at('dist', 'preview.png'));
  const parts = [
    ['The page, its engines and preview.png', '../LICENSE'], ['The lettering B612, a part of the original font', 'fonts/OFL-B612.txt'],
    ['The lettering Big Shoulders and Big Shoulders Stencil, parts of the original fonts', 'fonts/OFL-Big-Shoulders.txt'], ['musl, the C library compiled into the engines', 'musl-license.txt'],
  ].map(([what, file]) => `${what}\n${'='.repeat(what.length)}\n\n${read(file).trim()}\n`);
  writeFileSync(at('dist', 'licenses.txt'), 'Aerophone: the licences of what is in this folder\n\n\n' + parts.join('\n\n').replace(/\r/g, ''));
}
console.log(`dist/index.html: ${Math.round(page.length / 1024)} KB, of which engines ${Math.round(code.length / 1024 * 4 / 3)} KB`);

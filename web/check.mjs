// node check.mjs https://the.site/aerophone/ [folder]: fetches the deployed page as a visitor's browser would and says, a line
// for each check, what is right and what to do about the rest. Ends with 1 if anything is WRONG; what is only slower or less handy
// than it could be is a "note". Node 18 or newer, nothing else.
// The folder holds the files that were to be put there: "aerophone" beside this file, unless told otherwise.
import { createHash } from 'node:crypto';
import { existsSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { gzipSync } from 'node:zlib';

const [, , given, folder = fileURLToPath(new URL('aerophone', import.meta.url))] = process.argv;
if (!/^https?:\/\/./.test(given || '')) console.error('node check.mjs https://the.site/aerophone/ [folder]'), process.exit(2);
const start = new URL(given.replace(/[?#].*/, '').replace(/index\.html$/, '').replace(/\/*$/, '/')), bare = start.href.slice(0, -1);
const own = name => existsSync(join(folder, name)) ? readFileSync(join(folder, name)) : null;
const sum = bytes => createHash('sha256').update(bytes).digest();
const browser = { accept: 'text/html,application/xhtml+xml,image/png,*/*;q=0.8', 'accept-language': 'en', 'accept-encoding': 'gzip, deflate, br', 'user-agent': 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36' };

let wrong = 0;
const check = (what, fault, remark, word = 'WRONG') => { if (fault && word === 'WRONG') ++wrong; console.log(`${fault ? word : 'ok   '}  ${what}${fault || remark ? `: ${fault || remark}` : ''}`); };
const note = (what, fault, remark) => check(what, fault, remark, 'note ');
const end = async () => { console.log(wrong ? `\n${wrong} to put right` : '\nall well, as far as this can tell: now listen to it in a browser'); await new Promise(done => process.stdout.write('', done)); process.exit(wrong ? 1 : 0); };

// Follows redirects by hand, because where they lead is half of the story.
async function get(address) {
  const way = [];
  try {
    for (let url = new URL(address); way.length < 10;) {
      way.push(url.href);
      const r = await fetch(url, { redirect: 'manual', headers: browser, signal: AbortSignal.timeout(30000) }), to = r.headers.get('location');
      if (r.status < 300 || r.status > 399 || !to) return { url, way, status: r.status, headers: r.headers, bytes: Buffer.from(await r.arrayBuffer()) };
      url = new URL(to, url);
    }
    return { way, trouble: `redirects without end, ${way.slice(-2).join(' and ')}` };
  } catch (e) {
    return { way, trouble: `no answer from ${way.at(-1)} (${e.cause?.code || e.cause?.message || e.message})` };
  }
}
const ours = r => r.bytes?.includes('const engineBytes');
const titled = r => String(r.bytes).match(/<title[^>]*>([^<]*)/i)?.[1].trim() || 'without a title';
const guarded = r => r.headers.has('cf-mitigated') || /^(403|429)$/.test(r.status) || /^(one|just a) moment\b/i.test(titled(r));
const mine = own('index.html');
const begun = r => r.status === 200 && r.bytes.length < 1e5 && (!r.bytes.length || mine?.subarray(0, r.bytes.length).equals(r.bytes));
const missing = r => r.trouble || (begun(r) ? `only its first ${r.bytes.length} bytes are there: upload it again, as a binary file` : '') || (guarded(r) ? `status ${r.status}: the site keeps this program out, a password or a guard against robots perhaps; look with a browser` : r.status === 404 ? 'status 404, nothing there: is the folder in what the site publishes, and does the site hand on this address?' : r.status !== 200 ? `status ${r.status}` : `another page came, "${titled(r)}": the site answers this address itself instead of sending the file`);

// ------------------------------------------------------------ is it there, and is it all of it

const page = await get(start), text = String(page.bytes || '');
check('the page is there', ours(page) && page.status === 200 ? '' : missing(page), page.way.slice(1).length && `by way of ${page.way.slice(1).join(', ')}`);
if (!ours(page)) await end();
check('it comes over https', page.url.protocol !== 'https:' && 'without https browsers warn of it, and the sound takes a rougher way: switch https on for the site');
if (!start.port && page.url.protocol === 'https:') {
  const plain = await get(start.href.replace(/^https?/, 'http'));
  check('http leads to https', plain.url?.protocol === 'http:' && `${plain.url} stays on http: redirect it to https (301 or 308)`, plain.trouble && 'nobody answers on plain http, which is fine');
}
const without = await get(bare);
check('it opens without the slash at the end, too', ours(without) ? '' : `${bare} gives ${missing(without)}. Redirect it to ${start}`);
const asked = await get(`${start}?utm_source=check`);
check('it opens with a query behind it', ours(asked) ? '' : `${start}?utm_source=check gives ${missing(asked)}. Links in newsletters look like that`);

// What has happened to the page on its way, judged by its lines.
function change(was, is) {
  const [a, b] = [was, is].map(s => new Set(s.split('\n'))), fresh = [...b].filter(l => !a.has(l)), gone = [...a].filter(l => !b.has(l)), odd = /\u00c2[\u0080-\u00bf]|\u00c3[\u0080-\u00bf]|\u00e2\u20ac/;
  if (is.replace(/^\ufeff/, '').replace(/\r\n/g, '\n') === was) return 'only the line ends or a mark at its beginning differ: it will work, but upload it as a binary file';
  if (/rocket-loader|<script[^>]* type="?[0-9a-f]{8,}-/.test(is)) return 'something defers its scripts (Rocket Loader at Cloudflare): switch that off for this address';
  if (was.startsWith(is.slice(0, 5000)) && was.startsWith(is)) return `it breaks off after ${is.length} of ${was.length} characters: upload it again`;
  if (is.includes('\ufffd') || odd.test(is) && !odd.test(was)) return 'its characters were converted: it is UTF-8 and has to stay so';
  if (gone.every(l => fresh.some(f => f.includes(l)))) { const f = fresh.find(l => l) || '', l = gone.find(l => l && f.includes(l)) ?? ''; return `something was put into it, "${f.replace(l, '').trim().slice(0, 90)}": keep that out of this page, or make sure that everything still works`; }
  if (is.length < was.length && !/<!--/.test(is)) return 'it was minified or its comments were taken out, licence of the lettering included: exempt this file from that';
  return 'another version of the page, or something rewrote it: upload it again and empty the cache of the site';
}
if (!mine) check('it arrived unchanged', `cannot tell, there is no index.html in ${folder}: give that folder as the second argument`);
else if (sum(mine).equals(sum(page.bytes))) check('it arrived unchanged', '', `${mine.length} bytes, sha-256 ${sum(mine).toString('hex').slice(0, 12)}…`);
else {
  const fresh = await get(`${start}?fresh=${Date.now()}`), stale = fresh.bytes && sum(mine).equals(sum(fresh.bytes));
  check('it arrived unchanged', stale ? 'an old copy sits in a cache: empty the cache of the site (the CDN) for this address' : change(String(mine), text));
}

// ------------------------------------------------------------------------ what the server says

const said = name => page.headers.get(name) || '', type = said('content-type'), charset = type.match(/charset="?([\w-]+)/i)?.[1];
check('it is sent as a page', !/^text\/html\b/i.test(type) ? `content-type is "${type || 'missing'}", so browsers show its text or save it: send text/html; charset=utf-8` : charset && !/^utf-?8$/i.test(charset) ? `content-type says ${charset}: make that charset=utf-8` : /^attachment/i.test(said('content-disposition')) && 'content-disposition makes browsers save it: take that header away', charset ? type : `${type}, and the page says itself that it is UTF-8`);
note('it is compressed', !/\b(gzip|br|zstd|deflate)\b/.test(said('content-encoding')) && `${Math.round(page.bytes.length / 1024)} KB travel where ${Math.round(gzipSync(page.bytes).length / 1024)} would do: switch on gzip or brotli for text/html`, said('content-encoding'));
const age = /no-cache|no-store/.test(said('cache-control')) ? 0 : Number(said('cache-control').match(/\bmax-age=(\d+)/)?.[1] || 0);
note('a new version will get through', age > 86400 && `browsers keep this copy for ${Math.round(age / 86400)} days, whatever is put there later (cache-control: ${said('cache-control')}): an hour is enough for this address`);

// Every policy has a say, those in the page included. For each part of the page: which rule is in charge of it, and does that let it be?
const policies = [...said('content-security-policy').split(','), ...[...text.matchAll(/<meta[^>]+http-equiv="?content-security-policy"?[^>]*?content="([^"]*)"/gi)].map(m => m[1].replace(/&#39;|&#x27;|&apos;/g, "'"))]
  .map(p => new Map(p.split(';').map(rule => rule.trim().split(/\s+/)).filter(([name]) => name).reverse().map(([name, ...values]) => [name.toLowerCase(), values]))).filter(p => p.size);
const blocks = tag => [...text.matchAll(new RegExp(`<${tag}>([^]*?)</${tag}>`, 'g'))].map(m => `'sha256-${sum(m[1]).toString('base64')}'`);
const inline = (tag, rule) => blocks(tag).every(hash => rule.includes(hash)) || rule.includes("'unsafe-inline'") && !rule.some(v => /^'(nonce-|sha\d+-|strict-dynamic')/.test(v));
const has = (...values) => rule => values.some(v => rule.includes(v)), script = ['script-src', 'default-src'], style = ['style-src-elem', 'style-src', 'default-src'];
const parts = [
  ['its scripts may run', ['script-src-elem', ...script], rule => inline('script', rule), "nothing on the page works. It needs script-src 'unsafe-inline', without a nonce or a hash beside it"],
  ['its engines may run', script, has("'wasm-unsafe-eval'", "'unsafe-eval'"), "the page says it is grounded. It needs script-src 'wasm-unsafe-eval'"],
  ['its looks are allowed', style, rule => inline('style', rule), "the page is bare text. It needs style-src 'unsafe-inline'"],
  ['its lettering is allowed', ['font-src', 'default-src'], has('data:'), 'it shows in the letters of the device. It needs font-src data:'],
  ['its engines get a thread of their own', ['worker-src', 'child-src', ...script], has('blob:', 'data:', "'strict-dynamic'"), 'it plays, but falters sooner and stops in the background. It needs worker-src blob:'],
  ['its sound gets the best way out', ['script-src-elem', ...script], has('blob:', 'data:', "'strict-dynamic'"), 'it plays, with more delay. It needs script-src blob:'],
];
for (const [what, rules, fine, then] of parts) {
  const bad = policies.map(p => rules.find(name => p.has(name)) && [rules.find(name => p.has(name)), p]).find(found => found && !fine(found[1].get(found[0])));
  check(what, bad && `the site's Content-Security-Policy says "${bad[0]} ${bad[1].get(bad[0]).join(' ').slice(0, 120)}", so ${then}`);
}
const bound = policies.find(p => p.has('sandbox') && !p.get('sandbox').includes('allow-scripts')), typed = policies.some(p => p.has('require-trusted-types-for'));
if (bound || typed) check('no other rule of the policy is in its way', bound ? 'sandbox without allow-scripts: nothing on the page works' : 'require-trusted-types-for takes the thread of its own from the engines: leave it out for this address');
check('its sound is allowed', '', /\bautoplay=\(\)/.test(said('permissions-policy')) && 'autoplay=() is no trouble here, because nothing sounds before the first press');

// The counter is no part of the page's own work: without it everything plays, and nobody knows that anybody came.
if (/static\.cloudflareinsights\.com\/beacon/.test(mine || text)) {
  // 'strict-dynamic' makes browsers pass over every host in the rule; a wildcard covers what lies below a name, but not the name itself.
  const lets = (rule, host) => rule.some(v => { const [, name, path] = v.toLowerCase().match(/^(?:https?:\/\/)?([^/:]+)(?::(?:443|\*))?(\/.*)?$/) || []; return /^https?:$/i.test(v) || (name === '*' || name === host || name?.startsWith('*.') && host.endsWith(name.slice(1))) && /^(\/|\/beacon\.min\.js|\/cdn-cgi\/|\/cdn-cgi\/rum)?$/.test(path || ''); });
  const open = (host, rules) => policies.every(p => { const name = rules.find(name => p.has(name)); return !name || lets(p.get(name), host) && !(rules.includes('script-src') && p.get(name).includes("'strict-dynamic'")); });
  note('its visits can be counted', !(open('static.cloudflareinsights.com', ['script-src-elem', ...script]) && open('cloudflareinsights.com', ['connect-src', 'default-src'])) && "the site's Content-Security-Policy keeps the counter out: it needs https://static.cloudflareinsights.com in script-src and https://cloudflareinsights.com in connect-src", 'Cloudflare Web Analytics; whether they are shows its dashboard');
}

// ------------------------------------------------------------------- what others get to see of it

const head = text.slice(0, text.search(/<body\b|<\/style>/i)), tag = (pattern, value) => head.match(new RegExp(`<[^>]*${pattern}[^>]*>`, 'i'))?.[0].match(new RegExp(`\\b${value}="?([^"\\s>]+)`, 'i'))?.[1] || '';
const named = { canonical: tag('rel="?canonical', 'href'), 'og:url': tag('"?og:url', 'content') }, same = (a, b) => [a, b].map(s => s.replace(/^https?:|\/$/g, '')).reduce((a, b) => a === b);
for (const [name, address] of Object.entries(named)) check(`${name} says where it is`, !same(address, page.url.origin + page.url.pathname) && `it says ${address || 'nothing'}, but the page is at ${page.url.origin + page.url.pathname}: put it there, or have the page built for this address`);
const image = tag('"?og:image"?\\s', 'content'), picture = image ? await get(new URL(image, page.url)) : { trouble: 'the page names none (og:image)' }, b = picture.bytes || Buffer.alloc(0), size = b.length > 24 && b.subarray(1, 4).equals(Buffer.from('PNG')) ? `${b.readUInt32BE(16)} x ${b.readUInt32BE(20)}` : '';
check('the picture for shared links is there', picture.trouble || (picture.status !== 200 ? `status ${picture.status} for ${image}: preview.png belongs beside index.html` : !/^image\/png\b/.test(picture.headers.get('content-type')) ? `${image} is sent as "${picture.headers.get('content-type')}" instead of image/png` : size !== '1200 x 630' && `${image} is ${size || 'no PNG'} instead of 1200 x 630`), size);
// What lies beside the page has to have arrived whole, too.
for (const name of ['preview.png', 'licenses.txt']) {
  const there = own(name), r = there && await get(new URL(name, start));
  if (there) check(`${name} arrived unchanged`, r.trouble || (guarded(r) ? `status ${r.status}: the site keeps this program out` : r.status !== 200 ? `status ${r.status}: it belongs beside index.html` : !there.equals(r.bytes) && `it differs from the one in ${folder}, ${r.bytes.length} bytes instead of ${there.length}: upload it again, as a binary file`));
}
const robots = said('x-robots-tag') + ' ' + tag('name="?robots', 'content');
check('search engines may list it', /\b(noindex|none)\b/i.test(robots) && `the site says "${robots.trim()}": take that away for this address once it is meant to be found`);
await end();

// node check-test.mjs [folder]: proves check.mjs. Serves the package's page once well and once with each fault, over a server on this
// machine that stands in for the page's own address, and looks whether check.mjs complains of that fault and of nothing else. Node 18.18 or newer.
import http from 'node:http';
import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { brotliCompressSync, gzipSync } from 'node:zlib';

const here = name => fileURLToPath(new URL(name, import.meta.url)), folder = process.argv[2] || here('aerophone');
const page = readFileSync(join(folder, 'index.html'), 'utf8'), png = readFileSync(join(folder, 'preview.png'));
const licences = readFileSync(join(folder, 'licenses.txt'));
const home = page.match(/rel="canonical" href="([^"]+)"/)[1], site = new URL(home).origin, other = Buffer.from(png);
other[19] = 5;  // another width in its head
const hashes = [...page.matchAll(/<script>([^]*?)<\/script>/g)].map(m => `'sha256-${createHash('sha256').update(m[1]).digest('base64')}'`).join(' ');
const good = { 'content-type': 'text/html; charset=utf-8', 'x-content-type-options': 'nosniff', 'cache-control': 'public, max-age=0, must-revalidate' };
const policy = "default-src 'none'; script-src 'unsafe-inline' 'wasm-unsafe-eval' blob: https://static.cloudflareinsights.com; worker-src blob:; style-src 'unsafe-inline'; font-src data:; img-src 'self'; connect-src https://cloudflareinsights.com";
const counted = 'visits can be counted', counts = page.includes('static.cloudflareinsights.com');  // only some pages have a counter, and most of the policies below keep it out

// A case: its name, the lines that have to say WRONG, and how its server differs from a good one. `on` answers an address in its own way.
const send = (status, headers = {}, body = '') => () => ({ status, headers, body });
const away = to => send(301, { location: to }), shell = send(200, { 'content-type': 'text/html' }, '<!doctype html><title>Our site</title><div id="root"></div>');
const csp = value => ({ headers: { 'content-security-policy': value } }), says = (name, value) => ({ headers: { [name]: value } });
const all = ['scripts may run', 'engines may run', 'looks', 'lettering', 'thread of their own', 'best way out'];
const cases = [
  ['a good server', []],
  ['good: brotli, short type, no charset', [], { brotli: true, headers: { 'content-type': 'text/html' } }],
  ['good: the policy of the brief', [], csp(policy)],
  ...counts ? [
    ['good, with a note: a policy without the script of the counter', [], { note: counted, ...csp(policy.replace(' https://static.cloudflareinsights.com', '')) }],
    ['good, with a note: a policy that passes over all hosts', [], { note: counted, ...csp(`script-src 'strict-dynamic' ${hashes} 'wasm-unsafe-eval' https:; connect-src https:`) }],
    ...["https://static.cloudflareinsights.com/beacon.min.js; connect-src cloudflareinsights.com", '*.cloudflareinsights.com; connect-src HTTPS://cloudflareinsights.com:443/cdn-cgi/rum', 'https:; connect-src *'].map(hosts => [`good, the counter let in by ${hosts}`, [], { quiet: true, ...csp(`script-src 'unsafe-inline' 'wasm-unsafe-eval' blob: ${hosts}`) }]),
    ['good, with a note: a wildcard that leaves out the way home of the counter', [], { note: counted, ...csp(`script-src 'unsafe-inline' 'wasm-unsafe-eval' blob: https:; connect-src *.cloudflareinsights.com`) }],
    ['good, with a note: a policy without the way home of the counter', [], { note: counted, ...csp(policy.replace("; connect-src https://cloudflareinsights.com", '')) }],
  ] : [],
  ['good: a policy for others things only', [], csp("upgrade-insecure-requests; frame-ancestors 'self'; object-src 'none'; img-src 'self'")],
  ['good: a policy with hashes', [], csp(`script-src 'self' ${hashes} 'unsafe-eval' blob:`)],
  ['good: a loose policy', [], csp("default-src * 'unsafe-inline' 'unsafe-eval' data: blob:")],
  ['good: a policy that only reports', [], says('content-security-policy-report-only', "default-src 'self'")],
  ['good: the slash is taken away', [], { on: { '/aerophone/': away('/aerophone'), '/aerophone': 'page' } }],
  ['good: both ways without a redirect', [], { on: { '/aerophone': 'page' } }],
  ['good: nobody at port 80', [], { http: 'closed' }],
  ['good: a hardened site', [], { headers: { 'permissions-policy': 'autoplay=(), camera=()', 'x-frame-options': 'DENY', 'cross-origin-opener-policy': 'same-origin', 'cross-origin-embedder-policy': 'require-corp', 'strict-transport-security': 'max-age=63072000' } }],
  ['only the beginning of it', ['page is there: only its first 10000 bytes'], { page: p => p.slice(0, 10000) }],
  ['an empty file', ['page is there: only its first 0 bytes'], { page: () => '' }],
  ['nothing there', ['page is there'], { on: { '/aerophone/': send(404) } }],
  ["the site's own page instead", ['page is there'], { on: { '/aerophone/': shell } }],
  ['a guard against robots', ['page is there: status 200: the site keeps'], { on: { '/aerophone/': send(200, { 'content-type': 'text/html' }, '<!DOCTYPE html><html><head><title>One moment, please...</title></head><body>Please wait while your request is being verified...</body></html>') } }],
  ['a password', ['page is there'], { on: { '/aerophone/': send(401) } }],
  ['no way without the slash', ['without the slash'], { on: { '/aerophone': shell } }],
  ['a query leads elsewhere', ['query'], { query: shell }],
  ['plain http answers as well', ['http leads'], { http: 'open' }],
  ['https leads to http', ['over https'], { on: { 'https /aerophone/': away(home.replace('https', 'http')) }, http: 'open' }],
  ['sent as text', ['sent as a page'], says('content-type', 'text/plain')],
  ['sent for saving', ['sent as a page'], says('content-disposition', 'attachment; filename=index.html')],
  ['another charset', ['sent as a page'], says('content-type', 'text/html; charset=ISO-8859-1')],
  ['good, with a note: not compressed', [], { plain: true, note: 'compressed' }],
  ['good, with a note: kept for a year', [], { note: 'new version', ...says('cache-control', 'public, max-age=31536000, immutable') }],
  ['an old copy in the cache', ['unchanged: an old copy'], { page: p => p.replace('Bring it to life', 'Start'), query: 'page' }],
  ['an older version', ['unchanged: another version'], { page: p => p.replace('Bring it to life', 'Start') }],
  ['a script put in', ['unchanged: something was put into it, "<script>'], { page: p => p.replace('</body>', '<script>dataLayer = []</script></body>') }],
  ['cut off', ['unchanged: it breaks off'], { page: p => p.slice(0, 900000) }],
  ['comments taken out', ['unchanged: it was minified'], { page: p => p.replace(/<!--[^]*?-->/g, '') }],
  ['scripts deferred', ['unchanged: something defers'], { page: p => p.replaceAll('<script>', '<script type="4f1c2a9b0d-text/javascript">') }],
  ['characters converted', ['unchanged: its characters'], { page: p => Buffer.from(p, 'latin1') }],
  ['characters converted twice', ['unchanged: its characters'], { page: p => Buffer.from(p).toString('latin1') }],
  ['line ends converted', ['unchanged: only the line ends'], { page: p => p.replaceAll('\n', '\r\n') }],
  ["script-src 'self'", ['scripts may run', 'engines may run', 'thread of their own', 'best way out'], csp("script-src 'self'")],
  ["script-src 'self' 'unsafe-inline'", ['engines may run', 'thread of their own', 'best way out'], csp("script-src 'self' 'unsafe-inline'")],
  ['a nonce', ['scripts may run'], csp("script-src 'nonce-abc' 'unsafe-inline' 'wasm-unsafe-eval' blob:")],
  ["default-src 'self'", all, csp("default-src 'self'")],
  ['two policies, the second one bad', ['thread of their own'], csp(`${policy}, worker-src 'self'`)],
  ['a policy without fonts', ['lettering'], csp(policy.replace('font-src data:', "font-src 'self'"))],
  ['a policy without styles', ['looks'], csp(policy.replace("style-src 'unsafe-inline'", "style-src 'self'"))],
  ['a policy in the page', ['unchanged: something was put', 'engines may run', 'thread of their own', 'best way out'], { page: p => p.replace('</head>', `<meta http-equiv="Content-Security-Policy" content="script-src 'self' 'unsafe-inline'"></head>`) }],
  ['a sandbox', ['no other rule'], csp('sandbox allow-forms')],
  ['half a picture', ['preview.png arrived'], { on: { '/aerophone/preview.png': send(200, { 'content-type': 'image/png' }, png.subarray(0, 100000)) } }],
  ['no licences', ['licenses.txt arrived'], { on: { '/aerophone/licenses.txt': send(404) } }],
  ['no picture', ['picture for shared', 'preview.png arrived'], { on: { '/aerophone/preview.png': send(404) } }],
  ['the picture as a page', ['picture for shared', 'preview.png arrived'], { on: { '/aerophone/preview.png': shell } }],
  ['a picture of another size', ['picture for shared', 'preview.png arrived'], { on: { '/aerophone/preview.png': send(200, { 'content-type': 'image/png' }, other) } }],
  ['the site lives at www', ['canonical', 'og:url'], { www: true }],
  ['kept from search engines', ['search engines'], says('x-robots-tag', 'noindex, nofollow')],
];

// check.mjs asks for the real address; this makes its fetch come here, and tells which address was meant.
let now;
const server = http.createServer((q, r) => {
  const [, , o = {}] = now, meant = new URL(q.headers['x-meant']), { pathname, search, protocol } = meant, on = o.on || {};
  const reply = (status, headers, body = '') => r.writeHead(status, headers).end(body);
  let answer = on[`${protocol.slice(0, -1)} ${pathname}`] || on[pathname];
  if (protocol === 'http:' && o.http !== 'open') return o.http === 'closed' ? q.socket.destroy() : reply(301, { location: meant.href.replace('http:', 'https:') });
  if (o.www && !meant.host.startsWith('www.')) return reply(301, { location: meant.href.replace('//', '//www.') });
  if (search.includes('utm_source') && o.query && o.query !== 'page') answer = o.query;
  if (typeof answer === 'function') { const { status, headers, body } = answer(); return reply(status, headers, body); }
  if (!answer && pathname === '/aerophone') return reply(308, { location: '/aerophone/' + search });
  if (pathname === '/aerophone/preview.png') return reply(200, { 'content-type': 'image/png' }, png);
  if (pathname === '/aerophone/licenses.txt') return reply(200, { 'content-type': 'text/plain' }, licences);
  if (!answer && !/^\/aerophone\/(index\.html)?$/.test(pathname)) return reply(404, {});
  const body = Buffer.from(o.page && !(search && o.query === 'page') ? o.page(page) : page), headers = { ...good, ...o.headers };
  o.plain ? reply(200, headers, body) : o.brotli ? reply(200, { ...headers, 'content-encoding': 'br' }, brotliCompressSync(body, { params: { 1: 3 } })) : reply(200, { ...headers, 'content-encoding': 'gzip' }, gzipSync(body, { level: 1 }));
}).listen(0, '127.0.0.1', async () => {
  const detour = `const real = fetch; globalThis.fetch = (url, o) => real('http://127.0.0.1:${server.address().port}', { ...o, headers: { ...o.headers, 'x-meant': String(url) } });`;
  let bad = 0;
  for (now of cases) {
    const [name, expected] = now;
    const [out, code] = await new Promise(done => {
      let out = '';
      const child = spawn(process.execPath, ['--import', `data:text/javascript,${encodeURIComponent(detour)}`, here('check.mjs'), home, folder]);
      child.stdout.on('data', d => out += d), child.stderr.on('data', d => out += d), child.on('close', code => done([out, code]));
    });
    const wrong = out.split('\n').filter(l => l.startsWith('WRONG')), noted = now[2]?.note, notes = out.split('\n').filter(l => l.startsWith('note') && (noted === counted || now[2]?.quiet || now[2]?.headers?.['content-security-policy'] === policy || !l.includes(counted)));
    const fine = notes.length === (noted ? 1 : 0) && (!noted || notes[0].includes(noted)) && wrong.length === expected.length && expected.every(e => wrong.some(l => l.includes(e))) && code === (expected.length ? 1 : 0) && /^ok/m.test(out + (expected[0]?.startsWith('page is there') ? '\nok' : ''));
    if (!fine) ++bad;
    console.log(`${fine ? 'ok  ' : 'BAD '}  ${name}${wrong.length || !fine ? '\n' + (fine ? wrong.join('\n') : out).replace(/^/gm, '        ') : ''}`);
  }
  console.log(bad ? `${bad} of ${cases.length} bad` : `all ${cases.length} as they should be`);
  server.close(), process.exit(bad ? 1 : 0);
});

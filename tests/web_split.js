// The browser version's keyboard split: it must come on only when the player asks for it (owner, 2026-12-25).
//   node tests/web_split.js <folder of the page>
// Needs Playwright with its Chromium. An emulated phone taps and pinches over the KEYBOARD SPLIT page of the
// display, switches the split on from the menu a finger gets there, and visits the page again.
const http = require('http'), fs = require('fs'), path = require('path');
const { chromium, devices } = require('playwright');

const site = process.argv[2];
const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const server = http.createServer((req, res) => {
  const name = path.basename(new URL(req.url, 'http://x').pathname) || 'index.html';
  const file = path.join(site, name);
  if (!fs.existsSync(file)) { res.writeHead(404); res.end(); return; }
  res.writeHead(200, { 'Content-Type': types[path.extname(name)] || 'application/octet-stream',
    'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp' });
  fs.createReadStream(file).pipe(res);
});

// midi_layout in what the page keeps: the Standalone's state, saved when the page is hidden
function splitIn(stored) {
  const m = /processorState="(\d+)\.([A-Za-z0-9.+]+)"/.exec(stored);
  if (!m) throw new Error('the page kept no state');
  const letters = '.ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+';   // yup::MemoryBlock's own base 64
  const out = Buffer.alloc(+m[1]);
  let pos = 0;
  for (const ch of m[2])
    for (let i = 0, n = letters.indexOf(ch); i < 6; ++i, ++pos)
      if ((n >> i) & 1 && (pos >> 3) < out.length) out[pos >> 3] |= 1 << (pos & 7);
  const v = /id="midi_layout" value="([^"]*)"/.exec(out.toString());
  if (!v) throw new Error('no midi_layout in the state');
  return +v[1] >= 0.5;
}

(async () => {
  await new Promise(r => server.listen(0, '127.0.0.1', r));
  const page0 = fs.existsSync(path.join(site, 'index.html')) ? 'index.html' : 'SSO-25.html';
  const browser = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  const context = await browser.newContext({ ...devices['Pixel 7 landscape'] });
  const page = await context.newPage();
  const cdp = await context.newCDPSession(page);
  const wait = ms => page.waitForTimeout(ms);
  const visit = async () => {
    await page.goto(`http://127.0.0.1:${server.address().port}/${page0}`);
    await page.waitForFunction(() => document.body && document.body.classList.contains('is-running'), null, { timeout: 90000 });
    await wait(4000);
  };
  const touch = (type, points) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: points.map(([x, y], id) => ({ x, y, id })) });
  const tap = async (x, y) => { await touch('touchStart', [[x, y]]); await wait(70); await touch('touchEnd', []); await wait(600); };
  const split = async () => splitIn(await page.evaluate(async () => {
    const hide = on => {
      if (on) Object.defineProperty(document, 'hidden', { get: () => true, configurable: true }); else delete document.hidden;
      document.dispatchEvent(new Event('visibilitychange'));
    };
    hide(true); await new Promise(r => setTimeout(r, 200)); hide(false);
    return localStorage.getItem(Object.keys(localStorage).find(k => k.startsWith('yup.standalone.'))) || '';
  }));
  let failed = 0;
  const expect = async (what, wanted) => {
    const is = await split();
    console.log(`${is === wanted ? 'ok  ' : 'FAIL'} ${what}: split ${is ? 'on' : 'off'}`);
    if (is !== wanted) { ++failed; await page.screenshot({ path: `web-split-${failed}.png` }); }
  };

  const splitButton = [434, 48], splRow = [367, 125], menuOn = [412, 143];
  await visit();
  await expect('first visit', false);
  await tap(...splitButton);
  await touch('touchStart', [splRow]); await wait(40);
  await touch('touchStart', [splRow, [426, 140]]);
  for (let i = 1; i < 8; ++i) { await touch('touchMove', [[367 - 4 * i, 125], [426 + 4 * i, 140]]); await wait(20); }
  for (let i = 7; i >= 0; --i) { await touch('touchMove', [[367 - 4 * i, 125], [426 + 4 * i, 140]]); await wait(20); }
  await touch('touchEnd', []); await wait(600);
  await expect('a pinch that starts on the display', false);

  await visit();
  await tap(...splitButton);
  await tap(...splRow);
  await expect('a tap on the split page (opens its menu)', false);
  await tap(...menuOn);
  await expect('On in that menu', true);
  await visit();
  await expect('the next visit', false);

  await browser.close();
  server.close();
  process.exit(failed ? 1 : 0);
})().catch(e => { console.log('FAIL', String(e).slice(0, 500)); process.exit(1); });

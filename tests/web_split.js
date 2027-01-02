// The browser version's keyboard split: it must come on only when the player asks for it (owner, 2026-12-25).
//   node tests/web_split.js <folder of the page>
// Needs Playwright with its Chromium. An emulated phone pinches over the top of the panel, switches the
// split on and off from the SPLIT button's menu, plays keys on both sides of it,
// loads a preset saved with the split on, and visits the page again.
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

// the current preset and midi_layout in what the page keeps: the Standalone's state, saved when the page is hidden
function readState(stored) {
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
  return { split: +v[1] >= 0.5, preset: (/<CurrentPreset[^>]* name="([^"]*)"/.exec(out.toString()) || [])[1] };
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
  const state = async () => readState(await page.evaluate(async () => {
    const hide = on => {
      if (on) Object.defineProperty(document, 'hidden', { get: () => true, configurable: true }); else delete document.hidden;
      document.dispatchEvent(new Event('visibilitychange'));
    };
    hide(true); await new Promise(r => setTimeout(r, 200)); hide(false);
    return localStorage.getItem(Object.keys(localStorage).find(k => k.startsWith('yup.standalone.'))) || '';
  }));
  let failed = 0;
  const expect = async (what, wanted) => {
    const is = (await state()).split;
    console.log(`${is === wanted ? 'ok  ' : 'FAIL'} ${what}: split ${is ? 'on' : 'off'}`);
    if (is !== wanted) { ++failed; await page.screenshot({ path: `web-split-${failed}.png` }); }
  };

  // Which manual a key of the on-screen keyboard plays: lit points of the UPPER and the LOWER meter
  const meters = { x: 478, y: 32, width: 37, height: 10 };   // on the wood, the UPPER one over the LOWER (moved 2027-01-02)
  const manualOf = async (x) => {
    await touch('touchStart', [[x, 336]]); await wait(450);
    const picture = (await page.screenshot({ clip: meters })).toString('base64');
    await touch('touchEnd', []); await wait(1500);   // the meter's peak light goes out
    const [upper, lower] = await page.evaluate(async data => {
      const image = new Image(); image.src = 'data:image/png;base64,' + data; await image.decode();
      const canvas = document.createElement('canvas'); canvas.width = image.width; canvas.height = image.height;
      const g = canvas.getContext('2d'); g.drawImage(image, 0, 0);
      const lit = (from, to) => {
        const top = Math.floor(image.height * from), px = g.getImageData(0, top, image.width, Math.floor(image.height * to) - top).data;
        let n = 0;
        for (let i = 0; i < px.length; i += 4) if (px[i + 1] > 150 && px[i] < 150) ++n;
        return n;
      };
      return [lit(0, 0.5), lit(0.5, 1)];
    }, picture);
    return upper > 4 * lower && upper > 25 ? 'Swell' : lower > 4 * upper && lower > 25 ? 'Great' : `? (${upper}, ${lower})`;
  };
  const lowKey = 56, highKey = 719;   // C2 and D4
  const expectKeys = async (what, low, high) => {
    // the first visit's hint lies over the meters for a few seconds
    await page.waitForFunction(() => !document.body.classList.contains('show-gesture-hint'), null, { timeout: 20000 }); await wait(600);
    const is = [await manualOf(lowKey), await manualOf(highKey)], good = is[0] === low && is[1] === high;
    console.log(`${good ? 'ok  ' : 'FAIL'} ${what}: C2 plays the ${is[0]}, D4 the ${is[1]}`);
    if (!good) { ++failed; await page.screenshot({ path: `web-split-${failed}.png` }); }
  };

  const splitButton = [412, 37], nameBar = [572, 37], menuOff = [510, 82], menuOn = [510, 106], loadButton = [647, 37];
  await visit();
  await expect('first visit', false);
  const [px, py] = splitButton;
  await touch('touchStart', [[px, py]]); await wait(40);
  await touch('touchStart', [[px, py], nameBar]);
  for (let i = 1; i < 8; ++i) { await touch('touchMove', [[px - 4 * i, py], [nameBar[0] + 4 * i, py]]); await wait(20); }
  for (let i = 7; i >= 0; --i) { await touch('touchMove', [[px - 4 * i, py], [nameBar[0] + 4 * i, py]]); await wait(20); }
  await touch('touchEnd', []); await wait(600);
  await expect('a pinch that starts on the SPLIT button', false);

  await visit();
  await tap(...splitButton);
  await expect('a tap on SPLIT (opens its menu)', false);
  await tap(...menuOn);
  await expect('On in that menu', true);
  await expectKeys('split on', 'Great', 'Swell');
  await tap(...splitButton);
  await tap(...menuOff);
  await expect('Off in that menu', false);
  await expectKeys('split off', 'Swell', 'Swell');

  // a preset saved with the split on, by the version of 2026-12-25
  const chooser = page.waitForEvent('filechooser', { timeout: 15000 });
  await tap(...loadButton);
  await (await chooser).setFiles(path.join(__dirname, 'states', 'split-on.fxp'));
  await wait(2000);
  const loaded = (await state()).preset;
  console.log(`${loaded === 'split-on' ? 'ok  ' : 'FAIL'} the preset loaded: ${loaded}`);
  if (loaded !== 'split-on') ++failed;
  await expect('a preset saved with the split on', false);
  await expectKeys('after that preset', 'Swell', 'Swell');

  await tap(...splitButton);
  await tap(...menuOn);
  await expect('On again', true);
  await visit();
  await expect('the next visit', false);

  await browser.close();
  server.close();
  process.exit(failed ? 1 : 0);
})().catch(e => { console.log('FAIL', String(e).slice(0, 500)); process.exit(1); });

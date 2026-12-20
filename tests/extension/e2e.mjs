// Browser checks for the extension, run by the automatic build with Chrome for Testing.
//   node e2e.mjs --ext DIR --data DIR --out DIR [--host EXE] [--app] [--dpr N] [--screen-h N]
// --host: write the helper's manifest into the browser's folder and drive the state
//         with "EXE --state ..." (Linux). Without it, the helper is already registered.
// --app:  the real app is running and writes the state itself (Windows); only the
//         covered page and the popup are checked.
// --dpr, --screen-h: pretend the screen has this scale (1.5 is Windows at 150%) and
//         this height in CSS pixels, to see the sizes a real screen gets.
import puppeteer from 'puppeteer';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import { execFileSync } from 'node:child_process';

const arg = (k, d) => { const i = process.argv.indexOf(k); return i > 0 ? process.argv[i + 1] : d; };
const ext = path.resolve(arg('--ext', 'extension'));
const data = path.resolve(arg('--data', 'ci-ext'));
const out = path.resolve(arg('--out', 'ext-shots'));
const host = arg('--host');
const appMode = process.argv.includes('--app');
const dpr = Number(arg('--dpr', '1'));
const screenH = Number(arg('--screen-h', '1040'));
const ID = 'ghabgagknoabkbamhibhdfkknmafjifn';
fs.mkdirSync(data, { recursive: true });
fs.mkdirSync(out, { recursive: true });
const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'nm-chrome-'));

let fails = 0;
const ok = (c, what) => { console.log(`${c ? 'ok  ' : 'FAIL'} ${what}`); if (!c) fails++; };
const sleep = ms => new Promise(r => setTimeout(r, ms));
// The app writes its state every few seconds and one older than 30 s means it is closed:
// keep writing it like the app does, so a slow browser start does not look like a closed app.
let estadoActual = 'blocking';
const state = kind => { estadoActual = kind; if (host) execFileSync(path.resolve(host), ['--state', kind, data]); };
const latido = setInterval(() => state(estadoActual), 5000);

if (host) {
  const dir = path.join(profile, 'NativeMessagingHosts');
  fs.mkdirSync(dir, { recursive: true });
  execFileSync(path.resolve(host), ['--manifest', path.resolve(host), dir]);
  console.log(fs.readFileSync(path.join(dir, 'dev.daniui.notmeow.json'), 'utf8'));
}
state('blocking');

// a page standing in for a forbidden website
const server = http.createServer((q, r) => {
  r.writeHead(200, { 'content-type': 'text/html; charset=utf-8' });
  r.end(`<!doctype html><title>VideoTube</title><body style="margin:0;font:16px system-ui;background:#f4f4f4">
    <header style="background:#c00;color:#fff;padding:14px 24px;font-weight:bold;font-size:22px">VideoTube</header>
    <main style="display:grid;grid-template-columns:repeat(3,1fr);gap:18px;padding:24px">
    ${Array.from({ length: 9 }, (_, i) => `<div><div style="aspect-ratio:16/9;background:hsl(${i * 40},45%,62%)"></div><p>Video ${i + 1}: diez gatos que no te dejan trabajar</p></div>`).join('')}
    </main></body>`);
});
await new Promise(r => server.listen(0, '127.0.0.1', r));
const url = `http://127.0.0.1:${server.address().port}/`;

const browser = await puppeteer.launch({
  headless: true,
  defaultViewport: null,
  pipe: true,
  userDataDir: profile,
  // Chrome on Linux takes its own pages' language from LANGUAGE (for the step pictures)
  env: { ...process.env, NOTMEOW_DIR: data, LANGUAGE: 'es_MX:es', LANG: 'es_MX.UTF-8' },
  ignoreDefaultArgs: ['--disable-extensions'],
  args: [`--disable-extensions-except=${ext}`, `--load-extension=${ext}`, '--no-sandbox', '--lang=es-MX', '--host-resolver-rules=MAP videotube.com 127.0.0.1'],
});
const sessions = new Map();
const cdp = async page => { if (!sessions.has(page)) sessions.set(page, await page.target().createCDPSession()); return sessions.get(page); };
const size = async (page, width, height) => {
  const c = await cdp(page);
  await c.send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: dpr, mobile: false, screenWidth: 1600, screenHeight: screenH });
};
// the popup takes the size of what is in it, like the real one under the toolbar button
const fit = async popup => {
  const r = await popup.evaluate(() => { const b = document.body.getBoundingClientRect(); return [Math.ceil(b.width), Math.ceil(b.height)]; });
  await size(popup, r[0], r[1]);
  await sleep(200);
};
const shot = async (page, name) => {
  // straight from the browser, in screen pixels, so the sizes are the ones a real screen shows
  const f = path.join(out, `${name}.png`);
  const c = await cdp(page);
  const { data } = await c.send('Page.captureScreenshot', { format: 'png' });
  fs.writeFileSync(f, Buffer.from(data, 'base64'));
  console.log(`BEGIN ${name}`); console.log(fs.readFileSync(f).toString('base64')); console.log(`END ${name}`);
};
try {
  const target = await browser.waitForTarget(t => t.type() === 'service_worker' && t.url().startsWith(`chrome-extension://${ID}/`), { timeout: 20000 });
  ok(true, 'the extension loaded with its fixed id');
  const sw = await target.worker();
  for (let i = 0; i < 40 && !(await sw.evaluate(() => !!(globalThis.chrome && chrome.storage && chrome.storage.local))); i++) await sleep(250);
  await sw.evaluate(() => chrome.storage.local.set({ sitios: ['127.0.0.1'] }));
  let estado = null;
  for (let i = 0; i < 40; i++) {
    estado = (await sw.evaluate(() => chrome.storage.local.get('estado'))).estado;
    if (estado && estado.conectado && estado.app) break;
    await sleep(500);
  }
  console.log('estado:', JSON.stringify(estado));
  ok(estado && estado.conectado, 'the extension reached the helper');
  ok(estado && estado.app && estado.bloquea, 'the helper says the app wants websites covered');

  const page = await browser.newPage();
  await size(page, 1000, 680);
  await page.goto(url);
  const covered = () => page.evaluate(() => document.documentElement.getAttribute('data-not-meow') === 'tapado');
  const until = async (want, ms) => { for (let t = 0; t < ms; t += 250) { if ((await covered()) === want) return true; await sleep(250); } return false; };
  ok(await until(true, 10000), 'the cat covers the forbidden page');
  await sleep(1800);                                   // let the cat arrive and lie down
  await shot(page, 'ext-tapado');
  await page.keyboard.press('PageDown');
  ok(await page.evaluate(() => window.scrollY) === 0, 'the covered page does not scroll');

  const other = await browser.newPage();
  await other.goto(`http://localhost:${server.address().port}/`);
  await sleep(1500);
  ok(!(await other.evaluate(() => document.documentElement.hasAttribute('data-not-meow'))), 'a website not on the list stays free');
  await other.close();

  const popup = await browser.newPage();
  await size(popup, 600, 600);
  await popup.goto(`chrome-extension://${ID}/ventana.html`);
  await sleep(800);
  await fit(popup);
  await shot(popup, 'ext-ventana-tapando');

  if (!appMode) {
    state('free');
    ok(await until(false, 10000), 'the cat leaves when the tasks are done');
    await shot(page, 'ext-libre');
    await sleep(500);
    await size(popup, 600, 600); await sleep(200); await fit(popup);
    await shot(popup, 'ext-ventana-libre');
    state('blocking');
    ok(await until(true, 10000), 'the cat comes back to an open page');
    const gatoEn = () => page.evaluate(() => document.documentElement.getAttribute('data-not-meow-gato'));
    ok(await gatoEn() === 'misifus', 'the page shows the cat picked in the app');
    state('triki');
    let g = null;
    for (let t = 0; t < 10000 && g !== 'triki'; t += 250) { g = await gatoEn(); if (g !== 'triki') await sleep(250); }
    ok(g === 'triki', 'picking another cat in the app changes the cat on a covered page at once');
    await sleep(600);
    await shot(page, 'ext-tapado-triki');
    state('old');
    ok(await until(false, 10000), 'with the app closed the cat never covers');
    // pictures for the steps on notmeow.daniui.dev/extension: Chrome's extensions page in
    // Spanish, with the developer switch on and the button to load the folder marked
    try {
      const ce = await browser.newPage();
      await size(ce, 1100, 620);
      await ce.goto('chrome://extensions/');
      await sleep(1200);
      const marcar = async sel => ce.evaluate(s => {
        const tb = document.querySelector('extensions-manager').shadowRoot.querySelector('extensions-toolbar').shadowRoot;
        const dev = tb.querySelector('#devMode');
        if (s === 'dev') { dev.style.outline = '3px solid #DC6250'; dev.style.outlineOffset = '4px'; dev.style.borderRadius = '12px'; return true; }
        if (dev.getAttribute('aria-pressed') !== 'true' && !dev.checked) dev.click();
        dev.style.outline = '';
        return true;
      }, sel);
      await marcar('dev');
      await sleep(300);
      await shot(ce, 'paso-chrome-1');
      await marcar('on');
      await sleep(800);
      await ce.evaluate(() => {
        const tb = document.querySelector('extensions-manager').shadowRoot.querySelector('extensions-toolbar').shadowRoot;
        const b = tb.querySelector('#loadUnpacked');
        if (b) { b.style.outline = '3px solid #DC6250'; b.style.outlineOffset = '3px'; }
      });
      await sleep(300);
      await shot(ce, 'paso-chrome-2');
      await ce.close();
      // and the cat on a page with a real-looking name, for the same page
      await sw.evaluate(() => chrome.storage.local.set({ sitios: ['127.0.0.1', 'videotube.com'] }));
      state('blocking');
      const vp = await browser.newPage();
      await size(vp, 1000, 680);
      await vp.goto(`http://videotube.com:${server.address().port}/`);
      for (let t = 0; t < 10000; t += 250) { if (await vp.evaluate(() => document.documentElement.getAttribute('data-not-meow') === 'tapado')) break; await sleep(250); }
      await sleep(1800);
      await shot(vp, 'paso-tapado');
      await vp.close();
      await sw.evaluate(() => chrome.storage.local.set({ sitios: ['youtube.com', 'tiktok.com', 'videotube.com'] }));
      const vw = await browser.newPage();
      await size(vw, 600, 600);
      await vw.goto(`chrome-extension://${ID}/ventana.html`);
      await sleep(800);
      await fit(vw);
      await shot(vw, 'paso-ventana');
      await vw.close();
      state('old');
    } catch (e) { console.log('(no pictures of the extensions page)', e && e.message); }
  }
} catch (e) {
  console.log('FAIL', e && e.stack || e); fails++;
} finally {
  await browser.close();
}

// Chrome only puts the cat into pages that load after the extension arrives. A page that
// was already open (like a YouTube tab when you install it) has to get it without a reload.
if (!appMode) {
  state('blocking');
  const b2 = await puppeteer.launch({
    headless: true, defaultViewport: null, pipe: true, userDataDir: profile, enableExtensions: true,
    env: { ...process.env, NOTMEOW_DIR: data },
    args: ['--no-sandbox', '--lang=es-MX'],
  });
  try {
    const abierta = await b2.newPage();
    await abierta.goto(url);
    await sleep(500);
    await b2.installExtension(ext);
    const t = await b2.waitForTarget(t => t.type() === 'service_worker' && t.url().startsWith(`chrome-extension://${ID}/`), { timeout: 20000 });
    ok(true, 'the extension installs with its fixed id while a page is open');
    const w = await t.worker();
    for (let i = 0; i < 40 && !(await w.evaluate(() => !!(globalThis.chrome && chrome.storage && chrome.storage.local))); i++) await sleep(250);
    await w.evaluate(() => chrome.storage.local.set({ sitios: ['127.0.0.1'] }));
    const tapada = () => abierta.evaluate(() => document.documentElement.getAttribute('data-not-meow') === 'tapado');
    let si = false;
    for (let t = 0; t < 15000 && !si; t += 250) { si = await tapada(); if (!si) await sleep(250); }
    ok(si, 'a page that was open before the extension arrived gets the cat without a reload');
    await sleep(1500);
    ok(await abierta.evaluate(() => document.querySelectorAll('not-meow-gato').length) === 1, 'only one cat on that page');
    state('free');
    let no = false;
    for (let t = 0; t < 10000 && !no; t += 250) { no = !(await tapada()); if (!no) await sleep(250); }
    ok(no, 'and it leaves again when the tasks are done');
  } catch (e) {
    console.log('FAIL', e && e.stack || e); fails++;
  } finally {
    await b2.close();
  }
}
server.close();
console.log(fails ? `${fails} failed` : 'all ok');
process.exit(fails ? 1 : 0);

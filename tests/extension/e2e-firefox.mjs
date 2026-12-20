// Browser checks for the Firefox version of the extension, run by the automatic build
// with the Firefox that the build machine already has.
//   node e2e-firefox.mjs --ext DIR --data DIR --out DIR --host EXE [--firefox PATH]
// --ext:  the Firefox version of the extension (python3 tools/extension.py --firefox DIR)
// --host: the helper (Linux); its manifest goes where Firefox looks for it, and
//         "EXE --state ..." stands in for the app.
// The page is open before the extension arrives, like a tab you already had.
// Firefox does not let a test open the extension's own window, so a copy of the
// extension made for the test puts the site on the list when it is installed.
import puppeteer from 'puppeteer';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import { execFileSync } from 'node:child_process';

const arg = (k, d) => { const i = process.argv.indexOf(k); return i > 0 ? process.argv[i + 1] : d; };
const ext = path.resolve(arg('--ext', 'ext-firefox'));
const data = path.resolve(arg('--data', 'ci-ext-ff'));
const out = path.resolve(arg('--out', 'ext-shots-ff'));
const host = path.resolve(arg('--host', 'build/host_posix'));
const firefox = arg('--firefox', process.env.FIREFOX_BIN || 'firefox');
fs.mkdirSync(data, { recursive: true });
fs.mkdirSync(out, { recursive: true });

let fails = 0;
const ok = (c, what) => { console.log(`${c ? 'ok  ' : 'FAIL'} ${what}`); if (!c) fails++; };
const sleep = ms => new Promise(r => setTimeout(r, ms));
// The app writes its state every few seconds; a state older than 30 s means the app is
// closed. Firefox can take that long to start here, so keep writing it like the app does.
let estadoActual = 'blocking';
const state = kind => { estadoActual = kind; execFileSync(host, ['--state', kind, data]); };
const latido = setInterval(() => state(estadoActual), 5000);

// Firefox reads the helper's manifest from ~/.mozilla/native-messaging-hosts on Linux
const hosts = path.join(os.homedir(), '.mozilla', 'native-messaging-hosts');
fs.mkdirSync(hosts, { recursive: true });
execFileSync(host, ['--manifest-firefox', host, hosts]);
console.log(fs.readFileSync(path.join(hosts, 'dev.daniui.notmeow.json'), 'utf8'));
state('blocking');

// the copy for the test: the same files, and one line that adds the test site
const copia = fs.mkdtempSync(path.join(os.tmpdir(), 'nm-ff-ext-'));
fs.cpSync(ext, copia, { recursive: true });
fs.writeFileSync(path.join(copia, 'prueba.js'), "chrome.runtime.onInstalled.addListener(() => chrome.storage.local.set({ sitios: ['127.0.0.1'] }));\n");
const man = JSON.parse(fs.readFileSync(path.join(copia, 'manifest.json'), 'utf8'));
man.background.scripts.push('prueba.js');
fs.writeFileSync(path.join(copia, 'manifest.json'), JSON.stringify(man, null, 2));

const server = http.createServer((q, r) => {
  r.writeHead(200, { 'content-type': 'text/html; charset=utf-8' });
  r.end(`<!doctype html><title>VideoTube</title><body style="margin:0;font:16px system-ui;background:#f4f4f4">
    <header style="background:#c00;color:#fff;padding:14px 24px;font-weight:bold;font-size:22px">VideoTube</header>
    <main style="padding:24px">${Array.from({ length: 6 }, (_, i) => `<p>Video ${i + 1}: diez gatos que no te dejan trabajar</p>`).join('')}</main></body>`);
});
await new Promise(r => server.listen(0, '127.0.0.1', r));
const url = `http://127.0.0.1:${server.address().port}/`;

const browser = await puppeteer.launch({
  browser: 'firefox',
  executablePath: firefox,
  headless: true,
  defaultViewport: { width: 1000, height: 680 },
  env: { ...process.env, NOTMEOW_DIR: data },
  extraPrefsFirefox: { 'intl.locale.requested': 'es-MX' },
});
try {
  console.log('firefox:', await browser.version());
  const page = await browser.newPage();
  await page.goto(url);
  await sleep(500);
  const id = await browser.installExtension(copia);
  ok(id === 'not-meow@daniui.dev', `the extension installs with its id (${id})`);
  await sleep(2000);

  const covered = () => page.evaluate(() => document.documentElement.getAttribute('data-not-meow') === 'tapado');
  const until = async (want, ms) => { for (let t = 0; t < ms; t += 250) { if ((await covered()) === want) return true; await sleep(250); } return false; };
  await page.bringToFront();
  ok(await until(true, 15000), 'a page that was open before the extension arrived gets the cat');
  await sleep(1800);
  await page.screenshot({ path: path.join(out, 'ff-tapado.png') });
  ok(await page.evaluate(() => document.querySelectorAll('not-meow-gato').length) === 1, 'one cat on the page');
  ok(await page.evaluate(() => document.fonts.check('10px "Not Meow Pixel"')) !== null, 'the page could ask for the pixel letters');

  const nueva = await browser.newPage();
  await nueva.goto(url);
  const tapada2 = async () => nueva.evaluate(() => document.documentElement.getAttribute('data-not-meow') === 'tapado');
  let si = false;
  for (let t = 0; t < 10000 && !si; t += 250) { si = await tapada2(); if (!si) await sleep(250); }
  ok(si, 'a page opened afterwards gets the cat too');
  await nueva.close();

  state('triki');
  let g = null;
  for (let t = 0; t < 10000 && g !== 'triki'; t += 250) { g = await page.evaluate(() => document.documentElement.getAttribute('data-not-meow-gato')); if (g !== 'triki') await sleep(250); }
  ok(g === 'triki', 'picking another cat in the app changes it on the page');
  state('free');
  ok(await until(false, 10000), 'the cat leaves when the tasks are done');
  state('blocking');
  ok(await until(true, 10000), 'and comes back');
  state('old');
  ok(await until(false, 10000), 'with the app closed the cat never covers');
} catch (e) {
  console.log('FAIL', e && e.stack || e); fails++;
} finally {
  await browser.close();
  server.close();
  clearInterval(latido);
}
for (const f of ['ff-tapado']) {
  const p = path.join(out, `${f}.png`);
  if (fs.existsSync(p)) { console.log(`BEGIN ${f}`); console.log(fs.readFileSync(p).toString('base64')); console.log(`END ${f}`); }
}
console.log(fails ? `${fails} failed` : 'all ok');
process.exit(fails ? 1 : 0);

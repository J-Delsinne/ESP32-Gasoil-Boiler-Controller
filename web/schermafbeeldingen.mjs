// Maakt de schermafbeeldingen van de webinterface voor de README, in docs/images.
// Nodig: Chrome of Edge, en de proefserver in een ander venster:  node web/mock.mjs
// Uitvoeren in de projectmap:  node web/schermafbeeldingen.mjs
import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const out = join(root, 'docs', 'images');
const url = process.env.MOCK_URL || 'http://localhost:8099/';
const port = 9333;

const browsers = [
  process.env.CHROME_PATH,
  'C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
  'C:/Program Files/Microsoft/Edge/Application/msedge.exe',
  '/usr/bin/google-chrome',
  '/usr/bin/chromium',
  '/usr/bin/chromium-browser',
  '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
].filter(Boolean);
const exe = browsers.find(existsSync);
if (!exe) throw new Error('Geen Chrome of Edge gevonden. Zet het pad in de omgevingsvariabele CHROME_PATH.');

// Elke opname: bestandsnaam, pagina (data-tab van de knop), venster, thema.
const shots = [
  { file: 'ui-overzicht.png', tab: 'start', w: 1280, h: 860, dark: true },
  { file: 'ui-verwarming.png', tab: 'heating', w: 1280, h: 1100, dark: true },
  { file: 'ui-tank.png', tab: 'tank', w: 1280, h: 1100, dark: true },
  { file: 'ui-systeem.png', tab: 'sys', w: 1280, h: 1000, dark: true },
  { file: 'ui-overzicht-licht.png', tab: 'start', w: 1280, h: 860, dark: false },
  { file: 'ui-mobiel.png', tab: 'start', w: 390, h: 844, dark: true, mobile: true },
];

const profile = mkdtempSync(join(tmpdir(), 'ketel-schermafbeelding-'));
const chrome = spawn(exe, ['--headless=new', `--remote-debugging-port=${port}`, `--user-data-dir=${profile}`,
  '--no-first-run', '--no-default-browser-check', '--hide-scrollbars', 'about:blank'], { stdio: 'ignore' });
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function target() {
  for (let i = 0; i < 50; i++) {
    try {
      const list = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
      const page = list.find(t => t.type === 'page');
      if (page) return page.webSocketDebuggerUrl;
    } catch { /* de browser start nog op */ }
    await sleep(200);
  }
  throw new Error('De browser reageert niet.');
}

try {
  const ws = new WebSocket(await target());
  await new Promise((ok, fail) => { ws.onopen = ok; ws.onerror = fail; });
  let id = 0;
  const waiting = new Map();
  ws.onmessage = e => {
    const m = JSON.parse(e.data);
    if (m.id && waiting.has(m.id)) { waiting.get(m.id)(m); waiting.delete(m.id); }
  };
  const send = (method, params = {}) => new Promise((ok, fail) => {
    const n = ++id;
    waiting.set(n, m => (m.error ? fail(new Error(method + ': ' + m.error.message)) : ok(m.result)));
    ws.send(JSON.stringify({ id: n, method, params }));
  });

  mkdirSync(out, { recursive: true });
  await send('Page.enable');
  for (const s of shots) {
    await send('Emulation.setDeviceMetricsOverride', { width: s.w, height: s.h, deviceScaleFactor: s.mobile ? 2 : 1.5, mobile: !!s.mobile });
    await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: s.dark ? 'dark' : 'light' }] });
    await send('Page.navigate', { url });
    await sleep(2500);                                   // de interface haalt haar gegevens op en tekent de grafiek
    await send('Runtime.evaluate', { expression: `document.querySelector('#nav button[data-tab="${s.tab}"]').click()` });
    await sleep(900);
    const { data } = await send('Page.captureScreenshot', { format: 'png' });
    writeFileSync(join(out, s.file), Buffer.from(data, 'base64'));
    console.log('geschreven:', join('docs', 'images', s.file));
  }
  ws.close();
} finally {
  chrome.kill();
  await sleep(500);
  try { rmSync(profile, { recursive: true, force: true }); } catch { /* het profiel is nog even in gebruik */ }
}

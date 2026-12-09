import { execFile } from 'node:child_process';
import assert from 'node:assert/strict';
import { promisify } from 'node:util';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';

const execFileAsync = promisify(execFile);
const REPO = '/Users/emad/Projects/chained-up-audio-plugins';
const OUT_DIR = path.join(REPO, 'docs/mockups/studio-v5/screenshots');
const OUT_4K = path.join(OUT_DIR, '4k');
const CHROME = '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const DEVICE_SCALE = 3840 / 1160;
fs.mkdirSync(OUT_4K, { recursive: true });
const profile = fs.mkdtempSync(path.join(OUT_4K, '.chrome-'));

const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.js': 'application/javascript; charset=utf-8',
  '.png': 'image/png',
  '.svg': 'image/svg+xml',
  '.woff2': 'font/woff2',
  '.otf': 'font/otf'
};

const server = http.createServer((req, res) => {
  const urlPath = decodeURIComponent((req.url || '/').split('?')[0]);
  const full = path.join(REPO, urlPath);
  if (!full.startsWith(REPO) || !fs.existsSync(full) || fs.statSync(full).isDirectory()) {
    res.writeHead(404);
    res.end('Not found');
    return;
  }
  const ext = path.extname(full).toLowerCase();
  res.writeHead(200, { 'Content-Type': MIME[ext] || 'application/octet-stream' });
  fs.createReadStream(full).pipe(res);
});

const SHOTS = [
  { file: 'hub-chrome.png', plugin: 'hub', finish: 'chrome', t: '1.0', size: '1160,740' },
  { file: 'hub-frost.png', plugin: 'hub', finish: 'frost', t: '1.0', size: '1160,740' },
  { file: 'hub-lime.png', plugin: 'hub', finish: 'lime', t: '1.0', size: '1160,740' },
  { file: 'umbra-chrome.png', plugin: 'umbra', finish: 'chrome', t: '2.4', size: '1160,740' },
  { file: 'umbra-frost.png', plugin: 'umbra', finish: 'frost', t: '2.4', size: '1160,740' },
  { file: 'umbra-lime.png', plugin: 'umbra', finish: 'lime', t: '2.4', size: '1160,740' },
  { file: 'starburzt-chrome.png', plugin: 'starburzt', finish: 'chrome', t: '2.2', size: '1160,740' },
  { file: 'tranzit-chrome.png', plugin: 'tranzit', finish: 'chrome', t: '1.15', size: '1160,740' },
  { file: 'eclipze-chrome.png', plugin: 'eclipze', finish: 'chrome', t: '1.6', size: '1160,740' },
  { file: 'quazar-lime.png', plugin: 'quazar', finish: 'lime', t: '1.8', size: '1160,740' },
  { file: 'fuzion-frost.png', plugin: 'fuzion', finish: 'frost', t: '1.9', size: '1160,740' },
  { file: 'implozion-chrome.png', plugin: 'implozion', finish: 'chrome', t: '2.0', size: '1160,740' },
  { file: 'pryzm-frost.png', plugin: 'pryzm', finish: 'frost', t: '1.5', size: '1160,740' },
  { file: 'seizmic-lime.png', plugin: 'seizmic', finish: 'lime', t: '1.4', size: '1160,740' },
  { file: 'chronoz-chrome.png', plugin: 'chronoz', finish: 'chrome', t: '1.7', size: '1160,740' },
  { file: 'vaultz-chrome.png', plugin: 'vaultz', finish: 'chrome', t: '1.3', size: '1160,740' },
  { file: 'finishes-board.png', plugin: 'finishes', finish: 'chrome', t: '1.0', size: '1160,428' }
];

const filter = process.argv[2] ? process.argv[2].toLowerCase() : null;
const activeShots = filter ? SHOTS.filter(s => s.file.includes(filter) || s.plugin.includes(filter)) : SHOTS;

server.listen(0, '127.0.0.1', async () => {
  const { port } = server.address();
  try {
    for (const s of activeShots) {
      const url = `http://127.0.0.1:${port}/docs/mockups/studio-v5/index.html?standalone=1&plugin=${s.plugin}&finish=${s.finish}&t=${s.t}`;
      const outPath = path.join(OUT_4K, s.file);
      const capturePath = path.join(profile, s.file);
      const { stderr } = await execFileAsync('/usr/sbin/taskpolicy', [
        '-b', '-c', 'background', '/usr/bin/nice', '-n', '19', CHROME,
        '--headless=new',
        '--num-raster-threads=1',
        `--user-data-dir=${profile}`,
        '--no-first-run',
        '--no-default-browser-check',
        '--disable-extensions',
        '--disable-background-networking',
        '--disable-sync',
        `--window-size=${s.size}`,
        `--force-device-scale-factor=${DEVICE_SCALE}`,
        '--hide-scrollbars',
        `--screenshot=${capturePath}`,
        url
      ], { timeout: 60000 });
      assert.ok(fs.existsSync(capturePath), stderr);
      const png = fs.readFileSync(capturePath);
      assert.equal(png.readUInt32BE(16), 3840, s.file);
      assert.equal(png.readUInt32BE(20), Math.ceil(Number(s.size.split(',')[1]) * DEVICE_SCALE), s.file);
      fs.renameSync(capturePath, outPath);
      console.log(`Rendered ${s.file}`);
    }
  } finally {
    server.close();
    fs.rmSync(profile, { recursive: true, force: true });
  }
});

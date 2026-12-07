import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';

const execFileAsync = promisify(execFile);
const REPO = '/Users/emad/Projects/chained-up-audio-plugins';
const OUT_DIR = path.join(REPO, 'docs/mockups/refresh/screenshots');
const CHROME = '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
fs.mkdirSync(OUT_DIR, { recursive: true });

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
  { file: 'hub.png', plugin: 'hub', finish: 'chrome', t: '2.4' },
  { file: 'hub-frost.png', plugin: 'hub', finish: 'frost', t: '2.4' },
  { file: 'umbra.png', plugin: 'umbra', finish: 'chrome', t: '2.4' },
  { file: 'umbra-frost.png', plugin: 'umbra', finish: 'frost', t: '2.4' },
  { file: 'umbra-lime.png', plugin: 'umbra', finish: 'lime', t: '2.4' },
  { file: 'tranzit.png', plugin: 'tranzit', finish: 'chrome', t: '1.15' },
  { file: 'eclipze.png', plugin: 'eclipze', finish: 'chrome', t: '1.6' },
  { file: 'quazar.png', plugin: 'quazar', finish: 'chrome', t: '1.8' },
  { file: 'fuzion.png', plugin: 'fuzion', finish: 'chrome', t: '1.9' },
  { file: 'implozion.png', plugin: 'implozion', finish: 'chrome', t: '2.0' },
  { file: 'pryzm.png', plugin: 'pryzm', finish: 'chrome', t: '1.5' },
  { file: 'starburzt.png', plugin: 'starburzt', finish: 'chrome', t: '2.2' },
  { file: 'seizmic.png', plugin: 'seizmic', finish: 'chrome', t: '1.4' },
  { file: 'seizmic-fx.png', plugin: 'seizmicfx', finish: 'chrome', t: '1.4' },
  { file: 'chronoz.png', plugin: 'chronoz', finish: 'chrome', t: '1.7' }
];

server.listen(0, '127.0.0.1', async () => {
  const { port } = server.address();
  try {
    for (const s of SHOTS) {
      const url = `http://127.0.0.1:${port}/docs/mockups/refresh/index.html?standalone=1&plugin=${s.plugin}&finish=${s.finish}&t=${s.t}`;
      const outPath = path.join(OUT_DIR, s.file);
      await execFileAsync(CHROME, [
        '--headless=new',
        '--disable-gpu',
        '--disable-accelerated-2d-canvas',
        '--user-data-dir=/tmp/cua-headless-profile',
        '--no-first-run',
        '--no-default-browser-check',
        '--disable-extensions',
        '--disable-background-networking',
        '--disable-sync',
        '--window-size=1160,740',
        '--force-device-scale-factor=2',
        '--hide-scrollbars',
        `--screenshot=${outPath}`,
        url
      ], { timeout: 20000 });
      console.log(`Rendered ${s.file}`);
    }
  } finally {
    server.close();
  }
});

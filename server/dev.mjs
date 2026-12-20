// The groups server on your computer, with a local SQLite file, for trying the app
// against it and for the automatic tests: node server/dev.mjs [port] [file]
import http from 'node:http';
import { route } from './worker.js';
import { localD1 } from './d1-local.mjs';

const port = +(process.argv[2] || 8787), env = { DB: localD1(process.argv[3] || ':memory:') };
let shift = 0;      // the tests move the clock forward with POST /test/clock {"days": n}
http.createServer(async (req, res) => {
  const chunks = []; for await (const c of req) chunks.push(c);
  const body = Buffer.concat(chunks);
  if (req.url.replace(/^\/api/, '') === '/test/clock' && req.method === 'POST') { shift += (JSON.parse(body || '{}').days || 0) * 86400e3; res.end('{"ok":true}'); return; }
  const r = new Request(`http://127.0.0.1:${port}${req.url}`, { method: req.method, headers: req.headers, body: ['GET', 'HEAD'].includes(req.method) ? undefined : body });
  const out = await route(r, env, Date.now() + shift);
  res.writeHead(out.status, Object.fromEntries(out.headers)); res.end(Buffer.from(await out.arrayBuffer()));
  console.error(`groups: ${req.method} ${req.url} ${out.status}`);
}).listen(port, '127.0.0.1', () => console.error(`groups server on http://127.0.0.1:${port}`));

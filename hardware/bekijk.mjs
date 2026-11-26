// Toont het installatiedossier in de browser:  node hardware/bekijk.mjs  ->  http://localhost:8097
// (Dubbelklikken op installatiedossier.html werkt ook; dit is alleen handig om het via het netwerk te openen.)
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { extname, join, normalize } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('.', import.meta.url));
const types = { '.html': 'text/html; charset=utf-8', '.png': 'image/png', '.svg': 'image/svg+xml', '.json': 'application/json', '.stl': 'model/stl', '.md': 'text/plain; charset=utf-8' };

createServer(async (req, res) => {
  const path = decodeURIComponent(req.url.split('?')[0]);
  const file = normalize(join(root, path === '/' ? 'installatiedossier.html' : path));
  if (!file.startsWith(root)) { res.writeHead(403); return res.end(); }
  try {
    const data = await readFile(file);
    res.writeHead(200, { 'Content-Type': types[extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-cache' });
    res.end(data);
  } catch { res.writeHead(404); res.end('Niet gevonden'); }
}).listen(8097, () => console.log('Dossier op http://localhost:8097'));

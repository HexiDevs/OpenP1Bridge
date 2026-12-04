import { createServer } from 'node:http';
import { renderPng } from './render.mjs';

const port = Number(process.env.PORT) || 3000;
let cached = null;

const server = createServer(async (req, res) => {
  if (req.url !== '/' && req.url !== '/thumbnail.png') {
    res.statusCode = 404;
    res.end('Not found');
    return;
  }

  try {
    cached ??= await renderPng();
    res.setHeader('Content-Type', 'image/png');
    res.setHeader('Cache-Control', 'public, max-age=3600');
    res.end(cached);
  } catch (error) {
    console.error(error);
    res.statusCode = 500;
    res.end('Could not render thumbnail');
  }
});

server.listen(port, () => {
  console.log(`Thumbnail preview: http://localhost:${port}/thumbnail.png`);
});

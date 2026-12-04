import { renderPng } from '../render.mjs';

export const config = { runtime: 'nodejs' };

export default async function handler(_req, res) {
  try {
    const png = await renderPng();
    res.statusCode = 200;
    res.setHeader('Content-Type', 'image/png');
    res.setHeader('Cache-Control', 'public, max-age=31536000, immutable');
    res.end(png);
  } catch (error) {
    console.error(error);
    res.statusCode = 500;
    res.setHeader('Content-Type', 'application/json');
    res.end(JSON.stringify({ error: 'Could not render thumbnail' }));
  }
}

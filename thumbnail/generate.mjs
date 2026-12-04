import { writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { renderPng } from './render.mjs';

const root = dirname(fileURLToPath(import.meta.url));
const out = join(root, '..', 'photos', 'openp1bridge-thumbnail.png');

const png = await renderPng();
await writeFile(out, png);
console.log(`wrote ${out} (${(png.length / 1024).toFixed(0)} KiB)`);

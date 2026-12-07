/**
 * Minify the static site produced by @sveltejs/adapter-static.
 *
 * SvelteKit does not minify the generated HTML (or the inline scripts in
 * app.html that run before hydration). Because the ESP32 serves precompressed
 * `.gz`/`.br` variants, those are regenerated for every minified page so the
 * device never serves a stale, unminified copy.
 */
import { readdir, readFile, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { brotliCompressSync, constants, gzipSync } from 'node:zlib';
import { minify } from 'html-minifier-terser';

const buildDir = fileURLToPath(new URL('../build/', import.meta.url));

const MINIFY_OPTIONS = {
	collapseWhitespace: true,
	conservativeCollapse: true,
	removeComments: true,
	removeAttributeQuotes: true,
	removeRedundantAttributes: true,
	useShortDoctype: true,
	minifyCSS: true,
	minifyJS: {
		compress: { passes: 2 },
		mangle: true
	}
};

async function findHtmlFiles(dir) {
	const entries = await readdir(dir, { withFileTypes: true });
	const files = [];

	for (const entry of entries) {
		const path = join(dir, entry.name);
		if (entry.isDirectory()) {
			files.push(...(await findHtmlFiles(path)));
		} else if (entry.name.endsWith('.html')) {
			files.push(path);
		}
	}

	return files;
}

async function compress(file, contents) {
	const [gz, br] = await Promise.all([
		Promise.resolve(gzipSync(contents, { level: constants.Z_BEST_COMPRESSION })),
		Promise.resolve(brotliCompressSync(contents))
	]);

	await Promise.all([writeFile(`${file}.gz`, gz), writeFile(`${file}.br`, br)]);
}

const files = await findHtmlFiles(buildDir);
let before = 0;
let after = 0;

for (const file of files) {
	const html = await readFile(file, 'utf8');
	const minified = await minify(html, MINIFY_OPTIONS);

	await writeFile(file, minified);
	await compress(file, minified);

	before += Buffer.byteLength(html);
	after += Buffer.byteLength(minified);
}

const saved = before - after;
console.log(
	`Minified ${files.length} HTML files (${before} → ${after} bytes, ${((saved / before) * 100).toFixed(1)}% smaller)`
);

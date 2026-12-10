import { wuchale } from 'wuchale/vite';
import tailwindcss from '@tailwindcss/vite';
import adapter from '@sveltejs/adapter-static';
import { sveltekit } from '@sveltejs/kit/vite';
import { defineConfig } from 'vite';

const config = {
	pages: 'build',
	assets: 'build',
	fallback: '200.html',
	precompress: true,
	strict: true,
	kit: {
		alias: {
			'@/*': './path/to/lib/*'
		}
	}
};

export default defineConfig({
	plugins: [
		wuchale(),
		tailwindcss(),
		sveltekit({
			compilerOptions: {
				// Force runes mode for the project, except for libraries. Can be removed in svelte 6.
				runes: ({ filename }) =>
					filename.split(/[/\\]/).includes('node_modules') ? undefined : true
			},
			output: {
				bundleStrategy: 'single'
			},

			// adapter-auto only supports some environments, see https://svelte.dev/docs/kit/adapter-auto for a list.
			// If your environment is not supported, or you settled on a specific environment, switch out the adapter.
			// See https://svelte.dev/docs/kit/adapters for more information about adapters.

			adapter: adapter(config)
		})
	]
});

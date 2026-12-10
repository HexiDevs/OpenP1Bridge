// @ts-check
import { adapter as svelte } from '@wuchale/svelte';
import { defineConfig } from 'wuchale';
import { adapter as js } from 'wuchale/adapter-vanilla';

export default defineConfig({
	locales: ['nl', 'en'],
	adapters: {
		main: svelte({
			// This is a client-only SvelteKit app (ssr = false), so use the Svelte
			// loader instead of the SvelteKit SSR/server loader setup.
			loader: 'svelte'
		}),
		js: js({
			loader: 'vite',
			// Extract strings inside functions in settings.ts (validation messages etc.).
			files: ['src/lib/settings.ts']
		})
	}
});

<script lang="ts">
	import './layout.css';
	import { onMount } from 'svelte';
	import favicon from '#lib/assets/favicon.svg';
	import Header from '#lib/components/Header.svelte';
	import BottomNav from '#lib/components/BottomNav.svelte';
	import { bridge } from '#lib/stores/bridge.svelte.js';
	import { theme } from '#lib/stores/theme.svelte.js';
	import type { LayoutProps } from './$types';

	import { afterNavigate, onNavigate } from '$app/navigation';
	let { children }: LayoutProps = $props();

	const tabOrder = ['/', '/apparaten', '/instellingen'];

	function tabIndex(pathname: string): number {
		const index = tabOrder.findIndex((href) =>
			href === '/' ? pathname === '/' : pathname.startsWith(href)
		);
		return index === -1 ? 0 : index;
	}

	onMount(() => {
		theme.init();
		return bridge.retain();
	});

	// Slide tussen pagina's via de View Transitions API (valt terug op instant navigatie).
	onNavigate((navigation) => {
		if (typeof document.startViewTransition !== 'function') return;

		const from = navigation.from?.url.pathname ?? '/';
		const to = navigation.to?.url.pathname ?? '/';
		const direction = tabIndex(to) >= tabIndex(from) ? 1 : -1;
		document.documentElement.style.setProperty('--page-dir', String(direction));

		return new Promise<void>((resolve) => {
			document.startViewTransition(async () => {
				resolve();
				await navigation.complete;
			});
		});
	});

	afterNavigate(() => {
		if ('serviceWorker' in navigator) {
			void navigator.serviceWorker.getRegistration().then((registration) => registration?.update());
		}
	});
</script>

<svelte:head>
	<link rel="icon" href={favicon} />
</svelte:head>

<div class="min-h-dvh">
	<div
		class="mx-auto flex min-h-dvh max-w-lg flex-col bg-slate-50 font-sans text-slate-900 shadow-md dark:bg-zinc-900 dark:text-zinc-100"
	>
		<Header />

		<main class="page-view sCpace-y-4 flex-1 px-2 pt-3 pb-24">
			{@render children()}
		</main>

		<BottomNav />
	</div>
</div>

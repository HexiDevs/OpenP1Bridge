<script lang="ts">
	import './layout.css';
	import { onMount } from 'svelte';
	import favicon from '#lib/assets/favicon.svg';
	import Header from '#lib/components/Header.svelte';
	import BottomNav from '#lib/components/BottomNav.svelte';
	import RestartOverlay from '#lib/components/RestartOverlay.svelte';
	import { bridge } from '#lib/stores/bridge.svelte.js';
	import { theme } from '#lib/stores/theme.svelte.js';
	import type { LayoutProps } from './$types';

	import { afterNavigate, onNavigate } from '$app/navigation';
	import { page } from '$app/state';
	let { children }: LayoutProps = $props();

	const tabOrder = ['/', '/apparaten', '/instellingen'];

	// Detailpagina's (bijv. /instellingen/naam) tonen geen bottomnavigatie.
	const isDetail = $derived(/^\/instellingen\/[^/]+/.test(page.url.pathname));

	function tabIndex(pathname: string): number {
		const index = tabOrder.findIndex((href) =>
			href === '/' ? pathname === '/' : pathname.startsWith(href)
		);
		return index === -1 ? 0 : index;
	}

	function isDetailPath(pathname: string): boolean {
		return /^\/instellingen\/[^/]+/.test(pathname);
	}

	onMount(() => {
		bridge.init();
		theme.init();
		return bridge.retain();
	});

	// Slide tussen pagina's via de View Transitions API (valt terug op instant navigatie).
	onNavigate((navigation) => {
		if (typeof document.startViewTransition !== 'function') return;

		const from = navigation.from?.url.pathname ?? '/';
		const to = navigation.to?.url.pathname ?? '/';

		// Alleen detailnavigatie gebruikt de drawer-overgang; tabs houden de standaard overgang.
		const toDetail = isDetailPath(to);
		const fromDetail = isDetailPath(from);
		const isDrawer = toDetail || fromDetail;
		const direction = isDrawer
			? toDetail && !fromDetail
				? 1
				: -1
			: tabIndex(to) >= tabIndex(from)
				? 1
				: -1;

		const root = document.documentElement;
		root.classList.toggle('drawer-transition', isDrawer);

		if (isDrawer) {
			// Drawer-gevoel: vooruit schuift de nieuwe pagina van rechts naar binnen,
			// terug schuift de oude pagina naar rechts weg. De andere laag blijft stil.
			const forward = direction > 0;
			root.style.setProperty('--enter-from', forward ? '100%' : '0%');
			root.style.setProperty('--exit-to', forward ? '0%' : '100%');
			root.style.setProperty('--old-z', forward ? '0' : '2');
			root.style.setProperty('--new-z', forward ? '2' : '0');
		}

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

		<main class={`page-view sCpace-y-4 flex-1 px-2 pt-3 ${isDetail ? 'pb-8' : 'pb-24'}`}>
			{@render children()}
		</main>

		{#if !isDetail}
			<BottomNav />
		{/if}
	</div>
</div>

<RestartOverlay />

<script lang="ts">
	import './layout.css';
	import { onMount } from 'svelte';
	import favicon from '#lib/assets/favicon.svg';
	import Header from '#lib/components/Header.svelte';
	import BottomNav from '#lib/components/BottomNav.svelte';
	import RestartOverlay from '#lib/components/RestartOverlay.svelte';
	import { bridge } from '#lib/stores/bridge.svelte.js';
	import { locale } from '#lib/stores/locale.svelte.js';
	import { theme } from '#lib/stores/theme.svelte.js';
	import type { LayoutProps } from './$types';

	// Register the client catalogs and load the stored locale before rendering.
	import '../locales/main.loader.svelte.js';
	import '../locales/js.loader.js';

	import { afterNavigate, goto, onNavigate } from '$app/navigation';
	import { page } from '$app/state';
	let { children }: LayoutProps = $props();

	const tabOrder = ['/', '/apparaten', '/instellingen'];

	// Vertalingen worden pas getoond als het catalogusbestand geladen is. Het
	// laadscherm in app.html verbergt de pagina totdat dit klaar is.
	let translationsReady = $state(false);

	$effect(() => {
		const target = locale.current;
		void locale
			.load()
			.then(() => {
				if (locale.current === target) translationsReady = true;
			})
			.catch(() => {
				// Toon de app liever met de bronteksten dan helemaal niet.
				translationsReady = true;
			});
	});

	// Detailpagina's (bijv. /instellingen/naam) tonen geen bottomnavigatie.
	const isDetail = $derived(/^\/instellingen\/[^/]+/.test(page.url.pathname));
	const isLogin = $derived(page.url.pathname === '/login');

	function tabIndex(pathname: string): number {
		const index = tabOrder.findIndex((href) =>
			href === '/' ? pathname === '/' : pathname.startsWith(href)
		);
		return index === -1 ? 0 : index;
	}

	function isDetailPath(pathname: string): boolean {
		return /^\/instellingen\/[^/]+/.test(pathname);
	}

	// Het statische laadscherm staat in app.html en verbergt de lege pagina
	// terwijl de (grote) JS-bundel nog laadt. Daarna blijft het staan tot de
	// WebSocket daadwerkelijk open is; bij een onbereikbaar apparaat toont het
	// na een time-out een foutmelding met een herlaadknop.
	const SPLASH_TIMEOUT_MS = 12_000;
	let splashTimer: ReturnType<typeof setTimeout> | null = null;

	type SplashHelpers = Window & {
		__dismissBootSplash?: () => void;
		__showBootSplashError?: () => void;
	};

	function dismissBootSplash(): void {
		if (typeof window === 'undefined') return;
		(window as SplashHelpers).__dismissBootSplash?.();
	}

	function showBootSplashError(): void {
		if (typeof window === 'undefined') return;
		(window as SplashHelpers).__showBootSplashError?.();
	}

	// Zodra de verbinding (voor het eerst) opent en de lockstatus bekend is,
	// verdwijnt het laadscherm. Een latere herverbinding zet het niet terug.
	$effect(() => {
		if (bridge.connected && bridge.authResolved) dismissBootSplash();
	});

	// De loginpagina is de enige pagina die zonder passcode bereikbaar is.
	$effect(() => {
		const path = page.url.pathname;
		if (bridge.locked && path !== '/login') {
			void goto('/login', { replaceState: true });
		} else if (bridge.authResolved && !bridge.locked && path === '/login') {
			void goto('/', { replaceState: true });
		}
	});

	onMount(() => {
		bridge.init();
		theme.init();
		locale.apply();

		if (bridge.connected && bridge.authResolved) {
			dismissBootSplash();
		} else {
			splashTimer = setTimeout(() => {
				splashTimer = null;
				if (!bridge.connected || !bridge.authResolved) showBootSplashError();
			}, SPLASH_TIMEOUT_MS);
		}

		return () => {
			if (splashTimer) {
				clearTimeout(splashTimer);
				splashTimer = null;
			}
		};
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
			try {
				document.startViewTransition(async () => {
					resolve();
					try {
						await navigation.complete;
					} catch {
						// Navigation was superseded; nothing left to wait for.
					}
				});
			} catch {
				// A transition is already running or the API refused; navigate
				// instantly rather than letting the navigation fail.
				resolve();
			}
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
	{#if translationsReady && bridge.authResolved && (!bridge.locked || isLogin)}
		<div
			class="mx-auto flex min-h-dvh max-w-lg flex-col bg-slate-50 font-sans text-slate-900 shadow-md dark:bg-zinc-900 dark:text-zinc-100"
		>
			<Header />

			<main class={`page-view flex-1 px-2 pt-3 ${isDetail || isLogin ? 'pb-8' : 'pb-24'}`}>
				{@render children()}
			</main>

			{#if !isDetail && !isLogin}
				<BottomNav />
			{/if}
		</div>
	{/if}
</div>

<RestartOverlay />

<script lang="ts">
	import { goto } from '$app/navigation';
	import { page } from '$app/state';
	import AltArrowLeftLinearIcon from '@solar-icons/svelte/linear/alt-arrow-left';
	import MoonLineDuotoneIcon from '@solar-icons/svelte/line-duotone/moon';
	import PowerLineDuotoneIcon from '@solar-icons/svelte/line-duotone/power';
	import Sun2LineDuotoneIcon from '@solar-icons/svelte/line-duotone/sun-2';
	import { cn } from 'tailwind-variants';
	import LanguageMenu from '#lib/components/LanguageMenu.svelte';
	import { getSettings } from '#lib/settings.js';
	import { bridge } from '#lib/stores/bridge.svelte.js';
	import { theme } from '#lib/stores/theme.svelte.js';

	const settingId = $derived.by(() => {
		const path = page.url.pathname;
		if (!path.startsWith('/instellingen/')) return null;
		return path.split('/').filter(Boolean)[1] ?? null;
	});

	const setting = $derived(settingId ? getSettings()[settingId] : undefined);
	// Detail pages that are not regular settings and need their own title.
	const customDetailTitles: Record<string, string> = { toegangscode: 'Toegangscode' };
	const customTitle = $derived(settingId ? customDetailTitles[settingId] : undefined);
	// The logs page is a detail page too (it has its own back button/title).
	const isLogs = $derived(page.url.pathname === '/instellingen/logs');
	const isDetail = $derived(!!setting || !!customTitle || isLogs);

	const title = $derived.by(() => {
		if (setting) return setting.label;
		if (customTitle) return customTitle;
		if (isLogs) return 'Logs';
		const path = page.url.pathname;
		if (path === '/login') return 'Inloggen';
		if (path.startsWith('/apparaten')) return 'Apparaten';
		if (path.startsWith('/instellingen')) return 'Instellingen';
		return 'Status';
	});

	// Op Instellingen staat de bridge-schakelaar al in de pagina zelf; op de
	// loginpagina is er nog niets om te bedienen.
	const showPowerButton = $derived(
		!page.url.pathname.startsWith('/instellingen') && page.url.pathname !== '/login'
	);

	function goBack() {
		if (typeof window !== 'undefined' && window.history.length > 1) {
			window.history.back();
		} else {
			void goto('/instellingen');
		}
	}
</script>

<header
	class={cn(
		'flex items-center justify-between gap-3 bg-[#00bc7d] px-4 pt-5 text-white',
		page.url.pathname == '/' ? 'pb-12' : 'pb-2'
	)}
>
	<div class="flex min-w-0 items-center gap-1">
		{#if isDetail}
			<button
				type="button"
				onclick={goBack}
				aria-label="Terug"
				title="Terug"
				class="-ml-2 flex size-9 shrink-0 items-center justify-center rounded-full text-white transition-colors outline-none hover:bg-white/15 focus-visible:ring-2 focus-visible:ring-white/70 active:bg-white/25"
			>
				<AltArrowLeftLinearIcon size={22} />
			</button>
		{/if}
		<h1 class="truncate font-display text-lg tracking-wide uppercase">{title}</h1>
	</div>

	<div class="flex shrink-0 items-center gap-2">
		{#if showPowerButton}
			<button
				type="button"
				onclick={() => bridge.toggle()}
				aria-pressed={bridge.enabled}
				aria-label={bridge.enabled ? 'Bridge uitschakelen' : 'Bridge inschakelen'}
				title={bridge.enabled ? 'Bridge uitschakelen' : 'Bridge inschakelen'}
				class={cn(
					'flex size-9 shrink-0 items-center justify-center rounded-full transition-colors outline-none focus-visible:ring-2 focus-visible:ring-white/70',
					bridge.enabled
						? 'bg-white text-emerald-600 shadow-xs hover:bg-white/90 active:bg-white/80'
						: 'bg-white/15 text-white/70 hover:bg-white/25 active:bg-white/30'
				)}
			>
				<PowerLineDuotoneIcon size={20} />
			</button>
		{/if}

		<LanguageMenu />

		<button
			type="button"
			onclick={() => theme.toggle()}
			aria-pressed={theme.dark}
			aria-label={theme.dark ? 'Schakel naar lichte modus' : 'Schakel naar donkere modus'}
			title={theme.dark ? 'Lichte modus' : 'Donkere modus'}
			class="-mr-1 flex size-9 shrink-0 items-center justify-center rounded-full bg-white/15 text-white transition-colors outline-none hover:bg-white/25 focus-visible:ring-2 focus-visible:ring-white/70 active:bg-white/30"
		>
			{#if theme.dark}
				<Sun2LineDuotoneIcon size={20} />
			{:else}
				<MoonLineDuotoneIcon size={20} />
			{/if}
		</button>
	</div>
</header>

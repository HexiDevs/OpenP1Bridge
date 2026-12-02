<script lang="ts">
	import { resolve } from '$app/paths';
	import { page } from '$app/state';
	import BoltBoldDuotoneIcon from '@solar-icons/svelte/bold-duotone/bolt';
	import BoltLinearIcon from '@solar-icons/svelte/linear/bolt';
	import CpuBoltBoldDuotoneIcon from '@solar-icons/svelte/bold-duotone/cpu-bolt';
	import CpuBoltLinearIcon from '@solar-icons/svelte/linear/cpu-bolt';
	import SettingsBoldDuotoneIcon from '@solar-icons/svelte/bold-duotone/settings';
	import SettingsLinearIcon from '@solar-icons/svelte/linear/settings';
	import type { NavTab } from '#lib/types.js';

	const tabs: { id: NavTab; label: string; href: '/' | '/apparaten' | '/instellingen' }[] = [
		{ id: 'status', label: 'Status', href: '/' },
		// { id: 'apparaten', label: 'Apparaten', href: '/apparaten' },
		{ id: 'instellingen', label: 'Instellingen', href: '/instellingen' }
	];

	function isTabActive(href: string, pathname: string): boolean {
		if (href === '/') return pathname === '/';
		return pathname.startsWith(href);
	}
</script>

<nav
	aria-label="Hoofdnavigatie"
	class="fixed inset-x-0 bottom-0 z-20 mx-auto max-w-lg border-t border-white/10 bg-[#2d303f] text-slate-300"
>
	<div class="grid grid-cols-2 px-2 pb-[env(safe-area-inset-bottom)]">
		{#each tabs as tab (tab.id)}
			{@const isActive = isTabActive(tab.href, page.url.pathname)}
			<a
				href={resolve(tab.href)}
				class={`relative flex flex-col items-center justify-center gap-1 py-2.5 text-[11px] font-medium transition-colors ${
					isActive ? 'text-emerald-400' : 'text-slate-400 hover:text-white'
				}`}
			>
				{#if isActive}
					<span
						class="absolute top-0 right-4 left-4 h-0.5 rounded-full bg-emerald-400"
						aria-hidden="true"
					></span>
				{/if}

				{#if tab.id === 'status'}
					{#if isActive}
						<BoltBoldDuotoneIcon size={20} />
					{:else}
						<BoltLinearIcon size={20} />
					{/if}
				{:else if tab.id === 'apparaten'}
					{#if isActive}
						<CpuBoltBoldDuotoneIcon size={20} />
					{:else}
						<CpuBoltLinearIcon size={20} />
					{/if}
				{:else if isActive}
					<SettingsBoldDuotoneIcon size={20} />
				{:else}
					<SettingsLinearIcon size={20} />
				{/if}

				<span>{tab.label}</span>
			</a>
		{/each}
	</div>
</nav>

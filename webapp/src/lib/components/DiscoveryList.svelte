<script lang="ts">
	import CheckCircleLinearIcon from '@solar-icons/svelte/linear/check-circle';
	import MagnifierLinearIcon from '@solar-icons/svelte/linear/magnifier';
	import RefreshLinearIcon from '@solar-icons/svelte/linear/refresh';
	import type { DiscoveredOption } from '#lib/types.js';

	interface Props {
		title: string;
		options: DiscoveredOption[];
		/** Current value: one id, or a comma-separated list when `multiple`. */
		value: string;
		onselect: (value: string) => void;
		loading: boolean;
		onRefresh: () => void;
		emptyText: string;
		loadingText?: string;
		/** Amber notice shown above the list (e.g. pending settings in use). */
		warning?: string | null;
		/** Allow selecting several rows (value becomes a comma-separated list). */
		multiple?: boolean;
	}

	let {
		title,
		options,
		value,
		onselect,
		loading,
		onRefresh,
		emptyText,
		loadingText = 'Zoeken...',
		warning = null,
		multiple = false
	}: Props = $props();

	// The selected ids, parsed from the comma-separated value.
	const selected = $derived(
		value
			.split(',')
			.map((part) => part.trim())
			.filter(Boolean)
	);

	function choose(optionValue: string) {
		if (!multiple) {
			onselect(optionValue);
			return;
		}
		const current = selected;
		const next = current.includes(optionValue)
			? current.filter((value) => value !== optionValue)
			: [...current, optionValue];
		onselect(next.join(', '));
	}

	// A search box only makes sense once the list is long enough to scan.
	const SEARCH_THRESHOLD = 8;
	let query = $state('');

	const filtered = $derived.by(() => {
		const term = query.trim().toLowerCase();
		if (!term) return options;
		return options.filter((option) =>
			`${option.label} ${option.hint ?? ''} ${option.value}`.toLowerCase().includes(term)
		);
	});

	const showSearch = $derived(options.length > SEARCH_THRESHOLD);
</script>

<div class="space-y-2">
	<div class="flex items-center justify-between gap-3">
		<h2 class="text-sm font-semibold text-foreground">{title}</h2>
		<button
			type="button"
			onclick={onRefresh}
			disabled={loading}
			class="flex items-center gap-1.5 text-xs font-medium text-[#00bc7d] transition-colors outline-none disabled:text-muted-foreground"
		>
			<RefreshLinearIcon size={14} class={loading ? 'animate-spin' : ''} />
			{loading ? 'Zoeken...' : 'Opnieuw zoeken'}
		</button>
	</div>

	{#if warning}
		<div class="rounded-sm border border-amber-500/30 bg-amber-500/10 px-3 py-2">
			<p class="text-[11px] leading-relaxed text-amber-700 dark:text-amber-300">{warning}</p>
		</div>
	{/if}

	{#if showSearch}
		<div class="relative">
			<MagnifierLinearIcon
				size={15}
				class="pointer-events-none absolute top-1/2 left-3 -translate-y-1/2 text-muted-foreground"
			/>
			<input
				type="text"
				bind:value={query}
				placeholder="Zoeken..."
				class="h-10 w-full rounded-sm border border-border bg-card pr-3 pl-9 text-sm text-foreground transition-colors outline-none placeholder:text-muted-foreground focus:border-[#00bc7d]"
			/>
		</div>
	{/if}

	{#if options.length === 0 && loading}
		<p class="py-6 text-center text-xs text-muted-foreground">{loadingText}</p>
	{:else if options.length === 0}
		<p class="py-6 text-center text-xs text-muted-foreground">{emptyText}</p>
	{:else if filtered.length === 0}
		<p class="py-6 text-center text-xs text-muted-foreground">Geen resultaten.</p>
	{:else}
		<div class="grid gap-2">
			{#each filtered as option (option.value)}
				{@const isSelected = selected.includes(option.value)}
				<button
					type="button"
					onclick={() => choose(option.value)}
					class={`flex items-center justify-between gap-3 rounded-sm border px-4 py-3 text-left text-sm transition-colors ${
						isSelected
							? 'border-[#00bc7d] bg-[#00bc7d]/10 text-foreground'
							: 'border-border bg-card text-muted-foreground'
					}`}
				>
					<span class="flex min-w-0 flex-col">
						<span class="truncate font-medium">{option.label || option.value}</span>
						{#if option.hint}
							<span class="truncate text-[11px] text-muted-foreground">{option.hint}</span>
						{/if}
					</span>
					{#if isSelected}
						<CheckCircleLinearIcon size={18} class="shrink-0 text-[#00bc7d]" />
					{/if}
				</button>
			{/each}
		</div>
	{/if}
</div>

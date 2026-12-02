<script lang="ts">
	import { untrack } from 'svelte';
	import { goto } from '$app/navigation';
	import { page } from '$app/state';
	import CheckCircleLinearIcon from '@solar-icons/svelte/linear/check-circle';
	import LockLinearIcon from '@solar-icons/svelte/linear/lock';
	import RefreshLinearIcon from '@solar-icons/svelte/linear/refresh';
	import WiFiHighLinearIcon from '@solar-icons/svelte/linear/wi-fi-high';
	import WiFiLowLinearIcon from '@solar-icons/svelte/linear/wi-fi-low';
	import WiFiNoneLinearIcon from '@solar-icons/svelte/linear/wi-fi-none';
	import { settings } from '#lib/settings.js';
	import type { WifiNetwork } from '#lib/types.js';

	const settingId = $derived(page.params.setting ?? '');
	const def = $derived(settings[settingId]);

	let draft = $state(untrack(() => settings[settingId]?.get() ?? ''));
	let saved = $state(false);
	let error = $state<string | null>(null);

	let networks = $state<WifiNetwork[]>([]);
	let scanning = $state(false);

	// Reset het formulier wanneer je naar een andere instelling navigeert.
	let lastId = untrack(() => settingId);
	$effect(() => {
		const id = settingId;
		if (id !== lastId) {
			lastId = id;
			draft = settings[id]?.get() ?? '';
			saved = false;
			error = null;
			networks = [];
		}
	});

	// Start automatisch een scan voor instellingen die dat ondersteunen (bijv. de SSID).
	$effect(() => {
		if (def?.scan) {
			void scan();
		}
	});

	const dirty = $derived(def ? draft !== def.get() : false);

	function signalIcon(rssi: number) {
		if (rssi >= -60) return WiFiHighLinearIcon;
		if (rssi >= -75) return WiFiLowLinearIcon;
		return WiFiNoneLinearIcon;
	}

	async function scan() {
		if (!def?.scan) return;

		scanning = true;
		try {
			networks = await def.scan();
		} finally {
			scanning = false;
		}
	}

	function validate(): string | null {
		if (!def) return 'Onbekende instelling';
		if (def.required && draft.trim() === '') return 'Dit veld is verplicht';
		if (def.type === 'number') {
			const value = Number(draft);
			if (!Number.isFinite(value)) return 'Voer een geldig getal in';
			if (def.min !== undefined && value < def.min) return `Minimaal ${def.min}`;
			if (def.max !== undefined && value > def.max) return `Maximaal ${def.max}`;
		}
		if (def.validate) {
			const message = def.validate(draft);
			if (message) return message;
		}
		return null;
	}

	function save() {
		if (!def) return;

		const message = validate();
		if (message) {
			error = message;
			return;
		}

		def.save(draft);
		draft = def.get();
		error = null;
		saved = true;

		setTimeout(() => goto('/instellingen'), 550);
	}
</script>

<svelte:head>
	<title>{def ? def.label : 'Instelling'} · OpenP1Bridge</title>
</svelte:head>

{#if !def}
	<div class="px-2 py-12 text-center">
		<p class="text-sm font-medium text-foreground">Instelling niet gevonden</p>
		<a href="/instellingen" class="mt-2 inline-block text-xs text-[#00bc7d]">
			Terug naar instellingen
		</a>
	</div>
{:else}
	<div class="space-y-5 px-2 pt-2">
		<p class="text-xs leading-relaxed text-muted-foreground">{def.description}</p>

		{#if def.type === 'select'}
			<div class="grid gap-2">
				{#each def.options ?? [] as option (option.value)}
					<button
						type="button"
						onclick={() => (draft = option.value)}
						class={`flex items-center justify-between rounded-xl border px-4 py-3 text-left text-sm transition-colors ${
							draft === option.value
								? 'border-[#00bc7d] bg-[#00bc7d]/10 text-foreground'
								: 'border-border bg-card text-muted-foreground'
						}`}
					>
						<span>{option.label}</span>
						{#if draft === option.value}
							<CheckCircleLinearIcon size={18} class="text-[#00bc7d]" />
						{/if}
					</button>
				{/each}
			</div>
		{:else}
			<div class="space-y-1.5">
				<div class="relative">
					<input
						type={def.secret ? 'password' : def.type === 'number' ? 'number' : 'text'}
						bind:value={draft}
						placeholder={def.placeholder}
						min={def.min}
						max={def.max}
						inputmode={def.type === 'number' ? 'numeric' : undefined}
						class="w-full rounded-xl border border-border bg-card px-4 py-3 text-sm text-foreground shadow-sm transition-shadow outline-none placeholder:text-muted-foreground/60 focus:border-[#00bc7d] focus:ring-2 focus:ring-[#00bc7d]/30 dark:shadow-none dark:ring-1 dark:ring-border"
					/>
					{#if def.unit}
						<span
							class="pointer-events-none absolute top-1/2 right-4 -translate-y-1/2 text-xs text-muted-foreground"
						>
							{def.unit}
						</span>
					{/if}
				</div>

				{#if def.type === 'number' && (def.min !== undefined || def.max !== undefined)}
					<p class="text-[11px] text-muted-foreground">
						{#if def.min !== undefined && def.max !== undefined}
							Bereik: {def.min}–{def.max}
						{:else if def.min !== undefined}
							Minimaal {def.min}
						{:else}
							Maximaal {def.max}
						{/if}
					</p>
				{/if}
			</div>

			{#if def.scan}
				<div class="space-y-2">
					<div class="flex items-center justify-between gap-3">
						<h2 class="text-sm font-semibold text-foreground">Beschikbare netwerken</h2>
						<button
							type="button"
							onclick={scan}
							disabled={scanning}
							class="flex items-center gap-1.5 text-xs font-medium text-[#00bc7d] transition-colors outline-none disabled:text-muted-foreground"
						>
							<RefreshLinearIcon size={14} class={scanning ? 'animate-spin' : ''} />
							{scanning ? 'Zoeken...' : 'Opnieuw zoeken'}
						</button>
					</div>

					{#if networks.length === 0 && scanning}
						<p class="py-6 text-center text-xs text-muted-foreground">Netwerken zoeken...</p>
					{:else if networks.length === 0}
						<p class="py-6 text-center text-xs text-muted-foreground">Geen netwerken gevonden.</p>
					{:else}
						<div class="grid gap-2">
							{#each networks as network (network.ssid)}
								{@const SignalIcon = signalIcon(network.rssi)}
								<button
									type="button"
									onclick={() => (draft = network.ssid)}
									class={`flex items-center justify-between gap-3 rounded-xl border px-4 py-3 text-left text-sm transition-colors ${
										draft === network.ssid
											? 'border-[#00bc7d] bg-[#00bc7d]/10 text-foreground'
											: 'border-border bg-card text-muted-foreground'
									}`}
								>
									<span class="flex min-w-0 items-center gap-2">
										<SignalIcon size={16} class="shrink-0" />
										<span class="truncate">{network.ssid}</span>
										{#if network.secure}
											<LockLinearIcon size={12} class="shrink-0 text-muted-foreground" />
										{/if}
									</span>
									<span class="flex shrink-0 items-center gap-2">
										<span class="text-[11px] text-muted-foreground tabular-nums">
											{network.rssi} dBm
										</span>
										{#if draft === network.ssid}
											<CheckCircleLinearIcon size={18} class="text-[#00bc7d]" />
										{/if}
									</span>
								</button>
							{/each}
						</div>
					{/if}
				</div>
			{/if}
		{/if}

		{#if error}
			<p class="text-xs font-medium text-rose-600 dark:text-rose-400">{error}</p>
		{/if}

		<p class="text-[11px] leading-relaxed text-muted-foreground">
			Wijzigingen worden pas toegepast nadat je de bridge herstart.
		</p>

		<button
			type="button"
			onclick={save}
			disabled={!dirty}
			class={`h-11 w-full rounded-xl text-sm font-semibold transition-colors ${
				dirty
					? 'bg-[#00bc7d] text-white hover:bg-[#00a86f] active:bg-[#009663]'
					: 'bg-muted text-muted-foreground'
			}`}
		>
			{saved ? 'Opgeslagen' : 'Opslaan'}
		</button>
	</div>
{/if}

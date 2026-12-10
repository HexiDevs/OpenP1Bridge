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
	import {
		InputGroup,
		InputGroupAddon,
		InputGroupInput,
		InputGroupText
	} from '#lib/components/ui/input-group/index.js';
	import { Button } from '#lib/components/ui/button/index.js';
	import DiscoveryList from '#lib/components/DiscoveryList.svelte';
	import { getSettings } from '#lib/settings.js';
	import { bridge } from '#lib/stores/bridge.svelte.js';
	import type { DiscoveryResult, WifiNetwork } from '#lib/types.js';

	const settingId = $derived(page.params.setting ?? '');
	const def = $derived(getSettings()[settingId]);
	const lockedAdvanced = $derived(!!def?.advanced && !bridge.advancedUnlocked);
	const visibleOptions = $derived(
		(def?.options ?? []).filter((option) => !option.advanced || bridge.advancedUnlocked)
	);

	let draft = $state(untrack(() => getSettings()[settingId]?.get() ?? ''));
	let saved = $state(false);
	let error = $state<string | null>(null);

	let networks = $state<WifiNetwork[]>([]);
	let scanning = $state(false);

	let discovery = $state<DiscoveryResult>({ options: [] });
	let discovering = $state(false);

	// Reset het formulier wanneer je naar een andere instelling navigeert.
	let lastId = untrack(() => settingId);
	$effect(() => {
		const id = settingId;
		if (id !== lastId) {
			lastId = id;
			draft = untrack(() => getSettings()[id]?.get() ?? '');
			saved = false;
			error = null;
			networks = [];
			discovery = { options: [] };
		}
	});

	// Start automatisch een scan/discovery voor instellingen die dat ondersteunen.
	$effect(() => {
		if (def?.scan) {
			void scan();
		}
		if (def?.discover) {
			void discover();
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

	async function discover() {
		if (!def?.discover) return;

		discovering = true;
		try {
			discovery = await def.discover();
		} finally {
			discovering = false;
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

		// Return to the settings page we came from, preserving its scroll
		// position (history.back restores it). Fall back to the top when there is
		// no history to go back to.
		setTimeout(() => {
			if (typeof window !== 'undefined' && window.history.length > 1) {
				window.history.back();
			} else {
				void goto('/instellingen');
			}
		}, 550);
	}

	/** Store an empty value so the device forgets the secret. */
	function clearSecret() {
		if (!def?.secret) return;
		draft = '';
		save();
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
{:else if lockedAdvanced}
	<div class="flex flex-col items-center gap-3 px-2 py-16 text-center">
		<span
			class="flex size-12 items-center justify-center rounded-full bg-muted text-muted-foreground"
		>
			<LockLinearIcon size={22} />
		</span>
		<p class="text-sm font-medium text-foreground">Deze instelling is geavanceerd</p>
		<p class="max-w-xs text-xs leading-relaxed text-muted-foreground">
			Ontgrendel de geavanceerde instellingen op de overzichtspagina om hier wijzigingen te kunnen
			maken.
		</p>
		<a
			href="/instellingen"
			class="mt-1 rounded-sm border border-border px-3 py-1.5 text-xs font-medium text-foreground transition-colors hover:bg-muted"
		>
			Terug naar instellingen
		</a>
	</div>
{:else}
	<div class="space-y-2 px-2">
		<p class="text-xs leading-relaxed text-muted-foreground">{def.description}</p>

		{#if def.type === 'select'}
			<div class="grid gap-2">
				{#each visibleOptions as option (option.value)}
					<button
						type="button"
						onclick={() => (draft = option.value)}
						class={`flex items-center justify-between rounded-sm border px-4 py-3 text-left text-sm transition-colors ${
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
				<InputGroup class="h-11 rounded-sm bg-card">
					<InputGroupInput
						type={def.secret ? 'password' : def.type === 'number' ? 'number' : 'text'}
						bind:value={draft}
						placeholder={def.placeholder}
						min={def.min}
						max={def.max}
						inputmode={def.type === 'number' ? 'numeric' : undefined}
						class="px-4 text-sm"
					/>
					{#if def.unit}
						<InputGroupAddon align="inline-end">
							<InputGroupText>{def.unit}</InputGroupText>
						</InputGroupAddon>
					{/if}
				</InputGroup>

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

				{#if def.secret}
					<p class="text-[11px] leading-relaxed text-muted-foreground">
						{def.isSet?.()
							? 'Er is een waarde ingesteld. Laat leeg om die te behouden, of vul een nieuwe waarde in om die te vervangen.'
							: ''}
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
									class={`flex items-center justify-between gap-3 rounded-sm border px-4 py-3 text-left text-sm transition-colors ${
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

			{#if def.discover}
				<DiscoveryList
					title={def.discoverTitle ?? 'Gevonden apparaten'}
					options={discovery.options}
					value={draft}
					onselect={(value: string) => (draft = value)}
					multiple={def.multiple ?? false}
					loading={discovering}
					onRefresh={discover}
					loadingText={def.discoverTitle ? 'Sensoren zoeken...' : 'Apparaten zoeken...'}
					emptyText={def.discoverTitle
						? 'Geen sensoren gevonden.'
						: 'Geen apparaten gevonden via mDNS.'}
					warning={discovery.warning}
				/>
			{/if}
		{/if}

		{#if error}
			<p class="text-xs font-medium text-rose-600 dark:text-rose-400">{error}</p>
		{/if}

		<Button
			type="button"
			onclick={save}
			disabled={!dirty}
			size="lg"
			class={`mb-2! h-11 w-full rounded-sm text-sm font-semibold ${
				dirty
					? 'bg-[#00bc7d] text-white hover:bg-[#00a86f] active:bg-[#009663]'
					: 'bg-muted text-muted-foreground'
			}`}
		>
			{saved ? 'Opgeslagen' : 'Opslaan'}
		</Button>

		{#if def.secret && def.isSet?.()}
			<button
				type="button"
				onclick={clearSecret}
				class="mb-2 w-full rounded-sm border border-rose-500/30 px-4 py-2.5 text-sm font-medium text-rose-600 transition-colors hover:bg-rose-500/10 dark:text-rose-400"
			>
				Waarde wissen
			</button>
		{/if}

		<p class="text-center text-[11px] leading-relaxed text-muted-foreground">
			Wijzigingen worden pas toegepast nadat je de bridge herstart.
		</p>
	</div>
{/if}

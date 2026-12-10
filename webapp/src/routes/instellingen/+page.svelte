<script lang="ts">
	import LockLinearIcon from '@solar-icons/svelte/linear/lock';
	import PowerLinearIcon from '@solar-icons/svelte/linear/power';
	import RestartLinearIcon from '@solar-icons/svelte/linear/restart';
	import UploadLinearIcon from '@solar-icons/svelte/linear/upload';
	import { resolve } from '$app/paths';
	import { onMount } from 'svelte';
	import {
		Dialog,
		DialogContent,
		DialogDescription,
		DialogHeader,
		DialogTitle
	} from '#lib/components/ui/dialog/index.js';
	import SettingsLink from '#lib/components/SettingsLink.svelte';
	import SettingsRow from '#lib/components/SettingsRow.svelte';
	import SettingsToggle from '#lib/components/SettingsToggle.svelte';
	import { bridge } from '#lib/stores/bridge.svelte.js';
	import {
		formatP1Source,
		formatSunSpecType,
		getSettings,
		isAdvancedP1Source,
		p1SourceFields,
		settingValue,
		sunspecTypeFields
	} from '#lib/settings.js';

	let otaFileInput: HTMLInputElement | undefined = $state();
	let advancedDialogOpen = $state(false);
	let clearDialogOpen = $state(false);
	let factoryResetOpen = $state(false);

	// Remember the scroll position so returning from a setting detail page lands
	// on the section you were editing.
	const SCROLL_KEY = 'settings-scroll';
	onMount(() => {
		bridge.restoreAdvanced();
		const saved = Number(sessionStorage.getItem(SCROLL_KEY) ?? '0');
		if (saved > 0) {
			requestAnimationFrame(() => window.scrollTo(0, saved));
		}
		const onScroll = () => sessionStorage.setItem(SCROLL_KEY, String(window.scrollY));
		window.addEventListener('scroll', onScroll, { passive: true });
		return () => window.removeEventListener('scroll', onScroll);
	});

	const p1Source = $derived(bridge.pending.p1Source ?? bridge.p1Source);
	const sunspecType = $derived(bridge.pending.sunspecType ?? bridge.sunspecType);
	const ipMode = $derived(bridge.pending.ipMode ?? bridge.ipMode);
	const apMode = $derived(bridge.pending.apMode ?? bridge.apMode);
	const espnowLr = $derived(bridge.pending.espnowLr ?? bridge.espnowLr);
	const mqttEnabled = $derived(bridge.pending.mqttEnabled ?? bridge.mqttEnabled);
	const mqttHomeAssistant = $derived(bridge.pending.mqttHomeAssistant ?? bridge.mqttHomeAssistant);
	const mqttBaseTopic = $derived(bridge.pending.mqttBaseTopic ?? bridge.mqttBaseTopic);
	const advanced = $derived(bridge.advancedUnlocked);
	const p1SourceIsAdvanced = $derived(isAdvancedP1Source(p1Source));
	const pinEnabled = $derived(bridge.pending.pinEnabled ?? bridge.pinEnabled);
	const settings = $derived(getSettings());

	const p1StateLabel = $derived.by(() => {
		if (!bridge.enabled) return 'Gepauzeerd';
		return bridge.p1Valid ? `Actief · ${formatP1Source(p1Source)}` : 'Wacht op P1-data';
	});

	const sunspecStateLabel = $derived.by(() => {
		if (sunspecType === 'none') return 'Uitgeschakeld';
		const state = bridge.sunspec?.state;
		switch (state) {
			case 'running':
				return 'Actief';
			case 'waiting':
				return 'Wacht op omvormer';
			case 'disabled':
				return 'Gepauzeerd';
			case 'p1Error':
				return 'P1-fout';
			case 'idle':
				return 'Opstarten';
			default:
				return state ?? 'Onbekend';
		}
	});

	const otaPercent = $derived(Math.round(bridge.otaProgress * 100));

	const mqttStatusLabel = $derived.by(() => {
		if (!mqttEnabled) return 'Uitgeschakeld';
		if (bridge.mqttConnected) {
			const states: Record<string, string> = {
				running: 'actief',
				disabled: 'gepauzeerd',
				p1Error: 'P1-fout'
			};
			return `Verbonden · ${states[bridge.mqttState] ?? bridge.mqttState}`;
		}
		return bridge.mqttLastError ? `Niet verbonden (${bridge.mqttLastError})` : 'Niet verbonden';
	});

	const uptimeLabel = $derived.by(() => {
		const total = Math.floor(bridge.uptimeMs / 1000);
		const days = Math.floor(total / 86_400);
		const hours = Math.floor((total % 86_400) / 3600);
		const minutes = Math.floor((total % 3600) / 60);
		const seconds = total % 60;
		const parts: string[] = [];
		if (days) parts.push(`${days} d`);
		if (hours || days) parts.push(`${hours} u`);
		if (minutes || hours || days) parts.push(`${minutes} m`);
		parts.push(`${seconds} s`);
		return parts.join(' ');
	});

	// Technische gegevens komen uit `get_hardware` op het apparaat zelf. Toon
	// nooit verzonnen waarden: zonder antwoord (oudere firmware) blijft het "—".
	function formatSize(bytes: number): string {
		if (!Number.isFinite(bytes) || bytes < 0) return '—';
		const mb = bytes / (1024 * 1024);
		return `${mb.toLocaleString('nl-NL', { maximumFractionDigits: 1 })} MB`;
	}

	const chipLabel = $derived.by(() => {
		const hw = bridge.hardware;
		if (!hw) return '—';
		const flash = hw.flash_mb > 0 ? ` (${Math.round(hw.flash_mb)} MB Flash)` : '';
		return `${hw.chip}${flash}`;
	});

	const macLabel = $derived(bridge.hardware?.mac || '—');

	const frameworkLabel = $derived(
		bridge.hardware?.framework ? `ESP-IDF ${bridge.hardware.framework}` : '—'
	);

	const partitionsLabel = $derived.by(() => {
		const hw = bridge.hardware;
		if (!hw || hw.partitions.length === 0) return '—';
		return hw.partitions
			.map(
				(part) =>
					`${part.label} (${formatSize(part.size)}${
						part.label === hw.running_partition ? ', actief' : ''
					})`
			)
			.join(' · ');
	});

	const storageLabel = $derived.by(() => {
		const storage = bridge.hardware?.storage;
		if (!storage || storage.size <= 0) return '—';
		const total = storage.total && storage.total > 0 ? storage.total : storage.size;
		if (storage.used < 0) return `${storage.type} (${formatSize(total)})`;
		return `${storage.type} (${formatSize(storage.used)} / ${formatSize(total)} gebruikt)`;
	});

	const p1UartLabel = $derived.by(() => {
		const p1 = bridge.hardware?.p1;
		if (!p1) return '—';
		return `${p1.protocol} · ${p1.baud.toLocaleString('nl-NL')} baud · UART${p1.uart} RX GPIO ${p1.rx_gpio}`;
	});

	const ledLabel = $derived.by(() => {
		const led = bridge.hardware?.led;
		if (!led) return '—';
		return `${led.count} LED · Helderheid ${bridge.ledBrightness}/255`;
	});

	const bridgeToggle = {
		label: 'Bridge actief',
		description:
			'Lees actuele P1-meterwaarden uit en stuur deze via SunSpec/Modbus (RS485) naar de omvormer.'
	};
	const watchdogToggle = {
		label: 'P1 watchdog',
		description:
			'Zet teruglevering automatisch naar 0 W als er langer dan de ingestelde tijd geen geldig P1-telegram binnenkomt.'
	};
	const apToggle = {
		label: 'Access point-modus',
		description:
			'Laat de bridge een eigen Wi-Fi-netwerk uitzenden om in te stellen, in plaats van te verbinden met een bestaand netwerk.'
	};
	const espnowLrToggle = {
		label: 'ESP-NOW long range',
		description:
			'Gebruik 802.11 long-range rates voor ESP-NOW. Schakel dit op beide ESP-NOW-nodes in: de link werkt alleen als beide nodes dezelfde modus gebruiken.'
	};

	function displayValue(id: string): string {
		if (id === 'wifi-password') {
			return bridge.wifiPasswordIsSet ? '••••••••' : 'Niet ingesteld';
		}
		if (id === 'ap-password') {
			return bridge.apPasswordIsSet ? '••••••••' : 'Open';
		}
		if (id === 'mqtt-password') {
			return bridge.mqttPasswordIsSet ? '••••••••' : 'Geen';
		}
		return settingValue(id);
	}

	function restart() {
		bridge.restart();
	}

	function confirmAdvanced() {
		bridge.unlockAdvanced();
		advancedDialogOpen = false;
	}

	function lockAdvanced() {
		bridge.lockAdvanced();
	}

	async function startPairing() {
		await bridge.startEspnowPairing();
	}

	async function clearPairing() {
		if (await bridge.clearEspnowPairing()) {
			clearDialogOpen = false;
		}
	}

	function confirmFactoryReset() {
		factoryResetOpen = false;
		bridge.factoryReset();
	}

	function pickOtaFile() {
		otaFileInput?.click();
	}

	function onOtaFileSelected(event: Event) {
		const input = event.currentTarget as HTMLInputElement;
		const file = input.files?.[0];
		input.value = '';
		if (file) bridge.uploadOta(file);
	}
</script>

<svelte:head>
	<title>Instellingen · OpenP1Bridge</title>
</svelte:head>

<div class="space-y-2 px-2">
	<!-- Snelle cirkel-acties bovenaan -->
	<div class="grid grid-cols-3 gap-2 py-2 text-center">
		<button
			type="button"
			onclick={() => bridge.toggle()}
			class="flex flex-col items-center gap-2 text-xs text-muted-foreground transition-colors hover:text-foreground"
		>
			<span
				class={`flex size-12 items-center justify-center rounded-full transition-colors ${
					bridge.enabled
						? 'bg-emerald-500/15 text-emerald-600 dark:text-emerald-400'
						: 'bg-muted text-muted-foreground'
				}`}
			>
				<PowerLinearIcon size={20} />
			</span>
			<span>{bridge.enabled ? 'Bridge aan' : 'Bridge uit'}</span>
		</button>

		<button
			type="button"
			onclick={restart}
			class={`flex flex-col items-center gap-2 text-xs transition-colors hover:text-foreground ${
				bridge.hasPendingChanges ? 'text-amber-600 dark:text-amber-400' : 'text-muted-foreground'
			}`}
		>
			<span
				class={`flex size-12 items-center justify-center rounded-full transition-colors ${
					bridge.hasPendingChanges
						? 'bg-amber-500/15 text-amber-600 dark:text-amber-400'
						: 'bg-muted text-foreground'
				}`}
			>
				<RestartLinearIcon size={20} />
			</span>
			<span>Herstarten</span>
		</button>

		<button
			type="button"
			onclick={pickOtaFile}
			disabled={bridge.otaUploading}
			class="flex flex-col items-center gap-2 text-xs text-muted-foreground transition-colors hover:text-foreground disabled:opacity-60"
		>
			<span class="relative flex size-12 items-center justify-center">
				{#if bridge.otaUploading}
					<svg class="absolute inset-0 size-12 -rotate-90" viewBox="0 0 48 48" aria-hidden="true">
						<circle
							cx="24"
							cy="24"
							r="22"
							fill="none"
							stroke="currentColor"
							class="text-muted"
							stroke-width="3"
						/>
						<circle
							cx="24"
							cy="24"
							r="22"
							fill="none"
							stroke="#00bc7d"
							stroke-width="3"
							stroke-linecap="round"
							stroke-dasharray={2 * Math.PI * 22}
							stroke-dashoffset={2 * Math.PI * 22 * (1 - bridge.otaProgress)}
							class="transition-[stroke-dashoffset] duration-200"
						/>
					</svg>
				{/if}
				<span
					class={`flex size-10 items-center justify-center rounded-full text-foreground ${
						bridge.otaUploading ? 'bg-muted text-xs font-semibold tabular-nums' : 'bg-muted'
					}`}
				>
					{#if bridge.otaUploading}
						{otaPercent}%
					{:else}
						<UploadLinearIcon size={20} />
					{/if}
				</span>
			</span>
			<span>{bridge.otaUploading ? 'Updaten' : 'OTA-update'}</span>
		</button>
		<input
			bind:this={otaFileInput}
			type="file"
			accept=".bin,application/octet-stream"
			class="hidden"
			onchange={onOtaFileSelected}
		/>
	</div>

	{#if bridge.hasPendingChanges}
		<div class="sticky top-0 z-10 -mx-2 bg-slate-50 px-2 py-2 dark:bg-zinc-900">
			<div
				class="flex items-center justify-between gap-3 rounded-sm border border-amber-500/30 bg-amber-500/10 px-4 py-3"
			>
				<p class="text-xs font-medium text-amber-700 dark:text-amber-300">
					Wijzigingen wachten op een herstart.
				</p>
				<button
					type="button"
					onclick={restart}
					class="shrink-0 rounded-sm bg-amber-500/20 px-3 py-1.5 text-xs font-semibold text-amber-700 transition-colors hover:bg-amber-500/30 dark:text-amber-300"
				>
					Nu herstarten
				</button>
			</div>
		</div>
	{/if}

	{#if bridge.otaError}
		<p class="text-center text-xs font-medium text-red-600 dark:text-red-400">
			{bridge.otaError}
		</p>
	{/if}

	<!-- Apparaat -->
	<div>
		<div class="flex items-center gap-3 pt-2">
			<h2 class="shrink-0 text-sm font-semibold text-foreground">Apparaat</h2>
			<span class="h-px flex-1 bg-border" aria-hidden="true"></span>
		</div>
		<SettingsLink label="Naam" value={settingValue('name')} href="/instellingen/name" />
		<SettingsLink label="Hostnaam" value={settingValue('hostname')} href="/instellingen/hostname" />
		{#if advanced}
			<SettingsLink
				label="IP-configuratie"
				value={settingValue('ip-mode')}
				href="/instellingen/ip-mode"
			/>
			{#if ipMode === 'static'}
				<SettingsLink
					label="IP-adres"
					value={settingValue('ip-address')}
					href="/instellingen/ip-address"
				/>
			{:else}
				<SettingsRow label="IP-adres" value={`${bridge.wifiIp || '—'} · automatisch`} />
			{/if}
		{:else}
			<SettingsRow label="IP-adres" value={bridge.wifiIp || '—'} />
		{/if}
	</div>

	<!-- Wi-Fi -->
	<div>
		<div class="flex items-center gap-3 pt-2">
			<h2 class="shrink-0 text-sm font-semibold text-foreground">Wi-Fi</h2>
			<span class="h-px flex-1 bg-border" aria-hidden="true"></span>
		</div>
		<SettingsRow
			label="Status"
			value={bridge.apMode || bridge.wifiApMode
				? 'Access point actief'
				: bridge.wifiConnected
					? `${bridge.wifiSsid} (${bridge.wifiRssi} dBm)`
					: 'Offline'}
		/>
		<SettingsLink
			label="Netwerk (SSID)"
			value={settingValue('wifi-ssid')}
			href="/instellingen/wifi-ssid"
		/>
		<SettingsLink
			label="Wachtwoord"
			value={displayValue('wifi-password')}
			href="/instellingen/wifi-password"
		/>
		{#if advanced}
			<SettingsToggle
				label={apToggle.label}
				description={apToggle.description}
				checked={apMode}
				onchange={(value) => bridge.update({ apMode: value })}
			/>
			<SettingsLink
				label="Access point-naam"
				value={settingValue('ap-ssid')}
				href="/instellingen/ap-ssid"
			/>
			<SettingsLink
				label="Access point-wachtwoord"
				value={displayValue('ap-password')}
				href="/instellingen/ap-password"
			/>
		{/if}
	</div>

	{#if advanced}
		<!-- ESP-NOW -->
		<div>
			<div class="flex items-center gap-3 pt-2">
				<h2 class="shrink-0 text-sm font-semibold text-foreground">ESP-NOW</h2>
				<span class="h-px flex-1 bg-border" aria-hidden="true"></span>
			</div>
			<SettingsRow
				label="Status"
				value={bridge.espnow?.pairing
					? 'Koppelen...'
					: bridge.espnow?.paired
						? `${bridge.espnow.role} · kanaal ${bridge.espnow.channel}`
						: bridge.espnow?.active
							? 'Actief, niet gepaard'
							: 'Niet actief'}
			/>
			{#if bridge.espnow?.paired}
				<SettingsRow label="Gekoppeld" value={bridge.espnow.peer} />
				<div class="flex flex-wrap gap-2 pt-1">
					<button
						type="button"
						onclick={startPairing}
						class="inline-flex items-center gap-1.5 rounded-sm border border-border px-2.5 py-1 text-[11px] font-medium text-muted-foreground transition-colors hover:text-foreground"
					>
						Opnieuw koppelen
					</button>
					<button
						type="button"
						onclick={() => (clearDialogOpen = true)}
						class="inline-flex items-center gap-1.5 rounded-sm border border-rose-500/30 px-2.5 py-1 text-[11px] font-medium text-rose-600 transition-colors hover:bg-rose-500/10 dark:text-rose-400"
					>
						Koppeling wissen
					</button>
				</div>
			{:else}
				<div class="pt-1">
					<button
						type="button"
						onclick={startPairing}
						class="inline-flex items-center gap-1.5 rounded-sm border border-border px-2.5 py-1 text-[11px] font-medium text-muted-foreground transition-colors hover:text-foreground"
					>
						Koppelen
					</button>
				</div>
			{/if}
			<SettingsToggle
				label={espnowLrToggle.label}
				description={espnowLrToggle.description}
				checked={espnowLr}
				onchange={(value) => bridge.update({ espnowLr: value })}
			/>
		</div>
	{/if}

	<!-- P1-meter -->
	<div>
		<div class="flex items-center gap-3 pt-2">
			<h2 class="shrink-0 text-sm font-semibold text-foreground">P1-meter</h2>
			<span class="h-px flex-1 bg-border" aria-hidden="true"></span>
		</div>
		<SettingsLink
			label="P1-meter"
			value={settingValue('p1-source')}
			href="/instellingen/p1-source"
		/>
		{#if advanced || !p1SourceIsAdvanced}
			{#each (p1SourceFields[p1Source] ?? []).filter((fieldId) => advanced || !settings[fieldId]?.advanced) as fieldId (fieldId)}
				<SettingsLink
					label={settings[fieldId]?.label ?? fieldId}
					value={settingValue(fieldId)}
					href={`/instellingen/${fieldId}`}
				/>
			{/each}
		{:else}
			<SettingsRow
				label="Geavanceerde bron"
				value="Ontgrendel de geavanceerde instellingen om dit te wijzigen"
			/>
		{/if}
	</div>

	<!-- Omvormer -->
	<div>
		<div class="flex items-center gap-3 pt-2">
			<h2 class="shrink-0 text-sm font-semibold text-foreground">Omvormer</h2>
			<span class="h-px flex-1 bg-border" aria-hidden="true"></span>
		</div>
		<SettingsLink
			label="Omvormer-type"
			value={settingValue('sunspec-type')}
			href="/instellingen/sunspec-type"
		/>
		{#if sunspecType !== 'none' && advanced}
			{#each sunspecTypeFields[sunspecType] ?? [] as fieldId (fieldId)}
				<SettingsLink
					label={settings[fieldId]?.label ?? fieldId}
					value={settingValue(fieldId)}
					href={`/instellingen/${fieldId}`}
				/>
			{/each}
		{/if}
	</div>

	<!-- Bridgefuncties met schakelaars -->
	<div>
		<div class="flex items-center gap-3 pt-2">
			<h2 class="shrink-0 text-sm font-semibold text-foreground">Bridgefuncties</h2>
			<span class="h-px flex-1 bg-border" aria-hidden="true"></span>
		</div>

		<SettingsToggle
			label={bridgeToggle.label}
			description={bridgeToggle.description}
			checked={bridge.enabled}
			onchange={(value) => bridge.setActivated(value)}
		/>

		{#if advanced}
			<SettingsToggle
				label={watchdogToggle.label}
				description={watchdogToggle.description}
				bind:checked={bridge.failSafeEnabled}
			/>

			<SettingsLink
				label="Watchdog-tijd"
				value={settingValue('watchdog')}
				href="/instellingen/watchdog"
			/>
		{/if}
	</div>

	{#if advanced}
		<!-- MQTT -->
		<div>
			<div class="flex items-center gap-3 pt-2">
				<h2 class="shrink-0 text-sm font-semibold text-foreground">MQTT-koppeling</h2>
				<span class="h-px flex-1 bg-border" aria-hidden="true"></span>
			</div>
			<SettingsToggle
				label="MQTT"
				description="Publiceer de status en meterwaarden naar een MQTT-broker en laat de bridge op afstand in- en uitschakelen."
				checked={mqttEnabled}
				onchange={(value) => bridge.update({ mqttEnabled: value })}
			/>
			{#if mqttEnabled}
				<SettingsRow label="Status" value={mqttStatusLabel} />
				<SettingsLink
					label="Broker"
					value={settingValue('mqtt-broker')}
					href="/instellingen/mqtt-broker"
				/>
				<SettingsLink
					label="Gebruikersnaam"
					value={settingValue('mqtt-username') || 'Geen'}
					href="/instellingen/mqtt-username"
				/>
				<SettingsLink
					label="Wachtwoord"
					value={displayValue('mqtt-password')}
					href="/instellingen/mqtt-password"
				/>
				<SettingsLink
					label="Basis-topic"
					value={settingValue('mqtt-base-topic')}
					href="/instellingen/mqtt-base-topic"
				/>
				<SettingsToggle
					label="Home Assistant-discovery"
					description="Maak automatisch entiteiten aan in Home Assistant via MQTT-discovery."
					checked={mqttHomeAssistant}
					onchange={(value) => bridge.update({ mqttHomeAssistant: value })}
				/>
				<SettingsRow
					label="Topics"
					value={`${mqttBaseTopic}/activated · status · power · energy_import · energy_export · gas`}
				/>
			{/if}
		</div>
	{/if}

	<!-- Beveiliging -->
	<div>
		<div class="flex items-center gap-3 pt-2">
			<h2 class="shrink-0 text-sm font-semibold text-foreground">Beveiliging</h2>
			<span class="h-px flex-1 bg-border" aria-hidden="true"></span>
		</div>
		<SettingsLink
			label="Toegangscode"
			value={pinEnabled ? 'Ingeschakeld' : 'Uitgeschakeld'}
			href="/instellingen/toegangscode"
		/>
		<p class="pt-1 text-xs leading-relaxed text-muted-foreground">
			Vraag een 4–6-cijferige code voordat de bediening gegevens toont of wijzigingen accepteert.
		</p>
	</div>

	<!-- Technische informatie -->
	<div class="space-y-1.5 py-2">
		<div class="flex items-center gap-3 pt-2">
			<h2 class="shrink-0 text-sm font-semibold text-foreground">Technische informatie</h2>
			<span class="h-px flex-1 bg-border" aria-hidden="true"></span>
		</div>
		<SettingsLink
			label="LED-helderheid"
			value={settingValue('led-brightness')}
			href="/instellingen/led-brightness"
		/>
		<div class="space-y-0.5 text-xs leading-relaxed text-muted-foreground tabular-nums">
			<p>Versie: v{bridge.version}</p>
			<p>Uptime: {uptimeLabel}</p>
			<p>P1-status: {p1StateLabel}</p>
			<p>Omvormer-status: {sunspecStateLabel}</p>
		</div>

		{#if advanced}
			<div class="space-y-0.5 text-xs leading-relaxed text-muted-foreground tabular-nums">
				<p>Chip: {chipLabel}</p>
				<p>MAC-adres: {macLabel}</p>
				<p>Framework: {frameworkLabel}</p>
				<p>Partities: {partitionsLabel}</p>
				<p>Bestandssysteem: {storageLabel}</p>
				<p>P1 UART: {p1UartLabel}</p>
				<p>
					Omvormer: {formatSunSpecType(sunspecType)} · Modbus-ID {bridge.sunspec?.auto_id
						? bridge.sunspec?.slave_id || 'auto'
						: bridge.sunspecId}
				</p>
				<p>Status-LED: {ledLabel}</p>
			</div>
		{/if}

		<div class="flex flex-wrap items-center gap-2 pt-1">
			{#if advanced}
				<a
					href={resolve('/instellingen/logs')}
					class="inline-flex items-center gap-1.5 rounded-sm border border-border px-2.5 py-1 text-[11px] font-medium text-muted-foreground transition-colors hover:text-foreground"
				>
					Logs bekijken
				</a>
				<button
					type="button"
					onclick={lockAdvanced}
					class="inline-flex items-center gap-1.5 rounded-sm border border-border px-2.5 py-1 text-[11px] font-medium text-muted-foreground transition-colors hover:text-foreground"
				>
					Vergrendelen
				</button>
				<button
					type="button"
					onclick={() => (factoryResetOpen = true)}
					class="inline-flex items-center gap-1.5 rounded-sm border border-rose-500/30 px-2.5 py-1 text-[11px] font-semibold text-rose-600 transition-colors hover:bg-rose-500/10 dark:text-rose-400"
				>
					Fabrieksreset
				</button>
			{:else}
				<button
					type="button"
					onclick={() => (advancedDialogOpen = true)}
					class="inline-flex items-center gap-1.5 rounded-sm border border-border px-2.5 py-1 text-[11px] font-medium text-muted-foreground transition-colors hover:text-foreground"
				>
					<LockLinearIcon size={12} />
					Geavanceerde instellingen
				</button>
			{/if}
		</div>
	</div>
</div>

<Dialog open={advancedDialogOpen} onOpenChange={(open) => (advancedDialogOpen = open)}>
	<DialogContent>
		<DialogHeader>
			<DialogTitle>Geavanceerde instellingen</DialogTitle>
			<DialogDescription>Alleen wijzigen als je weet wat je doet.</DialogDescription>
		</DialogHeader>
		<div class="grid grid-cols-2 gap-2">
			<button
				type="button"
				onclick={() => (advancedDialogOpen = false)}
				class="h-10 rounded-sm border border-border text-xs font-medium text-muted-foreground transition-colors hover:bg-muted"
			>
				Annuleren
			</button>
			<button
				type="button"
				onclick={confirmAdvanced}
				class="h-10 rounded-sm bg-[#00bc7d] text-xs font-semibold text-white transition-colors hover:bg-[#00a86f]"
			>
				Doorgaan
			</button>
		</div>
	</DialogContent>
</Dialog>

<Dialog open={clearDialogOpen} onOpenChange={(open) => (clearDialogOpen = open)}>
	<DialogContent>
		<DialogHeader>
			<DialogTitle>Koppeling wissen</DialogTitle>
			<DialogDescription>
				Weet je zeker dat je de ESP-NOW-koppeling wilt verwijderen?
			</DialogDescription>
		</DialogHeader>
		<div class="grid grid-cols-2 gap-2">
			<button
				type="button"
				onclick={() => (clearDialogOpen = false)}
				class="h-10 rounded-sm border border-border text-xs font-medium text-muted-foreground transition-colors hover:bg-muted"
			>
				Annuleren
			</button>
			<button
				type="button"
				onclick={clearPairing}
				class="h-10 rounded-sm bg-rose-500/15 text-xs font-semibold text-rose-600 transition-colors hover:bg-rose-500/25 dark:text-rose-400"
			>
				Verwijderen
			</button>
		</div>
	</DialogContent>
</Dialog>

<Dialog open={factoryResetOpen} onOpenChange={(open) => (factoryResetOpen = open)}>
	<DialogContent>
		<DialogHeader>
			<DialogTitle>Fabrieksreset?</DialogTitle>
			<DialogDescription>
				Dit wist alle gebruikersgegevens op het apparaat, waaronder Wi-Fi-, MQTT- en P1-instellingen
				en de toegangscode, en herstart het apparaat.
			</DialogDescription>
		</DialogHeader>
		<p class="text-xs font-medium text-rose-600 dark:text-rose-400">
			Je moet het apparaat daarna volledig opnieuw instellen (waaronder Wi-Fi).
		</p>
		<div class="grid grid-cols-2 gap-2">
			<button
				type="button"
				onclick={() => (factoryResetOpen = false)}
				class="h-10 rounded-sm border border-border text-xs font-medium text-muted-foreground transition-colors hover:bg-muted"
			>
				Annuleren
			</button>
			<button
				type="button"
				onclick={confirmFactoryReset}
				class="h-10 rounded-sm bg-rose-500/15 text-xs font-semibold text-rose-600 transition-colors hover:bg-rose-500/25 dark:text-rose-400"
			>
				Alles wissen en herstarten
			</button>
		</div>
	</DialogContent>
</Dialog>

<script lang="ts">
	import PowerLinearIcon from '@solar-icons/svelte/linear/power';
	import RestartLinearIcon from '@solar-icons/svelte/linear/restart';
	import UploadLinearIcon from '@solar-icons/svelte/linear/upload';
	import SettingsRow from '#lib/components/SettingsRow.svelte';
	import SettingsToggle from '#lib/components/SettingsToggle.svelte';
	import { bridge } from '#lib/stores/bridge.svelte.js';

	let actionFeedback = $state<string | null>(null);

	function triggerAction(message: string) {
		actionFeedback = message;
		setTimeout(() => {
			if (actionFeedback === message) actionFeedback = null;
		}, 2200);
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
			onclick={() => triggerAction('Herstartopdracht verstuurd')}
			class="flex flex-col items-center gap-2 text-xs text-muted-foreground transition-colors hover:text-foreground"
		>
			<span class="flex size-12 items-center justify-center rounded-full bg-muted text-foreground">
				<RestartLinearIcon size={20} />
			</span>
			<span>Herstarten</span>
		</button>

		<button
			type="button"
			onclick={() => triggerAction('OTA-update gereed op ota_1')}
			class="flex flex-col items-center gap-2 text-xs text-muted-foreground transition-colors hover:text-foreground"
		>
			<span class="flex size-12 items-center justify-center rounded-full bg-muted text-foreground">
				<UploadLinearIcon size={20} />
			</span>
			<span>OTA-update</span>
		</button>
	</div>

	{#if actionFeedback}
		<p class="text-center text-xs font-medium text-emerald-600 dark:text-emerald-400">
			{actionFeedback}
		</p>
	{/if}

	<hr class="border-border" />

	<!-- Netwerk & apparaatgegevens -->
	<div>
		<SettingsRow label="Naam" value="OpenP1Bridge" />
		<SettingsRow label="Hostnaam" value="openp1bridge.local" />
		<SettingsRow
			label="Wi-Fi"
			value={bridge.wifiConnected ? `${bridge.wifiSsid} (${bridge.wifiRssi} dBm)` : 'Offline'}
		/>
		<SettingsRow label="IP-adres" value={bridge.ipAddress} />
	</div>

	<hr class="border-border" />

	<!-- Apparaatfuncties met schakelaars -->
	<div class="pt-2">
		<h2 class="pb-1 text-sm font-semibold text-foreground">Bridgefuncties</h2>

		<SettingsToggle
			label="Bridge actief"
			description="Lees actuele P1-meterwaarden uit en stuur deze via SunSpec RS485 naar de SolarEdge omvormer."
			bind:checked={bridge.enabled}
		/>

		<SettingsToggle
			label={`P1 watchdog (${bridge.watchdogSec}s)`}
			description="Zet teruglevering automatisch naar 0 W als er langer dan 5 seconden geen geldig P1-telegram binnenkomt."
			bind:checked={bridge.failSafeEnabled}
		/>
	</div>

	<hr class="border-border" />

	<!-- MQTT -->
	<div class="pt-2">
		<h2 class="pb-1 text-sm font-semibold text-foreground">MQTT-koppeling</h2>
		<SettingsRow label="Broker" value={bridge.mqttBroker} />
		<SettingsRow label="Topics" value="p1bridge/activated · status · power" />
	</div>

	<hr class="border-border" />

	<!-- Technische informatie -->
	<div class="space-y-1.5 py-2">
		<h2 class="text-sm font-semibold text-foreground">Technische informatie</h2>
		<div class="space-y-0.5 text-xs leading-relaxed text-muted-foreground tabular-nums">
			<p>Versie: v{bridge.version}</p>
			<p>Chip: ESP32-S3 (4 MB Flash)</p>
			<p>Framework: ESP-IDF 6.3</p>
			<p>Partities: ota_0 / ota_1 (2× 1,5 MB)</p>
			<p>Bestandssysteem: LittleFS (960 KB)</p>
			<p>P1 UART: DSMR 5.0 · {bridge.baudRate} baud</p>
			<p>Omvormer: SolarEdge · SunSpec ID {bridge.sunspecId}</p>
			<p>Status-LED: GPIO 48 · Helderheid {bridge.ledBrightness}/255</p>
		</div>
	</div>
</div>

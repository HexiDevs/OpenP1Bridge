<script lang="ts">
	import BoltCircleLineDuotoneIcon from '@solar-icons/svelte/line-duotone/bolt-circle';
	import CpuBoltLineDuotoneIcon from '@solar-icons/svelte/line-duotone/cpu-bolt';
	import Sun2LineDuotoneIcon from '@solar-icons/svelte/line-duotone/sun-2';
	import * as Card from '#lib/components/ui/card/index.js';
	import InfoRow from '#lib/components/InfoRow.svelte';
	import StatusBadge from '#lib/components/StatusBadge.svelte';
	import { formatP1Source } from '#lib/settings.js';
	import { bridge, formatWatts } from '#lib/stores/bridge.svelte.js';

	const p1ActualSource = $derived(
		bridge.p1Valid && bridge.p1.source ? bridge.p1.source : bridge.p1Source
	);
	const p1SourceLabel = $derived(
		bridge.p1Sources.find((s) => s.id === p1ActualSource)?.label ?? formatP1Source(p1ActualSource)
	);
	const p1Protocol = $derived(
		p1ActualSource === 'local'
			? 'DSMR (UART)'
			: p1ActualSource === 'esphome'
				? 'ESPHome (MQTT)'
				: p1ActualSource === 'homewizard'
					? 'HomeWizard (HTTP)'
					: p1ActualSource === 'espnow'
						? 'ESP-NOW (2.4 GHz)'
						: 'Home Assistant (REST)'
	);
	const powerInputLabel = $derived(
		bridge.powerInput.source === 'usb_c'
			? 'USB-C'
			: bridge.powerInput.source === 'p1'
				? 'Extern / P1'
				: 'Onbekend'
	);
	const powerInputHealth = $derived(bridge.powerInput.source === 'unknown' ? 'warn' : 'ok');
</script>

<svelte:head>
	<title>Apparaten · OpenP1Bridge</title>
</svelte:head>

<div class="space-y-5 pt-2">
	<!-- P1-meter -->
	<Card.Root class="relative overflow-visible pt-0">
		<div class="flex items-center justify-between bg-muted/60 py-2.5 pr-4 pl-16">
			<span class="text-sm font-semibold text-emerald-600 dark:text-emerald-400">P1-meter</span>
			<StatusBadge
				label={bridge.p1Valid ? 'Verbonden' : 'Geen data'}
				health={bridge.p1Valid ? 'ok' : 'warn'}
				pulse={bridge.p1Valid}
			/>
		</div>
		<div
			class="absolute -top-3 left-3 flex size-10 items-center justify-center rounded-full bg-background text-emerald-600 shadow-xs ring-1 ring-emerald-500/40 dark:text-emerald-400"
		>
			<BoltCircleLineDuotoneIcon size={20} />
		</div>

		<Card.Content class="space-y-2 pt-3">
			<InfoRow label="Bron" value={p1SourceLabel} />
			<InfoRow label="Protocol" value={p1Protocol} />
			{#if p1ActualSource === 'local'}
				<InfoRow label="Baudrate" value={`${bridge.baudRate} baud`} />
			{/if}
			<InfoRow
				label="Actueel vermogen"
				value={formatWatts(bridge.latestPower)}
				health={bridge.p1Valid ? 'ok' : 'warn'}
			/>
			<InfoRow label="Energie import" value={`${bridge.p1.energy_import_kwh.toFixed(3)} kWh`} />
			<InfoRow label="Energie export" value={`${bridge.p1.energy_export_kwh.toFixed(3)} kWh`} />
			<InfoRow label="Gasstand" value={`${bridge.p1.gas_m3.toFixed(3)} m³`} />
			<InfoRow label="Watchdog" value={`< ${bridge.watchdogSec}s`} health="ok" />
		</Card.Content>
	</Card.Root>

	<!-- OpenP1Bridge -->
	<Card.Root class="relative overflow-visible pt-0">
		<div class="flex items-center justify-between bg-muted/60 py-2.5 pr-4 pl-16">
			<span
				class={`text-sm font-semibold ${
					bridge.enabled ? 'text-emerald-600 dark:text-emerald-400' : 'text-muted-foreground'
				}`}
			>
				OpenP1Bridge
			</span>
			<StatusBadge
				label={bridge.enabled ? 'Actief' : 'Gepauzeerd'}
				health={bridge.enabled ? 'ok' : 'off'}
				pulse={bridge.enabled}
			/>
		</div>
		<div
			class={`absolute -top-3 left-3 flex size-10 items-center justify-center rounded-full bg-background shadow-xs ring-1 ${
				bridge.enabled
					? 'text-emerald-600 ring-emerald-500/40 dark:text-emerald-400'
					: 'text-muted-foreground ring-border'
			}`}
		>
			<CpuBoltLineDuotoneIcon size={20} />
		</div>

		<Card.Content class="space-y-2 pt-3">
			<InfoRow label="Hostnaam" value="openp1bridge.local" />
			<InfoRow
				label="Wi-Fi"
				value={bridge.wifiConnected ? `${bridge.wifiSsid} (${bridge.wifiRssi} dBm)` : 'Offline'}
				health={bridge.wifiConnected ? 'ok' : 'error'}
			/>
			<InfoRow label="IP-adres" value={bridge.wifiIp || '—'} />
			<InfoRow label="Voeding" value={powerInputLabel} health={powerInputHealth} />
			<InfoRow
				label="MQTT-broker"
				value={!bridge.mqttEnabled
					? 'Uitgeschakeld'
					: bridge.mqttConnected
						? bridge.mqttBroker
						: 'Niet verbonden'}
				health={!bridge.mqttEnabled ? 'off' : bridge.mqttConnected ? 'ok' : 'error'}
			/>
		</Card.Content>
	</Card.Root>

	<!-- SolarEdge omvormer -->
	<Card.Root class="relative overflow-visible pt-0">
		<div class="flex items-center justify-between bg-muted/60 py-2.5 pr-4 pl-16">
			<span
				class={`text-sm font-semibold ${
					bridge.enabled ? 'text-emerald-600 dark:text-emerald-400' : 'text-muted-foreground'
				}`}
			>
				SolarEdge omvormer
			</span>
			<StatusBadge
				label={bridge.enabled ? 'Verbonden' : 'Stand-by'}
				health={bridge.enabled ? 'ok' : 'off'}
			/>
		</div>
		<div
			class={`absolute -top-3 left-3 flex size-10 items-center justify-center rounded-full bg-background shadow-xs ring-1 ${
				bridge.enabled
					? 'text-emerald-600 ring-emerald-500/40 dark:text-emerald-400'
					: 'text-muted-foreground ring-border'
			}`}
		>
			<Sun2LineDuotoneIcon size={20} />
		</div>

		<Card.Content class="space-y-2 pt-3">
			<InfoRow label="Interface" value="Modbus RTU (RS485)" />
			<InfoRow label="Emulatie" value="SunSpec Meter (Model 201/203)" />
			<InfoRow label="Modbus-adres" value={`ID ${bridge.sunspecId}`} />
			<InfoRow
				label="Status"
				value={bridge.enabled ? 'Exportsturing actief' : 'Inactief (stand-by)'}
				health={bridge.enabled ? 'ok' : 'off'}
			/>
		</Card.Content>
	</Card.Root>
</div>

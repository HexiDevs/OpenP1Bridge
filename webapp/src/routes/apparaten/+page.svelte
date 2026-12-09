<script lang="ts">
	import BoltCircleLineDuotoneIcon from '@solar-icons/svelte/line-duotone/bolt-circle';
	import CpuBoltLineDuotoneIcon from '@solar-icons/svelte/line-duotone/cpu-bolt';
	import Sun2LineDuotoneIcon from '@solar-icons/svelte/line-duotone/sun-2';
	import * as Card from '#lib/components/ui/card/index.js';
	import InfoRow from '#lib/components/InfoRow.svelte';
	import StatusBadge from '#lib/components/StatusBadge.svelte';
	import { formatP1Source, formatSunSpecType } from '#lib/settings.js';
	import { bridge, formatWatts } from '#lib/stores/bridge.svelte.js';
	import type { NodeHealth } from '#lib/types.js';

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

	const sunspecType = $derived(bridge.pending.sunspecType ?? bridge.sunspecType);
	const sunspecActive = $derived(sunspecType !== 'none');
	const sunspecConnected = $derived(bridge.sunspec?.state === 'running');
	const sunspecLabel = $derived(
		bridge.sunspec?.label || formatSunSpecType(sunspecType) || 'Omvormer'
	);
	const sunspecAddress = $derived.by(() => {
		if (!sunspecActive) return '—';
		if (!bridge.sunspec?.auto_id) return `ID ${bridge.sunspecId}`;
		return bridge.sunspec.slave_id ? `ID ${bridge.sunspec.slave_id} (auto)` : 'Automatisch';
	});
	const sunspecLink = $derived.by(() => {
		if (!sunspecActive) return '—';
		const baud = bridge.sunspec?.baud;
		return baud ? `${baud} baud · ${bridge.sunspec?.parity ?? 'none'}` : 'Detecteren…';
	});
	const sunspecState = $derived.by((): { label: string; health: NodeHealth } => {
		if (!sunspecActive) return { label: 'Uitgeschakeld', health: 'off' };
		switch (bridge.sunspec?.state) {
			case 'running':
				return { label: 'Verbonden', health: 'ok' };
			case 'waiting':
				return { label: 'Wacht op omvormer', health: 'warn' };
			case 'p1Error':
				return { label: 'P1-fout', health: 'error' };
			case 'disabled':
				return { label: 'Gepauzeerd', health: 'off' };
			default:
				return { label: 'Onbekend', health: 'warn' };
		}
	});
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

	<!-- Omvormer-uitgang (SunSpec / Modbus) -->
	<Card.Root class="relative overflow-visible pt-0">
		<div class="flex items-center justify-between bg-muted/60 py-2.5 pr-4 pl-16">
			<span
				class={`text-sm font-semibold ${
					sunspecConnected ? 'text-emerald-600 dark:text-emerald-400' : 'text-muted-foreground'
				}`}
			>
				{sunspecLabel}
			</span>
			<StatusBadge
				label={sunspecState.label}
				health={sunspecState.health}
				pulse={sunspecConnected}
			/>
		</div>
		<div
			class={`absolute -top-3 left-3 flex size-10 items-center justify-center rounded-full bg-background shadow-xs ring-1 ${
				sunspecConnected
					? 'text-emerald-600 ring-emerald-500/40 dark:text-emerald-400'
					: 'text-muted-foreground ring-border'
			}`}
		>
			<Sun2LineDuotoneIcon size={20} />
		</div>

		<Card.Content class="space-y-2 pt-3">
			<InfoRow label="Interface" value="Modbus RTU (RS485)" />
			<InfoRow
				label="Emulatie"
				value={sunspecActive ? bridge.sunspec?.protocol || 'Modbus' : 'Uitgeschakeld'}
			/>
			<InfoRow label="Modbus-adres" value={sunspecAddress} />
			<InfoRow label="RS485" value={sunspecLink} />
			<InfoRow
				label="Status"
				value={sunspecActive
					? bridge.enabled
						? 'Exportsturing actief'
						: 'Gepauzeerd'
					: 'Inactief'}
				health={sunspecState.health}
			/>
		</Card.Content>
	</Card.Root>
</div>

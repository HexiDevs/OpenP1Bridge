<script lang="ts">
	import BoltCircleLineDuotoneIcon from '@solar-icons/svelte/line-duotone/bolt-circle';
	import CpuBoltLineDuotoneIcon from '@solar-icons/svelte/line-duotone/cpu-bolt';
	import Sun2LineDuotoneIcon from '@solar-icons/svelte/line-duotone/sun-2';
	import * as Card from '#lib/components/ui/card/index.js';
	import InfoRow from '#lib/components/InfoRow.svelte';
	import StatusBadge from '#lib/components/StatusBadge.svelte';
	import { bridge, formatWatts } from '#lib/stores/bridge.svelte.js';
</script>

<svelte:head>
	<title>Apparaten · OpenP1Bridge</title>
</svelte:head>

<div class="space-y-5 pt-2">
	<!-- P1-meter -->
	<Card.Root class="relative overflow-visible pt-0">
		<div class="flex items-center justify-between bg-muted/60 py-2.5 pr-4 pl-16">
			<span class="text-sm font-semibold text-emerald-600 dark:text-emerald-400">P1-meter</span>
			<StatusBadge label="Verbonden" health="ok" pulse />
		</div>
		<div
			class="absolute -top-3 left-3 flex size-10 items-center justify-center rounded-full bg-background text-emerald-600 shadow-xs ring-1 ring-emerald-500/40 dark:text-emerald-400"
		>
			<BoltCircleLineDuotoneIcon size={20} />
		</div>

		<Card.Content class="space-y-2 pt-3">
			<InfoRow label="Protocol" value="DSMR 5.0 (UART)" />
			<InfoRow label="Baudrate" value={`${bridge.baudRate} baud`} />
			<InfoRow label="Actueel vermogen" value={formatWatts(bridge.latestPower)} health="ok" />
			<InfoRow label="Watchdog" value={`< ${bridge.watchdogSec}s (1s geleden)`} health="ok" />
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
			<InfoRow
				label="MQTT-broker"
				value={bridge.mqttConnected ? bridge.mqttBroker : 'Niet verbonden'}
				health={bridge.mqttConnected ? 'ok' : 'error'}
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

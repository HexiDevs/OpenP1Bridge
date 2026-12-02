<script lang="ts">
	import { Button } from '#lib/components/ui/button/index.js';
	import * as Card from '#lib/components/ui/card/index.js';
	import EnergyFlow from '#lib/components/EnergyFlow.svelte';
	import InfoRow from '#lib/components/InfoRow.svelte';
	import PowerChart from '#lib/components/PowerChart.svelte';
	import { bridge } from '#lib/stores/bridge.svelte.js';
</script>

<svelte:head>
	<title>Status · OpenP1Bridge</title>
</svelte:head>

<EnergyFlow
	title={bridge.enabled ? 'Bridge actief' : 'Bridge gepauzeerd'}
	p1={{ status: 'Verbonden', health: 'ok' }}
	device={{ status: bridge.enabled ? 'Actief' : 'Gepauzeerd', health: bridge.health }}
	inverter={{ status: bridge.enabled ? 'Verbonden' : 'Inactief', health: bridge.health }}
/>

<PowerChart history={bridge.history} health={bridge.health} />

<Card.Root>
	<Card.Header>
		<Card.Title class="font-semibold">Systeemgegevens</Card.Title>
		<Card.Action class="text-xs text-muted-foreground tabular-nums">
			{bridge.ipAddress} · {bridge.wifiRssi} dBm
		</Card.Action>
	</Card.Header>

	<Card.Content class="space-y-3">
		<div class="space-y-2">
			<InfoRow label="Slimme meter (P1)" value="DSMR 5.0 · 1s geleden" health="ok" />
			<InfoRow
				label="OpenP1Bridge"
				value={bridge.enabled ? 'MQTT verbonden · Actief' : 'MQTT verbonden · Gepauzeerd'}
				health={bridge.enabled ? 'ok' : 'off'}
			/>
			<InfoRow
				label="SolarEdge omvormer"
				value={bridge.enabled ? 'SunSpec RS485 ok' : 'Stand-by'}
				health={bridge.enabled ? 'ok' : 'off'}
			/>
		</div>

		<Button
			class="h-10 w-full rounded-xl text-xs font-semibold"
			variant={bridge.enabled ? 'outline' : 'default'}
			onclick={() => bridge.toggle()}
		>
			{bridge.enabled ? 'Bridge uitschakelen' : 'Bridge inschakelen'}
		</Button>
	</Card.Content>
</Card.Root>

<script lang="ts">
	import EnergyFlow from '#lib/components/EnergyFlow.svelte';
	import UsageChart from '#lib/components/UsageChart.svelte';
	import { bridge, formatWatts } from '#lib/stores/bridge.svelte.js';

	const powerPoints = $derived.by(() => {
		const now = Date.now();
		const interval = 1800;
		return bridge.history.map((value, i) => ({
			date: new Date(now - (bridge.history.length - 1 - i) * interval),
			value,
			plot: Math.abs(value)
		}));
	});

	const gasPoints = $derived.by(() => {
		const now = Date.now();
		const interval = 3_600_000;
		return bridge.gasHistory.map((value, i) => ({
			date: new Date(now - (bridge.gasHistory.length - 1 - i) * interval),
			value
		}));
	});

	const latestGas = $derived(bridge.gasHistory[bridge.gasHistory.length - 1] ?? 0);
	const powerDirection = $derived(bridge.latestPower < 0 ? 'teruglevering' : 'verbruik');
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

<div class="space-y-3">
	<UsageChart
		title="Vermogen"
		range="laatste 20 s"
		points={powerPoints}
		seriesKey="power"
		seriesLabel="Vermogen"
		color="#00bc7d"
		value={formatWatts(bridge.latestPower)}
		valueCaption={powerDirection}
		valueKey="plot"
		formatValue={(v) => formatWatts(v)}
		formatX={(date) =>
			date.toLocaleTimeString('nl-NL', {
				hour: '2-digit',
				minute: '2-digit',
				second: '2-digit'
			})}
	/>

	<UsageChart
		title="Gasverbruik"
		range="12 uur"
		points={gasPoints}
		seriesKey="gas"
		seriesLabel="Gas"
		color="#f59e0b"
		value={`${latestGas.toFixed(2)} m³`}
		valueCaption="laatste uur"
		formatValue={(v) => `${v.toFixed(2)} m³`}
		formatX={(date) => date.toLocaleTimeString('nl-NL', { hour: '2-digit' })}
	/>
</div>

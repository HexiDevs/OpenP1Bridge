<script lang="ts">
	import EnergyFlow from '#lib/components/EnergyFlow.svelte';
	import UsageChart from '#lib/components/UsageChart.svelte';
	import { bridge, formatWatts, GAS_INTERVAL_MS, POWER_INTERVAL_MS } from '#lib/stores/bridge.svelte.js';

	const powerPoints = $derived.by(() => {
		const now = Date.now();
		return bridge.history.map((value, i) => ({
			date: new Date(now - (bridge.history.length - 1 - i) * POWER_INTERVAL_MS),
			value,
			plot: Math.abs(value)
		}));
	});

	const gasPoints = $derived.by(() => {
		const now = Date.now();
		return bridge.gasHistory.map((value, i) => ({
			date: new Date(now - (bridge.gasHistory.length - 1 - i) * GAS_INTERVAL_MS),
			value
		}));
	});

	const powerDirection = $derived(bridge.latestPower < 0 ? 'teruglevering' : 'verbruik');
	const p1SourceLabel = $derived(
		bridge.p1Sources.find((s) => s.id === bridge.p1Source)?.label ?? bridge.p1Source
	);
</script>

<svelte:head>
	<title>Status · OpenP1Bridge</title>
</svelte:head>

<EnergyFlow
	title={bridge.enabled ? 'Bridge actief' : 'Bridge gepauzeerd'}
	p1={{
		status: bridge.p1Valid ? p1SourceLabel : 'Geen P1-data',
		health: bridge.p1Valid ? 'ok' : 'warn'
	}}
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
		title="Gasstand"
		range="laatste 10 min"
		points={gasPoints}
		seriesKey="gas"
		seriesLabel="Gas"
		color="#f59e0b"
		value={`${bridge.latestGas.toFixed(3)} m³`}
		valueCaption="meterstand"
		formatValue={(v) => `${v.toFixed(3)} m³`}
		formatX={(date) => date.toLocaleTimeString('nl-NL', { hour: '2-digit', minute: '2-digit' })}
	/>
</div>

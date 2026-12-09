<script lang="ts">
	import EnergyFlow from '#lib/components/EnergyFlow.svelte';
	import UsageChart from '#lib/components/UsageChart.svelte';
	import { formatP1Source } from '#lib/settings.js';
	import { bridge, formatWatts } from '#lib/stores/bridge.svelte.js';
	import type { NodeHealth } from '#lib/types.js';

	const powerPoints = $derived.by(() =>
		bridge.history.map((p) => ({
			date: new Date(p.t),
			value: p.v,
			plot: Math.abs(p.v)
		}))
	);

	const gasPoints = $derived.by(() =>
		bridge.gasHistory.map((p) => ({
			date: new Date(p.t),
			value: p.v
		}))
	);

	const powerDirection = $derived(bridge.latestPower < 0 ? 'teruglevering' : 'verbruik');
	// Show where the current reading actually came from. In ESP-NOW mode the
	// configured source is the local input, but the reading may have arrived
	// from the peer instead (dynamic meter/inverter role).
	const p1ActualSource = $derived(
		bridge.p1Valid && bridge.p1.source ? bridge.p1.source : bridge.p1Source
	);
	const p1ViaEspnow = $derived(p1ActualSource === 'espnow');
	const p1SourceLabel = $derived(
		bridge.p1Sources.find((s) => s.id === p1ActualSource)?.label ?? formatP1Source(p1ActualSource)
	);

	const sunspecType = $derived(bridge.pending.sunspecType ?? bridge.sunspecType);
	const sunspecActive = $derived(sunspecType !== 'none');
	const inverterStatus = $derived.by(() => {
		if (!bridge.enabled || !sunspecActive) return 'Uitgeschakeld';
		switch (bridge.sunspec?.state) {
			case 'running':
				return 'Verbonden';
			case 'p1Error':
				return 'P1-fout';
			case 'disabled':
				return 'Gepauzeerd';
			default:
				return 'Wacht op omvormer';
		}
	});
	const inverterHealth = $derived.by((): NodeHealth => {
		if (!bridge.enabled || !sunspecActive) return 'off';
		switch (bridge.sunspec?.state) {
			case 'running':
				return 'ok';
			case 'p1Error':
				return 'error';
			default:
				return 'off';
		}
	});
</script>

<svelte:head>
	<title>Status · OpenP1Bridge</title>
</svelte:head>

<EnergyFlow
	title={bridge.enabled ? 'Bridge actief' : 'Bridge gepauzeerd'}
	p1={{
		status: bridge.enabled ? (bridge.p1Valid ? (p1ViaEspnow ? 'ESP-NOW' : p1SourceLabel) : 'Geen P1-data') : 'Gepauzeerd',
		health: bridge.enabled ? (bridge.p1Valid ? 'ok' : 'warn') : 'off'
	}}
	device={{ status: bridge.enabled ? 'Actief' : 'Gepauzeerd', health: bridge.health }}
	inverter={{ status: inverterStatus, health: inverterHealth }}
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
		formatValue={(v) => `+${v.toFixed(3)} m³`}
		formatX={(date) => date.toLocaleTimeString('nl-NL', { hour: '2-digit', minute: '2-digit' })}
	/>
</div>

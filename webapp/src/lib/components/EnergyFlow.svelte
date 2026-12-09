<script lang="ts">
	import BoltBoldIcon from '@solar-icons/svelte/bold/bolt';
	import CpuBoltBoldIcon from '@solar-icons/svelte/bold/cpu-bolt';
	import Sun2BoldIcon from '@solar-icons/svelte/bold/sun-2';
	import {
		Dialog,
		DialogContent,
		DialogDescription,
		DialogHeader,
		DialogTitle
	} from '#lib/components/ui/dialog/index.js';
	import { formatP1Source } from '#lib/settings.js';
	import { bridge, formatWatts } from '#lib/stores/bridge.svelte.js';
	import type { NodeHealth } from '#lib/types.js';

	interface NodeInfo {
		status: string;
		health: NodeHealth;
	}

	interface Props {
		title: string;
		p1: NodeInfo;
		device: NodeInfo;
		inverter: NodeInfo;
	}

	let { title, p1, device, inverter }: Props = $props();

	const p1Connected = $derived(p1.health !== 'off');
	const deviceConnected = $derived(device.health !== 'off');
	const inverterConnected = $derived(inverter.health !== 'off');

	const p1LinkActive = $derived(p1Connected && deviceConnected);
	const invLinkActive = $derived(inverterConnected && deviceConnected);

	let scroller: HTMLDivElement | undefined = $state();
	let isDragging = $state(false);
	let dragStartX = 0;
	let dragStartScrollLeft = 0;
	// Track whether the pointer moved enough to count as a drag (so a drag does
	// not also open the detail dialog).
	let moved = false;

	// Which node's detail dialog is open, if any.
	let openNode = $state<'p1' | 'device' | 'inverter' | null>(null);

	function onPointerDown(e: PointerEvent) {
		if (e.pointerType !== 'mouse' || e.button !== 0 || !scroller) return;
		isDragging = true;
		moved = false;
		dragStartX = e.clientX;
		dragStartScrollLeft = scroller.scrollLeft;
		scroller.setPointerCapture(e.pointerId);
	}

	function onPointerMove(e: PointerEvent) {
		if (!isDragging || !scroller) return;
		if (Math.abs(e.clientX - dragStartX) > 4) moved = true;
		scroller.scrollLeft = dragStartScrollLeft - (e.clientX - dragStartX);
	}

	function onPointerUp(e: PointerEvent) {
		if (!isDragging || !scroller) return;
		isDragging = false;
		if (scroller.hasPointerCapture(e.pointerId)) {
			scroller.releasePointerCapture(e.pointerId);
		}
	}

	function openDetail(kind: 'p1' | 'device' | 'inverter') {
		// Ignore the click that ends a drag.
		if (moved) return;
		openNode = kind;
	}

	function circleClass(connected: boolean): string {
		return connected
			? 'bg-muted text-[#00bc7d] dark:bg-zinc-800'
			: 'bg-muted text-muted-foreground/60 dark:bg-zinc-800';
	}

	function labelClass(connected: boolean): string {
		return connected ? 'text-[#00bc7d]' : 'text-muted-foreground';
	}

	const p1ActualSource = $derived(
		bridge.p1Valid && bridge.p1.source ? bridge.p1.source : bridge.p1Source
	);
	const p1SourceLabel = $derived(
		bridge.p1Sources.find((s) => s.id === p1ActualSource)?.label ?? formatP1Source(p1ActualSource)
	);
	const powerInputLabel = $derived(
		bridge.powerInput.source === 'usb_c'
			? 'USB-C'
			: bridge.powerInput.source === 'p1'
				? 'Extern / P1'
				: 'Onbekend'
	);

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

	function fmt(value: number, digits = 2): string {
		return Number.isFinite(value) ? value.toFixed(digits) : '—';
	}

	// Detail rows per node, shown in the dialog.
	const p1Rows = $derived.by(() => {
		const p = bridge.p1;
		const rows: { label: string; value: string }[] = [
			{ label: 'Bron', value: p1SourceLabel },
			{ label: 'Vermogen', value: formatWatts(p.power_w) },
			{ label: 'Import', value: `${fmt(p.energy_import_kwh, 3)} kWh` },
			{ label: 'Export', value: `${fmt(p.energy_export_kwh, 3)} kWh` },
			{ label: 'Gas', value: `${fmt(p.gas_m3, 3)} m³` }
		];

		// Per-phase voltage/current. A phase that the meter does not report stays
		// undefined and is shown as "—"; a genuine 0 is shown as 0.
		const phases = [
			{ name: 'L1', v: p.voltage_l1_v, a: p.current_l1_a },
			{ name: 'L2', v: p.voltage_l2_v, a: p.current_l2_a },
			{ name: 'L3', v: p.voltage_l3_v, a: p.current_l3_a }
		];
		for (const ph of phases) {
			rows.push({
				label: `Spanning ${ph.name}`,
				value: ph.v == null || Number.isNaN(ph.v) ? '—' : `${fmt(ph.v, 1)} V`
			});
			rows.push({
				label: `Stroom ${ph.name}`,
				value: ph.a == null || Number.isNaN(ph.a) ? '—' : `${fmt(ph.a, 2)} A`
			});
		}
		return rows;
	});

	const deviceRows = $derived([
		{ label: 'Status', value: bridge.enabled ? 'Actief' : 'Gepauzeerd' },
		{ label: 'Naam', value: bridge.name },
		{ label: 'Hostnaam', value: bridge.hostname },
		{ label: 'IP-adres', value: bridge.wifiIp || '—' },
		{ label: 'Wi-Fi', value: bridge.wifiConnected ? bridge.wifiSsid : 'Offline' },
		{ label: 'Signaal', value: bridge.wifiConnected ? `${bridge.wifiRssi} dBm` : '—' },
		{ label: 'Voeding', value: powerInputLabel },
		{
			label: 'USB-spanning',
			value: bridge.powerInput.valid ? `${bridge.powerInput.usb_voltage_mv} mV` : '—'
		},
		{ label: 'Uptime', value: uptimeLabel },
		{ label: 'Versie', value: `v${bridge.version}` }
	]);

	const inverterRows = $derived([
		{
			label: 'Status',
			value: !bridge.sunspec?.active
				? 'Uitgeschakeld'
				: bridge.sunspec.state === 'running'
					? 'Verbonden'
					: bridge.sunspec.state === 'p1Error'
						? 'P1-fout'
						: bridge.sunspec.state === 'disabled'
							? 'Gepauzeerd'
							: 'Wacht op omvormer'
		},
		{
			label: 'Modbus-ID',
			value: bridge.sunspec?.auto_id
				? bridge.sunspec.slave_id
					? `ID ${bridge.sunspec.slave_id} (auto)`
					: 'Automatisch'
				: String(bridge.sunspecId)
		},
		{
			label: 'RS485',
			value: bridge.sunspec?.baud
				? `${bridge.sunspec.baud} baud · ${bridge.sunspec.parity}`
				: '—'
		},
		{ label: 'Vermogen', value: formatWatts(bridge.p1.power_w) }
	]);
</script>

{#snippet flowWire(active: boolean)}
	<div class="mt-10 flex h-6 w-6 shrink-0 items-center self-start">
		{#if active}
			<svg class="h-6 w-full" fill="none" aria-hidden="true">
				<line
					x1="0"
					y1="12"
					x2="100%"
					y2="12"
					stroke-width="2.5"
					stroke-linecap="round"
					stroke-dasharray="5 5"
					class="flow-line stroke-[#00bc7d]"
				/>
			</svg>
		{:else}
			<svg class="h-6 w-full" viewBox="0 0 24 24" fill="none" aria-hidden="true">
				<path
					d="M 0 12 L 5 12 Q 7 12 8.5 13.5"
					stroke-width="2.5"
					stroke-linecap="round"
					class="stroke-slate-400 dark:stroke-zinc-500"
				/>
				<path
					d="M 15.5 13.5 Q 17 12 19 12 L 24 12"
					stroke-width="2.5"
					stroke-linecap="round"
					class="stroke-slate-400 dark:stroke-zinc-500"
				/>
				<path
					d="M 9 8 L 7.5 5 M 12 7 L 12 3.5 M 15 8 L 16.5 5"
					stroke-width="2"
					stroke-linecap="round"
					class="stroke-slate-400 dark:stroke-zinc-500"
				/>
			</svg>
		{/if}
	</div>
{/snippet}

{#snippet nodeCard(label: string, node: NodeInfo, kind: 'p1' | 'device' | 'inverter')}
	{@const connected = node.health !== 'off'}
	<button
		type="button"
		onclick={() => openDetail(kind)}
		class={`relative w-[calc((100%-2.25rem)/1.6)] shrink-0 snap-start rounded-xl border border-border bg-card text-left drop-shadow-sm transition-colors hover:border-[#00bc7d]/40 dark:ring-1 dark:ring-border dark:drop-shadow-none`}
	>
		<div
			class={`absolute -top-2.5 -left-1 z-10 flex size-12 items-center justify-center rounded-full border-[3px] border-card transition-all duration-300  ${circleClass(connected)}`}
		>
			{#if kind === 'p1'}
				<BoltBoldIcon size={24} />
			{:else if kind === 'device'}
				<CpuBoltBoldIcon size={24} />
			{:else}
				<Sun2BoldIcon size={24} />
			{/if}
		</div>

		<div class="p-1.5 pb-0">
			<div class="flex h-7 items-center rounded-lg bg-muted/65 pr-2 pl-12">
				<span class={`truncate text-xs font-semibold ${labelClass(connected)}`}>{label}</span>
			</div>
		</div>

		<div class="flex min-h-14 items-center justify-center px-2.5 py-2.5 text-center">
			<p
				class={`line-clamp-2 text-xs leading-snug font-medium ${
					connected ? 'text-foreground' : 'text-muted-foreground'
				}`}
			>
				{node.status}
			</p>
		</div>
	</button>
{/snippet}

{#snippet detailRow(label: string, value: string)}
	<div class="flex items-center justify-between gap-3 rounded-lg bg-muted/60 px-3 py-2 text-xs">
		<span class="text-muted-foreground">{label}</span>
		<span class="text-right font-medium text-foreground tabular-nums">{value}</span>
	</div>
{/snippet}

<div
	bind:this={scroller}
	role="region"
	aria-label={title}
	onpointerdown={onPointerDown}
	onpointermove={onPointerMove}
	onpointerup={onPointerUp}
	onpointercancel={onPointerUp}
	class={`-mx-2 -mt-14 mb-2 no-scrollbar flex touch-pan-x scroll-pl-2 items-stretch overflow-x-auto px-2 pt-4 pb-2  select-none ${
		isDragging ? 'cursor-grabbing' : 'cursor-grab snap-x snap-mandatory'
	}`}
>
	{@render nodeCard('P1-meter', p1, 'p1')}
	{@render flowWire(p1LinkActive)}
	{@render nodeCard('Apparaat', device, 'device')}
	{@render flowWire(invLinkActive)}
	{@render nodeCard('Omvormer', inverter, 'inverter')}
</div>

<Dialog open={openNode === 'p1'} onOpenChange={(o) => !o && (openNode = null)}>
	<DialogContent>
		<DialogHeader>
			<DialogTitle>P1-meter</DialogTitle>
			<DialogDescription>{p1.status}</DialogDescription>
		</DialogHeader>
		<div class="grid gap-1.5">
			{#each p1Rows as row (row.label)}
				{@render detailRow(row.label, row.value)}
			{/each}
		</div>
	</DialogContent>
</Dialog>

<Dialog open={openNode === 'device'} onOpenChange={(o) => !o && (openNode = null)}>
	<DialogContent>
		<DialogHeader>
			<DialogTitle>Apparaat</DialogTitle>
			<DialogDescription>{device.status}</DialogDescription>
		</DialogHeader>
		<div class="grid gap-1.5">
			{#each deviceRows as row (row.label)}
				{@render detailRow(row.label, row.value)}
			{/each}
		</div>
	</DialogContent>
</Dialog>

<Dialog open={openNode === 'inverter'} onOpenChange={(o) => !o && (openNode = null)}>
	<DialogContent>
		<DialogHeader>
			<DialogTitle>Omvormer</DialogTitle>
			<DialogDescription>{inverter.status}</DialogDescription>
		</DialogHeader>
		<div class="grid gap-1.5">
			{#each inverterRows as row (row.label)}
				{@render detailRow(row.label, row.value)}
			{/each}
		</div>
	</DialogContent>
</Dialog>

<style>
	.no-scrollbar {
		-ms-overflow-style: none;
		scrollbar-width: none;
	}

	.no-scrollbar::-webkit-scrollbar {
		display: none;
	}

	@keyframes flowDash {
		from {
			stroke-dashoffset: 10;
		}
		to {
			stroke-dashoffset: 0;
		}
	}

	.flow-line {
		animation: flowDash 0.9s linear infinite;
	}
</style>

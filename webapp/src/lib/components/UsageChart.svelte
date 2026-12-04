<script lang="ts">
	import { scaleUtc } from 'd3-scale';
	import { curveMonotoneX } from 'd3-shape';
	import { Area, AreaChart, LinearGradient, type ChartState } from 'layerchart';
	import * as Chart from '#lib/components/ui/chart/index.js';

	export interface UsagePoint {
		date: Date;
		value: number;
		plot?: number;
	}

	interface Props {
		title: string;
		range: string;
		points: UsagePoint[];
		seriesKey: string;
		seriesLabel: string;
		color: string;
		value: string;
		valueCaption?: string;
		valueKey?: string;
		formatX?: (date: Date) => string;
		formatValue?: (value: number) => string;
	}

	let {
		title,
		range,
		points,
		seriesKey,
		seriesLabel,
		color,
		value,
		valueCaption,
		valueKey = 'value',
		formatX = (date: Date) =>
			date.toLocaleTimeString('nl-NL', { hour: '2-digit', minute: '2-digit' }),
		formatValue = (v: number) => `${v}`
	}: Props = $props();

	let context = $state<ChartState | undefined>();
	let chartEl: HTMLDivElement | undefined = $state();
	let pinned = $state(false);
	let pinnedData = $state<UsagePoint | null>(null);

	const chartConfig = $derived({
		[seriesKey]: { label: seriesLabel, color }
	});

	const hovered = $derived((context?.tooltip?.data ?? null) as UsagePoint | null);
	const active = $derived(pinned ? pinnedData : hovered);
	const displayValue = $derived(active ? formatValue(active.value) : value);
	const displayCaption = $derived(
		active ? [valueCaption, formatX(active.date)].filter(Boolean).join(' · ') : null
	);

	function pin(data: UsagePoint) {
		pinnedData = data;
		pinned = true;
	}

	// Klik buiten de grafiek: terug naar de live waarde.
	$effect(() => {
		if (typeof document === 'undefined') return;

		const onDocumentClick = (event: MouseEvent) => {
			if (!pinned) return;
			if (chartEl && event.target instanceof Node && chartEl.contains(event.target)) return;
			pinned = false;
			pinnedData = null;
		};

		document.addEventListener('click', onDocumentClick);
		return () => document.removeEventListener('click', onDocumentClick);
	});
</script>

<div
	class="overflow-hidden rounded-2xl border border-border bg-card shadow-sm dark:shadow-none dark:ring-1 dark:ring-border"
>
	<div class="flex items-start justify-between gap-3 px-4 pt-4">
		<div class="min-w-0">
			<p class="text-xs font-medium text-muted-foreground">{title}</p>
			<p class="mt-1 text-2xl font-semibold text-foreground tabular-nums">{displayValue}</p>
			<p class={`mt-0.5 text-xs text-muted-foreground ${displayCaption ? '' : 'opacity-0'}`}>
				{displayCaption ?? '\u00A0'}
			</p>
		</div>
		<p class="shrink-0 text-[11px] text-muted-foreground">{range}</p>
	</div>

	<div class="mt-2" bind:this={chartEl}>
		<Chart.Container config={chartConfig} class="aspect-auto h-24">
			<AreaChart
				bind:context
				data={points}
				x="date"
				xScale={scaleUtc()}
				padding={0}
				yPadding={[0, 0]}
				axis={false}
				grid={false}
				tooltipContext={{ locked: pinned }}
				onTooltipClick={(_, { data }) => pin(data as UsagePoint)}
				highlight={{
					points: { style: `fill: ${color}; stroke: var(--card); stroke-width: 2;` },
					lines: { style: `stroke: ${color}; stroke-width: 1; opacity: 0.35;` }
				}}
				series={[{ key: seriesKey, label: seriesLabel, value: valueKey, color }]}
			>
				{#snippet tooltip()}{/snippet}

				{#snippet marks({ context })}
					{#each context.series.visibleSeries as s (s.key)}
						<LinearGradient
							stops={[s.color ?? '', `color-mix(in lch, ${s.color} 8%, transparent)`]}
							vertical
						>
							{#snippet children({ gradient })}
								<Area
									seriesKey={s.key}
									curve={curveMonotoneX}
									fillOpacity={0.35}
									line={{ class: 'stroke-1' }}
									motion="tween"
									{...s.props}
									fill={gradient}
								/>
							{/snippet}
						</LinearGradient>
					{/each}
				{/snippet}
			</AreaChart>
		</Chart.Container>
	</div>
</div>

<script lang="ts">
	import * as Card from '#lib/components/ui/card/index.js';

	interface Props {
		history: number[];
		health: 'ok' | 'warn' | 'error' | 'off';
	}

	let { history, health }: Props = $props();

	const latestPower = $derived(history[history.length - 1] ?? 0);

	const chartPoints = $derived.by(() => {
		const maxAbs = 3000;
		const w = 300;
		const h = 84;
		const padY = 8;
		return history.map((val, i) => {
			const x = (i / Math.max(1, history.length - 1)) * w;
			const normalized = Math.min(1, Math.abs(val) / maxAbs);
			const y = padY + (1 - normalized) * (h - padY * 2);
			return { x, y };
		});
	});

	const linePath = $derived(
		chartPoints
			.map((p, i) => `${i === 0 ? 'M' : 'L'} ${p.x.toFixed(1)} ${p.y.toFixed(1)}`)
			.join(' ')
	);

	const areaPath = $derived(
		chartPoints.length > 0
			? `${linePath} L ${chartPoints[chartPoints.length - 1].x.toFixed(1)} 92 L 0 92 Z`
			: ''
	);

	const lastPoint = $derived(chartPoints[chartPoints.length - 1] ?? { x: 300, y: 50 });

	const strokeClass = $derived(
		health === 'error'
			? 'stroke-rose-500'
			: health === 'warn'
				? 'stroke-amber-500'
				: health === 'off'
					? 'stroke-slate-400'
					: 'stroke-emerald-500'
	);

	const badgeBg = $derived(
		health === 'error'
			? 'bg-rose-600'
			: health === 'warn'
				? 'bg-amber-500'
				: health === 'off'
					? 'bg-slate-500'
					: 'bg-emerald-600'
	);

	const stopColor = $derived(
		health === 'error'
			? '#f43f5e'
			: health === 'warn'
				? '#f59e0b'
				: health === 'off'
					? '#94a3b8'
					: '#10b981'
	);

	function formatWatts(watts: number): string {
		const sign = watts > 0 ? '+' : '';
		return `${sign}${watts.toLocaleString('nl-NL')} W`;
	}
</script>

<Card.Root class="mb-4">
	<Card.Header>
		<Card.Title>Actueel vermogen</Card.Title>
		<Card.Action class="text-xs text-muted-foreground">live</Card.Action>
	</Card.Header>

	<Card.Content>
		<div class="relative h-28 w-full">
			<svg class="h-full w-full overflow-visible" viewBox="0 0 300 96" preserveAspectRatio="none">
				<defs>
					<linearGradient id="powerArea" x1="0" y1="0" x2="0" y2="1">
						<stop offset="0%" stop-color={stopColor} stop-opacity="0.22" />
						<stop offset="100%" stop-color={stopColor} stop-opacity="0.0" />
					</linearGradient>
				</defs>

				<line x1="0" y1="22" x2="300" y2="22" class="stroke-slate-100 dark:stroke-zinc-800" />
				<line x1="0" y1="48" x2="300" y2="48" class="stroke-slate-100 dark:stroke-zinc-800" />
				<line x1="0" y1="74" x2="300" y2="74" class="stroke-slate-100 dark:stroke-zinc-800" />

				<path d={areaPath} fill="url(#powerArea)" class="transition-all duration-500 ease-out" />
				<path
					d={linePath}
					fill="none"
					stroke-width="2.5"
					stroke-linecap="round"
					stroke-linejoin="round"
					class={`transition-all duration-500 ease-out ${strokeClass}`}
				/>

				<circle
					cx={lastPoint.x}
					cy={lastPoint.y}
					r="4.5"
					class={`fill-white stroke-[2.5] transition-all duration-500 ease-out dark:fill-zinc-900 ${strokeClass}`}
				/>
			</svg>

			<div
				class={`pointer-events-none absolute -translate-y-1/2 rounded-full px-2.5 py-0.5 text-[11px] font-semibold text-white tabular-nums shadow-sm transition-all duration-500 ease-out ${badgeBg}`}
				style={`right: 10px; top: ${Math.min(78, Math.max(18, (lastPoint.y / 96) * 100))}%;`}
			>
				{formatWatts(latestPower)}
			</div>
		</div>
	</Card.Content>
</Card.Root>

<script lang="ts">
	import type { NodeHealth } from '#lib/types.js';

	interface Props {
		label: string;
		value: string;
		health?: NodeHealth;
	}

	let { label, value, health }: Props = $props();

	const valueClass = $derived.by(() => {
		switch (health) {
			case 'ok':
				return 'text-emerald-600 dark:text-emerald-400';
			case 'warn':
				return 'text-amber-600 dark:text-amber-400';
			case 'error':
				return 'text-rose-600 dark:text-rose-400';
			case 'off':
				return 'text-muted-foreground';
			default:
				return 'text-foreground';
		}
	});
</script>

<div class="flex items-center justify-between gap-3 rounded-xl bg-muted/60 px-3 py-2 text-xs">
	<span class="text-muted-foreground">{label}</span>
	<span class={`text-right font-medium tabular-nums ${valueClass}`}>{value}</span>
</div>

<script lang="ts">
	import type { NodeHealth } from '#lib/types.js';

	interface Props {
		label: string;
		health: NodeHealth;
		pulse?: boolean;
	}

	let { label, health, pulse = false }: Props = $props();

	const styles = $derived.by(() => {
		switch (health) {
			case 'ok':
				return {
					pill: 'border-emerald-500/25 bg-emerald-500/12 text-emerald-700 dark:text-emerald-300',
					dot: 'bg-emerald-500'
				};
			case 'warn':
				return {
					pill: 'border-amber-500/25 bg-amber-500/12 text-amber-700 dark:text-amber-300',
					dot: 'bg-amber-500'
				};
			case 'error':
				return {
					pill: 'border-rose-500/25 bg-rose-500/12 text-rose-700 dark:text-rose-300',
					dot: 'bg-rose-500'
				};
			case 'off':
				return {
					pill: 'border-slate-400/25 bg-slate-500/10 text-slate-600 dark:text-slate-400',
					dot: 'bg-slate-400'
				};
		}
	});
</script>

<span
	class={`inline-flex items-center gap-1.5 rounded-full border px-2.5 py-0.5 text-[11px] font-medium ${styles.pill}`}
>
	<span class="relative flex size-1.5">
		{#if pulse}
			<span
				class={`absolute inline-flex h-full w-full animate-ping rounded-full opacity-75 ${styles.dot}`}
			></span>
		{/if}
		<span class={`relative inline-flex size-1.5 rounded-full ${styles.dot}`}></span>
	</span>
	{label}
</span>

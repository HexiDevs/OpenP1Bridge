<script lang="ts">
	interface Props {
		label: string;
		description: string;
		checked: boolean;
		onchange?: (checked: boolean) => void;
	}

	let { label, description, checked = $bindable(), onchange }: Props = $props();
</script>

<div class="flex items-start justify-between gap-4 py-2.5">
	<div class="space-y-1">
		<p class="text-sm font-medium text-foreground">{label}</p>
		<p class="text-xs leading-relaxed text-muted-foreground">{description}</p>
	</div>

	<button
		type="button"
		role="switch"
		aria-checked={checked}
		aria-label={label}
		onclick={() => {
			checked = !checked;
			onchange?.(checked);
		}}
		class={`relative mt-0.5 inline-flex h-7 w-12 shrink-0 items-center rounded-full border transition-colors duration-200 ${
			checked
				? 'border-emerald-500 bg-emerald-500'
				: 'border-slate-300 bg-slate-200 dark:border-zinc-700 dark:bg-zinc-800'
		}`}
	>
		<span
			class={`inline-block size-5 rounded-full bg-white shadow-xs transition-transform duration-200 ${
				checked ? 'translate-x-6' : 'translate-x-1'
			}`}
		></span>
	</button>
</div>

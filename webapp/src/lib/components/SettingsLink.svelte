<script lang="ts">
	import AltArrowRightLinearIcon from '@solar-icons/svelte/linear/alt-arrow-right';

	interface Props {
		label: string;
		value: string;
		href: string;
	}

	let { label, value, href }: Props = $props();
</script>

<a
	{href}
	class="group flex items-center justify-between gap-3 rounded-lg py-2.5 transition-colors hover:text-foreground active:bg-muted/60"
>
	<div class="min-w-0">
		<p class="text-sm font-medium text-foreground">{label}</p>
		<p class="mt-0.5 truncate text-xs text-muted-foreground tabular-nums">{value}</p>
	</div>
	<AltArrowRightLinearIcon
		size={16}
		class="shrink-0 text-muted-foreground transition-transform group-active:translate-x-0.5"
	/>
</a>

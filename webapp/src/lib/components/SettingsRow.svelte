<script lang="ts">
	interface Props {
		label: string;
		value: string;
	}

	let { label, value }: Props = $props();
</script>

<div class="py-2.5">
	<p class="text-sm font-medium text-foreground">{label}</p>
	<p class="mt-0.5 text-xs text-muted-foreground tabular-nums">{value}</p>
</div>

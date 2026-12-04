<script lang="ts">
	import { bridge } from '#lib/stores/bridge.svelte.js';
</script>

{#if bridge.restarting}
	<div
		class="fixed inset-0 z-50 flex items-center justify-center bg-background/60 backdrop-blur-md"
		role="alertdialog"
		aria-busy="true"
		aria-label="Bridge wordt herstart"
	>
		<div class="flex flex-col items-center gap-3">
			<span
				class="size-10 animate-spin rounded-full border-3 border-muted border-t-[#00bc7d]"
				aria-hidden="true"
			></span>
			<p class="text-xs font-medium text-muted-foreground">Bridge wordt herstart…</p>
		</div>
	</div>
{/if}

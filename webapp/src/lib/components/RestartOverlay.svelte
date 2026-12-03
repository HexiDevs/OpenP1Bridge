<script lang="ts">
	import RefreshLinearIcon from '@solar-icons/svelte/linear/refresh';
	import { bridge } from '#lib/stores/bridge.svelte.js';
</script>

{#if bridge.restarting}
	<div
		class="fixed inset-0 z-50 flex items-center justify-center bg-slate-950/70 backdrop-blur-sm"
		role="alertdialog"
		aria-busy="true"
		aria-label="Bridge wordt herstart"
	>
		<div
			class="mx-4 w-full max-w-xs rounded-2xl bg-white p-6 text-center shadow-xl ring-1 ring-black/5 dark:bg-zinc-900 dark:ring-white/10"
		>
			<div class="mx-auto flex size-12 items-center justify-center rounded-full bg-[#00bc7d]/10">
				<RefreshLinearIcon size={24} class="animate-spin text-[#00bc7d]" />
			</div>
			<p class="mt-4 text-sm font-semibold text-foreground">Bridge wordt herstart</p>
			<p class="mt-1 text-xs leading-relaxed text-muted-foreground">
				Wijzigingen worden opgeslagen en het apparaat start opnieuw op. Opnieuw verbinden…
			</p>
		</div>
	</div>
{/if}

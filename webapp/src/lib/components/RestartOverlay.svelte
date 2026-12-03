<script lang="ts">
	import RefreshLinearIcon from '@solar-icons/svelte/linear/refresh';
	import { bridge } from '#lib/stores/bridge.svelte.js';
</script>

{#if bridge.restarting}
	<div
		class="fixed inset-0 z-50 flex items-center justify-center bg-[#2d303f]/85 px-6 backdrop-blur-sm"
		role="alertdialog"
		aria-busy="true"
		aria-label="Bridge wordt herstart"
	>
		<div
			class="w-full max-w-xs overflow-hidden rounded-2xl bg-white shadow-xl ring-1 ring-black/5 dark:bg-zinc-900 dark:ring-white/10"
		>
			<div class="h-1 bg-[#00bc7d]" aria-hidden="true"></div>

			<div class="flex flex-col items-center px-6 py-7 text-center">
				<div
					class="flex size-12 items-center justify-center rounded-full bg-[#00bc7d]/12 text-[#00bc7d]"
				>
					<RefreshLinearIcon size={24} class="animate-spin" />
				</div>

				<h2 class="mt-4 font-display text-sm tracking-wide text-foreground uppercase">
					Bridge wordt herstart
				</h2>
				<p class="mt-2 text-xs leading-relaxed text-muted-foreground">
					Wijzigingen worden opgeslagen en het apparaat start opnieuw op. Opnieuw verbinden…
				</p>

				<span
					class="mt-4 inline-flex items-center gap-1.5 rounded-full border border-emerald-500/25 bg-emerald-500/12 px-2.5 py-0.5 text-[11px] font-medium text-emerald-700 dark:text-emerald-300"
				>
					<span class="relative flex size-1.5">
						<span
							class="absolute inline-flex h-full w-full animate-ping rounded-full bg-emerald-500 opacity-75"
						></span>
						<span class="relative inline-flex size-1.5 rounded-full bg-emerald-500"></span>
					</span>
					Bezig…
				</span>
			</div>
		</div>
	</div>
{/if}

<script lang="ts">
	import AltArrowDownLinearIcon from '@solar-icons/svelte/linear/alt-arrow-down';
	import CheckCircleLinearIcon from '@solar-icons/svelte/linear/check-circle';
	import { localeMeta, type Locale } from '#lib/i18n.js';
	import { locale } from '#lib/stores/locale.svelte.js';

	let open = $state(false);
	let root: HTMLDivElement;

	const current = $derived(localeMeta[locale.current]);
	const entries = Object.entries(localeMeta) as [Locale, (typeof localeMeta)[Locale]][];

	function select(code: Locale) {
		open = false;
		void locale.setLocale(code);
	}

	$effect(() => {
		if (!open || typeof document === 'undefined') return;

		function onPointerDown(event: PointerEvent) {
			if (root && !root.contains(event.target as Node)) open = false;
		}

		function onKeyDown(event: KeyboardEvent) {
			if (event.key === /* @wc-ignore */ 'Escape') open = false;
		}

		document.addEventListener('pointerdown', onPointerDown);
		document.addEventListener('keydown', onKeyDown);
		return () => {
			document.removeEventListener('pointerdown', onPointerDown);
			document.removeEventListener('keydown', onKeyDown);
		};
	});
</script>

<div class="relative" bind:this={root}>
	<button
		type="button"
		onclick={() => (open = !open)}
		aria-label="Taal wijzigen"
		aria-haspopup="listbox"
		aria-expanded={open}
		title={`Taal: ${current.label}`}
		class="flex h-9 shrink-0 items-center gap-1.5 rounded-full bg-white/15 pr-2 pl-2.5 text-white transition-colors outline-none hover:bg-white/25 focus-visible:ring-2 focus-visible:ring-white/70 active:bg-white/30"
	>
		<span class="lang-flag" style={`--flag-index: ${current.flagIndex}`} aria-hidden="true"></span>
		<span class="text-[11px] font-semibold tracking-wide">{current.code}</span>
		<AltArrowDownLinearIcon size={12} class={`transition-transform ${open ? 'rotate-180' : ''}`} />
	</button>

	{#if open}
		<ul
			role="listbox"
			aria-label="Taal"
			class="absolute top-full right-0 z-50 mt-1.5 min-w-40 overflow-hidden rounded-md border border-border bg-white py-1 text-slate-900 shadow-lg dark:bg-zinc-900 dark:text-zinc-100"
		>
			{#each entries as [code, meta] (code)}
				<li role="none">
					<button
						type="button"
						role="option"
						aria-selected={locale.current === code}
						onclick={() => select(code)}
						class="flex w-full items-center gap-2.5 px-2.5 py-2 text-left text-xs transition-colors hover:bg-slate-100 dark:hover:bg-zinc-800"
					>
						<span class="lang-flag" style={`--flag-index: ${meta.flagIndex}`} aria-hidden="true"
						></span>
						<span class="flex-1 font-medium">{meta.label}</span>
						<span class="text-[10px] font-semibold tracking-wide text-muted-foreground">
							{meta.code}
						</span>
						{#if locale.current === code}
							<CheckCircleLinearIcon size={15} class="text-emerald-600 dark:text-emerald-400" />
						{/if}
					</button>
				</li>
			{/each}
		</ul>
	{/if}
</div>

<style>
	.lang-flag {
		width: 20px;
		height: 14px;
		flex: none;
		border-radius: 1px;
		background-image: url('/flags-pixel.png');
		background-repeat: no-repeat;
		background-size: 40px 14px;
		background-position: calc(var(--flag-index) * -20px) 0;
		image-rendering: pixelated;
		box-shadow: 0 0 0 1px rgb(255 255 255 / 0.25);
	}
</style>

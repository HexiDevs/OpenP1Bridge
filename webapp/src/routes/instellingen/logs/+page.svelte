<script lang="ts">
	import { onMount } from 'svelte';
	import RefreshLinearIcon from '@solar-icons/svelte/linear/refresh';
	import { bridge } from '#lib/stores/bridge.svelte.js';

	let logs = $state<string[]>([]);
	let loading = $state(false);
	let error = $state<string | null>(null);
	let live = $state(false);

	async function load() {
		loading = true;
		error = null;
		try {
			logs = await bridge.getLogs();
		} catch {
			error = 'Kon logs niet ophalen';
		} finally {
			loading = false;
		}
	}

	function toggleLive() {
		live = !live;
		bridge.setLogsLive(live);
		if (live) {
			// Start from the current buffer, then append streamed lines.
			bridge.liveLogs = [...logs];
		}
	}

	// The lines shown: the live stream when enabled, otherwise the snapshot.
	const shown = $derived(live ? bridge.liveLogs : logs);

	let scroller: HTMLDivElement | undefined = $state();

	// While live, keep the view pinned to the newest line.
	$effect(() => {
		void shown.length;
		if (live && scroller) {
			scroller.scrollTop = scroller.scrollHeight;
		}
	});

	// Colour a line by its ESP-IDF level letter: "E (123) tag: ..." etc.
	function lineClass(line: string): string {
		const level = line.trimStart()[0];
		switch (level) {
			case 'E':
				return 'text-rose-400';
			case 'W':
				return 'text-amber-400';
			case 'I':
				return 'text-emerald-300';
			case 'D':
				return 'text-sky-300';
			case 'V':
				return 'text-zinc-400';
			default:
				return 'text-zinc-300';
		}
	}

	onMount(() => {
		void load();
		return () => {
			// Leaving the page: stop streaming so the device goes quiet again.
			if (live) bridge.setLogsLive(false);
		};
	});
</script>

<svelte:head>
	<title>Logs · OpenP1Bridge</title>
</svelte:head>

<div class="-mx-2 flex flex-col">
	<div class="flex items-center justify-between gap-3 px-2 pb-2">
		<div class="flex shrink-0 items-center gap-2">
			<button
				type="button"
				onclick={toggleLive}
				class={`rounded-lg border px-2.5 py-1 text-[11px] font-medium transition-colors ${
					live
						? 'border-[#00bc7d] bg-[#00bc7d]/10 text-[#00bc7d]'
						: 'border-border text-muted-foreground hover:text-foreground'
				}`}
			>
				{live ? 'Live aan' : 'Live uit'}
			</button>
			<button
				type="button"
				onclick={load}
				disabled={loading || live}
				class="flex items-center gap-1.5 rounded-lg border border-border px-2.5 py-1 text-[11px] font-medium text-muted-foreground transition-colors hover:text-foreground disabled:opacity-60"
			>
				<RefreshLinearIcon size={13} class={loading ? 'animate-spin' : ''} />
				Vernieuwen
			</button>
		</div>
	</div>

	{#if error}
		<p class="px-2 pb-2 text-xs font-medium text-rose-600 dark:text-rose-400">{error}</p>
	{/if}

	<div
		bind:this={scroller}
		class="h-[calc(100dvh-11rem)] overflow-auto bg-[#1b1e27] px-3 py-2 font-mono text-[11px] leading-relaxed"
	>
		{#if shown.length === 0}
			<p class="text-zinc-500">{loading ? 'Laden…' : 'Geen logs.'}</p>
		{:else}
			{#each shown as line, i (i)}
				<p class={`whitespace-pre ${lineClass(line)}`}>{line}</p>
				{#if i < shown.length - 1}
					<div class="h-2"></div>
				{/if}
			{/each}
		{/if}
	</div>
</div>

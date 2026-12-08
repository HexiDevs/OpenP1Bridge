<script lang="ts">
	import { goto } from '$app/navigation';
	import { bridge } from '#lib/stores/bridge.svelte.js';

	let code = $state('');

	const canSubmit = $derived(
		/^\d{4,6}$/.test(code) && !bridge.unlocking && bridge.pinLockoutSeconds === 0
	);

	async function submit() {
		if (!canSubmit) return;
		const ok = await bridge.unlock(code);
		code = '';
		if (ok) await goto('/', { replaceState: true });
	}
</script>

<svelte:head>
	<title>Inloggen · OpenP1Bridge</title>
</svelte:head>

<div class="flex justify-center px-2 pt-6">
	<form
		class="w-full max-w-sm space-y-3"
		onsubmit={(event) => {
			event.preventDefault();
			void submit();
		}}
	>
		<label class="block text-sm font-medium text-foreground" for="access-code">
			Toegangscode
		</label>
		<input
			id="access-code"
			type="password"
			inputmode="numeric"
			autocomplete="current-password"
			maxlength={6}
			placeholder="••••••"
			bind:value={code}
			class="h-11 w-full rounded-sm border border-input bg-background px-3 text-center text-lg tracking-[0.3em] text-foreground outline-none placeholder:tracking-[0.3em] focus:border-[#00bc7d] focus:outline-none"
		/>

		{#if bridge.unlockError}
			<p class="text-center text-xs font-medium text-rose-600 dark:text-rose-400">
				{bridge.unlockError}
			</p>
		{:else if bridge.pinLockoutSeconds > 0}
			<p class="text-center text-xs font-medium text-rose-600 dark:text-rose-400">
				Te veel pogingen. Probeer opnieuw over {bridge.pinLockoutSeconds}s.
			</p>
		{/if}

		<button
			type="submit"
			disabled={!canSubmit}
			class={`h-10 w-full rounded-sm border text-sm font-semibold transition-colors ${
				canSubmit
					? 'border-[#00a86f] bg-[#00bc7d] text-white hover:bg-[#00a86f] active:bg-[#009663]'
					: 'border-border bg-muted text-muted-foreground'
			}`}
		>
			{bridge.unlocking ? 'Inloggen…' : 'Inloggen'}
		</button>

		<p class="text-center text-[11px] leading-relaxed text-muted-foreground/80">
			Toegangscode vergeten? Houd de resetknop (BOOT) 10 seconden ingedrukt om het apparaat te
			resetten.
		</p>
	</form>
</div>

<script lang="ts">
	import BackspaceLinearIcon from '@solar-icons/svelte/linear/backspace';
	import LockKeyholeLinearIcon from '@solar-icons/svelte/linear/lock-keyhole';
	import {
		Dialog,
		DialogContent,
		DialogDescription,
		DialogHeader,
		DialogTitle
	} from '#lib/components/ui/dialog/index.js';
	import { bridge } from '#lib/stores/bridge.svelte.js';

	const MAX_DIGITS = 6;
	const MIN_DIGITS = 4;

	let code = $state('');
	let forgotOpen = $state(false);

	const canSubmit = $derived(
		code.length >= MIN_DIGITS &&
			code.length <= MAX_DIGITS &&
			!bridge.unlocking &&
			bridge.pinLockoutSeconds === 0
	);

	function press(digit: string) {
		if (code.length >= MAX_DIGITS || bridge.pinLockoutSeconds > 0) return;
		bridge.unlockError = null;
		code += digit;
	}

	function backspace() {
		code = code.slice(0, -1);
	}

	function onKeydown(event: KeyboardEvent) {
		if (forgotOpen || bridge.pinLockoutSeconds > 0) return;
		if (/^[0-9]$/.test(event.key)) {
			event.preventDefault();
			press(event.key);
		} else if (event.key === 'Backspace') {
			event.preventDefault();
			backspace();
		} else if (event.key === 'Enter' && canSubmit) {
			event.preventDefault();
			void submit();
		}
	}

	async function submit() {
		if (!canSubmit) return;
		const entered = code;
		const ok = await bridge.unlock(entered);
		// Keep the code on success (the overlay is about to disappear) but clear
		// it when the attempt failed so the next try starts empty.
		if (!ok) code = '';
	}

	function confirmReset() {
		forgotOpen = false;
		bridge.factoryReset();
	}
</script>

<svelte:window onkeydown={onKeydown} />

<div
	class="fixed inset-0 z-40 overflow-y-auto bg-[#2d303f]"
	role="dialog"
	aria-modal="true"
	aria-label="Voer de toegangscode in"
>
	<div
		class="mx-auto flex min-h-dvh w-full max-w-lg flex-col bg-slate-50 font-sans text-slate-900 shadow-md dark:bg-zinc-900 dark:text-zinc-100"
	>
		<header class="flex items-center justify-center gap-2 bg-[#00bc7d] px-4 pt-5 pb-3 text-white">
			<LockKeyholeLinearIcon size={18} />
			<h1 class="font-display text-lg tracking-wide uppercase">Vergrendeld</h1>
		</header>

		<main class="flex flex-1 flex-col items-center justify-center gap-5 px-6 pb-10">
			<div class="flex w-full max-w-xs flex-col items-center gap-2 text-center">
				<span
					class="flex size-14 items-center justify-center rounded-full bg-[#00bc7d]/10 text-[#00bc7d]"
				>
					<LockKeyholeLinearIcon size={26} />
				</span>
				<p class="text-xs leading-relaxed text-muted-foreground">
					Voer de toegangscode in om de bediening te ontgrendelen.
				</p>
			</div>

			<div class="flex h-8 items-center justify-center gap-3" aria-live="polite">
				{#if code.length === 0}
					<span class="text-xs text-muted-foreground">
						Voer {MIN_DIGITS}–{MAX_DIGITS} cijfers in
					</span>
				{:else}
					{#each code as _, i (i)}
						<span class="size-3.5 rounded-full bg-[#00bc7d]" aria-hidden="true"></span>
					{/each}
					<span class="sr-only">{code.length} cijfers ingevoerd</span>
				{/if}
			</div>

			{#if bridge.unlockError}
				<p class="text-center text-xs font-medium text-rose-600 dark:text-rose-400">
					{bridge.unlockError}
				</p>
			{:else if bridge.pinLockoutSeconds > 0}
				<p class="text-center text-xs font-medium text-rose-600 dark:text-rose-400">
					Te veel pogingen. Probeer opnieuw over {bridge.pinLockoutSeconds}s.
				</p>
			{/if}

			<div class="grid w-full max-w-xs grid-cols-3 gap-3">
				{#each ['1', '2', '3', '4', '5', '6', '7', '8', '9'] as digit (digit)}
					<button
						type="button"
						onclick={() => press(digit)}
						disabled={bridge.pinLockoutSeconds > 0}
						class="flex aspect-square w-full items-center justify-center rounded-2xl border border-border bg-card text-2xl font-semibold text-foreground shadow-sm transition-colors hover:bg-muted active:bg-muted disabled:opacity-40"
					>
						{digit}
					</button>
				{/each}

				<div></div>
				<button
					type="button"
					onclick={() => press('0')}
					disabled={bridge.pinLockoutSeconds > 0}
					class="flex aspect-square w-full items-center justify-center rounded-2xl border border-border bg-card text-2xl font-semibold text-foreground shadow-sm transition-colors hover:bg-muted active:bg-muted disabled:opacity-40"
				>
					0
				</button>
				<button
					type="button"
					onclick={backspace}
					disabled={code.length === 0}
					aria-label="Wis laatste cijfer"
					class="flex aspect-square w-full items-center justify-center rounded-2xl text-muted-foreground transition-colors hover:bg-muted active:bg-muted disabled:opacity-40"
				>
					<BackspaceLinearIcon size={22} />
				</button>
			</div>

			<button
				type="button"
				onclick={submit}
				disabled={!canSubmit}
				class={`h-11 w-full max-w-xs rounded-xl text-sm font-semibold transition-colors ${
					canSubmit
						? 'bg-[#00bc7d] text-white hover:bg-[#00a86f] active:bg-[#009663]'
						: 'bg-muted text-muted-foreground'
				}`}
			>
				{bridge.unlocking ? 'Ontgrendelen…' : 'Ontgrendelen'}
			</button>

			<button
				type="button"
				onclick={() => (forgotOpen = true)}
				class="text-xs font-medium text-[#00bc7d] transition-colors hover:underline"
			>
				Wachtwoord vergeten?
			</button>
		</main>
	</div>
</div>

<Dialog open={forgotOpen} onOpenChange={(open) => (forgotOpen = open)}>
	<DialogContent>
		<DialogHeader>
			<DialogTitle>Wachtwoord vergeten?</DialogTitle>
			<DialogDescription>
				De toegangscode kan niet worden hersteld. Om te voorkomen dat opgeslagen gegevens
				(wachtwoorden en tokens) uitlekken, wist dit alle gebruikersgegevens en start het apparaat
				opnieuw op met de fabrieksinstellingen.
			</DialogDescription>
		</DialogHeader>
		<p class="text-xs font-medium text-rose-600 dark:text-rose-400">
			Je moet het apparaat daarna volledig opnieuw instellen (waaronder Wi-Fi).
		</p>
		<div class="grid grid-cols-2 gap-2">
			<button
				type="button"
				onclick={() => (forgotOpen = false)}
				class="h-10 rounded-xl border border-border text-xs font-medium text-muted-foreground transition-colors hover:bg-muted"
			>
				Annuleren
			</button>
			<button
				type="button"
				onclick={confirmReset}
				class="h-10 rounded-xl bg-rose-500/15 text-xs font-semibold text-rose-600 transition-colors hover:bg-rose-500/25 dark:text-rose-400"
			>
				Alles wissen en herstarten
			</button>
		</div>
	</DialogContent>
</Dialog>

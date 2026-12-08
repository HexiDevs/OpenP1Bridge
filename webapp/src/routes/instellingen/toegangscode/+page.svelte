<script lang="ts">
	import ShieldKeyholeLinearIcon from '@solar-icons/svelte/linear/shield-keyhole';
	import {
		Dialog,
		DialogContent,
		DialogDescription,
		DialogHeader,
		DialogTitle
	} from '#lib/components/ui/dialog/index.js';
	import { Button } from '#lib/components/ui/button/index.js';
	import { InputGroup, InputGroupInput } from '#lib/components/ui/input-group/index.js';
	import { bridge } from '#lib/stores/bridge.svelte.js';

	const enabled = $derived(bridge.pending.pinEnabled ?? bridge.pinEnabled);

	let code = $state('');
	let confirm = $state('');
	let error = $state<string | null>(null);
	let saved = $state(false);
	let busy = $state(false);
	let disableOpen = $state(false);

	function reset() {
		code = '';
		confirm = '';
		error = null;
	}

	async function save() {
		if (!/^\d{4,6}$/.test(code)) {
			error = 'Voer een code van 4 tot 6 cijfers in.';
			return;
		}
		if (code !== confirm) {
			error = 'De codes komen niet overeen.';
			return;
		}
		busy = true;
		const ok = await bridge.setPin(code);
		busy = false;
		if (!ok) {
			error = 'Opslaan mislukt. Probeer het opnieuw.';
			return;
		}
		reset();
		saved = true;
		setTimeout(goBack, 550);
	}

	async function disable() {
		busy = true;
		const ok = await bridge.disablePin();
		busy = false;
		disableOpen = false;
		if (!ok) {
			error = 'Uitschakelen mislukt. Probeer het opnieuw.';
			return;
		}
		saved = true;
		setTimeout(goBack, 550);
	}

	function goBack() {
		if (typeof window !== 'undefined' && window.history.length > 1) {
			window.history.back();
		}
	}
</script>

<svelte:head>
	<title>Toegangscode · OpenP1Bridge</title>
</svelte:head>

<div class="space-y-4 px-2">
	<p class="text-xs leading-relaxed text-muted-foreground">
		Vraag een 4–6-cijferige toegangscode voordat de bediening gegevens toont of wijzigingen
		accepteert. De code wordt op het apparaat opgeslagen; een wijziging gaat in na een herstart.
	</p>

	<div class="space-y-3">
		<div class="space-y-1.5">
			<label class="text-sm font-medium text-foreground" for="pin-code">
				{enabled ? 'Nieuwe code' : 'Code'}
			</label>
			<InputGroup class="h-12 rounded-sm bg-card">
				<InputGroupInput
					id="pin-code"
					type="password"
					inputmode="numeric"
					autocomplete="off"
					maxlength={6}
					placeholder="••••••"
					bind:value={code}
					class="px-4 text-center text-xl tracking-[0.3em] placeholder:tracking-[0.3em]"
				/>
			</InputGroup>
		</div>

		<div class="space-y-1.5">
			<label class="text-sm font-medium text-foreground" for="pin-confirm">Bevestig code</label>
			<InputGroup class="h-12 rounded-sm bg-card">
				<InputGroupInput
					id="pin-confirm"
					type="password"
					inputmode="numeric"
					autocomplete="off"
					maxlength={6}
					placeholder="••••••"
					bind:value={confirm}
					class="px-4 text-center text-xl tracking-[0.3em] placeholder:tracking-[0.3em]"
				/>
			</InputGroup>
		</div>

		<p class="text-[11px] text-muted-foreground">
			4 tot 6 cijfers. Alleen cijfers zijn toegestaan.
		</p>
	</div>

	{#if error}
		<p class="text-xs font-medium text-rose-600 dark:text-rose-400">{error}</p>
	{/if}

	<Button
		type="button"
		onclick={save}
		disabled={busy}
		size="lg"
		class="h-11 w-full rounded-sm bg-[#00bc7d] text-sm font-semibold text-white hover:bg-[#00a86f] active:bg-[#009663] disabled:opacity-60"
	>
		{saved ? 'Opgeslagen' : enabled ? 'Code wijzigen' : 'Inschakelen'}
	</Button>

	{#if enabled}
		<button
			type="button"
			onclick={() => (disableOpen = true)}
			class="w-full rounded-sm border border-rose-500/30 px-4 py-2.5 text-sm font-medium text-rose-600 transition-colors hover:bg-rose-500/10 dark:text-rose-400"
		>
			Toegangscode uitschakelen
		</button>
	{/if}

	<p class="text-center text-[11px] leading-relaxed text-muted-foreground">
		Deze wijziging wordt toegepast nadat je de bridge herstart.
	</p>
</div>

<Dialog open={disableOpen} onOpenChange={(open) => (disableOpen = open)}>
	<DialogContent>
		<DialogHeader>
			<DialogTitle>Toegangscode uitschakelen?</DialogTitle>
			<DialogDescription>
				Zonder toegangscode kan iedereen op het netwerk de bediening openen en instellingen
				wijzigen.
			</DialogDescription>
		</DialogHeader>
		<div class="grid grid-cols-2 gap-2">
			<button
				type="button"
				onclick={() => (disableOpen = false)}
				class="h-10 rounded-sm border border-border text-xs font-medium text-muted-foreground transition-colors hover:bg-muted"
			>
				Annuleren
			</button>
			<button
				type="button"
				onclick={disable}
				disabled={busy}
				class="h-10 rounded-sm bg-rose-500/15 text-xs font-semibold text-rose-600 transition-colors hover:bg-rose-500/25 dark:text-rose-400"
			>
				Uitschakelen
			</button>
		</div>
	</DialogContent>
</Dialog>

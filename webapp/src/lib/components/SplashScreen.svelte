<script lang="ts">
	interface Props {
		/** Text shown under the spinner. */
		caption: string;
		/** Accessible label for the overlay; defaults to the caption. */
		label?: string;
	}

	let { caption, label = caption }: Props = $props();
</script>

<!--
	Full-screen splash that matches the static boot screen in app.html (same
	background, spinner and caption), so loading and restarting look identical.
-->
<div
	class="fixed inset-0 z-[100] flex items-center justify-center bg-slate-50 text-slate-500 dark:bg-zinc-900 dark:text-zinc-400"
	role="alertdialog"
	aria-busy="true"
	aria-label={label}
>
	<div class="flex flex-col items-center gap-3 p-6 text-center">
		<span
			class="size-10 animate-spin rounded-full border-3 border-border border-t-[#00bc7d] motion-reduce:animate-none"
			aria-hidden="true"
		></span>
		<p class="text-xs font-medium">{caption}</p>
	</div>
</div>

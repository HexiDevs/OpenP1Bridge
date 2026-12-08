<script lang="ts">
	import SplashScreen from '#lib/components/SplashScreen.svelte';
	import { bridge } from '#lib/stores/bridge.svelte.js';
</script>

{#if bridge.restarting}
	<SplashScreen caption="Bridge wordt herstart…" label="Bridge wordt herstart" />
{/if}

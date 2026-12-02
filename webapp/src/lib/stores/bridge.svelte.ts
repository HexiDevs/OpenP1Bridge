import type { NodeHealth } from '#lib/types.js';

class BridgeStore {
	enabled = $state(true);
	failSafeEnabled = $state(true);
	wifiConnected = $state(true);
	wifiSsid = $state('ThuisNetwerk');
	wifiRssi = $state(-58);
	ipAddress = $state('192.168.1.42');
	mqttConnected = $state(true);
	mqttBroker = $state('192.168.1.10:1883');
	watchdogSec = $state(5);
	ledBrightness = $state(30);
	sunspecId = $state(2);
	baudRate = $state(115200);
	version = $state('1.0.0');

	history = $state<number[]>([
		-1120, -1380, -1650, -1490, -1910, -2140, -1780, -1620, -1950, -2080, -1740, -1840
	]);

	private tick = 0;
	private timer: ReturnType<typeof setInterval> | null = null;
	private consumers = 0;

	health = $derived<NodeHealth>(this.enabled ? 'ok' : 'off');
	latestPower = $derived(this.history[this.history.length - 1] ?? 0);

	toggle() {
		this.enabled = !this.enabled;
	}

	retain(): () => void {
		this.consumers += 1;
		if (!this.timer) {
			this.timer = setInterval(() => {
				this.tick += 1;
				if (this.enabled) {
					const wave = Math.round(
						Math.sin(this.tick * 0.7) * 260 + Math.cos(this.tick * 0.35) * 140
					);
					const next = Math.min(-200, Math.max(-2800, -1780 + wave));
					this.history = [...this.history.slice(1), next];
				} else {
					this.history = [...this.history.slice(1), 310];
				}
			}, 1800);
		}

		return () => {
			this.consumers = Math.max(0, this.consumers - 1);
			if (this.consumers === 0 && this.timer) {
				clearInterval(this.timer);
				this.timer = null;
			}
		};
	}
}

export const bridge = new BridgeStore();

export function formatWatts(watts: number): string {
	const sign = watts > 0 ? '+' : '';
	return `${sign}${watts.toLocaleString('nl-NL')} W`;
}

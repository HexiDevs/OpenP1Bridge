import type { BridgeStatus, IpMode, NodeHealth, P1Source, SettingsState } from '#lib/types.js';
import { bridgeClient } from '#lib/ws.js';

export interface EditableSettings {
	name: string;
	hostname: string;
	wifiSsid: string;
	wifiPassword: string;
	apMode: boolean;
	apSsid: string;
	apPassword: string;
	ipMode: IpMode;
	ipAddress: string;
	mqttBroker: string;
	watchdogSec: number;
	ledBrightness: number;
	sunspecId: number;
	baudRate: number;
	p1Source: P1Source;
	p1Topic: string;
}

class BridgeStore {
	enabled = $state(true);
	/** Live WebSocket connection to the firmware `/ws` endpoint. */
	connected = $state(false);
	/** True while the device is rebooting (shows the restart overlay). */
	restarting = $state(false);
	failSafeEnabled = $state(true);
	wifiConnected = $state(false);
	/** True when the firmware is currently running its (fallback) access point. */
	wifiApMode = $state(false);
	wifiSsid = $state('');
	/** The device's actual current IP from the `status` push (DHCP or static). */
	wifiIp = $state('');
	wifiPassword = $state('');
	apMode = $state(false);
	apSsid = $state('');
	apPassword = $state('');
	wifiRssi = $state(0);
	/** Milliseconds since boot, kept fresh by the periodic `status` push. */
	uptimeMs = $state(0);
	ipMode = $state<IpMode>('dhcp');
	ipAddress = $state('192.168.1.42');
	mqttConnected = $state(true);
	mqttBroker = $state('192.168.1.10:1883');
	watchdogSec = $state(5);
	ledBrightness = $state(30);
	sunspecId = $state(2);
	baudRate = $state(115200);
	version = $state('0.0.0');

	name = $state('OpenP1Bridge');
	hostname = $state('openp1bridge');
	p1Source = $state<P1Source>('onboard');
	p1Topic = $state('esphome/p1/sensor/power/state');

	/** Nog niet toegepaste wijzigingen; worden pas actief na een herstart. */
	pending = $state<Partial<EditableSettings>>({});
	hasPendingChanges = $derived(Object.keys(this.pending).length > 0);

	history = $state<number[]>([
		-1120, -1380, -1650, -1490, -1910, -2140, -1780, -1620, -1950, -2080, -1740, -1840
	]);

	// Gasverbruik per uur (m³) — mockdata voor de statuspagina.
	gasHistory = $state<number[]>([
		0.42, 0.38, 0.51, 0.47, 0.62, 0.58, 0.71, 0.66, 0.54, 0.49, 0.45, 0.4
	]);

	private tick = 0;
	private timer: ReturnType<typeof setInterval> | null = null;
	private consumers = 0;
	private restartTimer: ReturnType<typeof setTimeout> | null = null;

	health = $derived<NodeHealth>(this.enabled ? 'ok' : 'off');
	latestPower = $derived(this.history[this.history.length - 1] ?? 0);

	init(): void {
		if (typeof window === 'undefined') return;
		this.connectToBridge();
	}

	update(patch: Partial<EditableSettings>): void {
		this.pending = { ...this.pending, ...patch };
		// Stage the patch on the device; it is only persisted on restart.
		void bridgeClient.call('set_settings', patch).catch(() => {});
	}

	/** Sla de wachtende wijzigingen op in de bridge en herstart het apparaat. */
	restart(): void {
		if (this.restarting) return;

		this.restarting = true;
		if (this.restartTimer) clearTimeout(this.restartTimer);
		// Safety net: never leave the overlay up forever.
		this.restartTimer = setTimeout(() => {
			this.restarting = false;
			this.restartTimer = null;
		}, 90_000);

		// The device commits settings to NVS, replies, then reboots. The reply
		// may be lost when it drops the socket, so failures are expected here.
		void bridgeClient.call('restart').catch(() => {});
	}

	private connectToBridge(): void {
		bridgeClient.onConnection((state) => {
			this.connected = state === 'open';
			if (state === 'open') {
				// Reconnected after a restart: the reboot is done.
				this.clearRestart();
				void this.hydrate();
			}
		});
		bridgeClient.on('settings', (params) => {
			this.applyState(params as SettingsState);
		});
		// The firmware pushes a `status` notification periodically and once on
		// connect, so the UI does not have to poll get_status.
		bridgeClient.on('status', (params) => {
			this.applyStatus(params as BridgeStatus);
		});
		bridgeClient.connect();
	}

	private clearRestart(): void {
		if (this.restartTimer) {
			clearTimeout(this.restartTimer);
			this.restartTimer = null;
		}
		this.restarting = false;
	}

	private async hydrate(): Promise<void> {
		try {
			const settings = await bridgeClient.call<SettingsState>('get_settings');
			this.applyState(settings);
			const status = await bridgeClient.call<BridgeStatus>('get_status');
			this.applyStatus(status);
		} catch {
			// Device not reachable yet; keep the current state.
		}
	}

	/** Apply a status payload from either get_status or the periodic push. */
	private applyStatus(status: BridgeStatus): void {
		if (!status || typeof status !== 'object') return;
		this.version = status.version;
		this.uptimeMs = status.uptime_ms;
		this.wifiConnected = status.wifi.connected;
		this.wifiApMode = status.wifi.ap_mode;
		if (status.wifi.ssid) this.wifiSsid = status.wifi.ssid;
		if (status.wifi.ip && status.wifi.ip !== '0.0.0.0') this.wifiIp = status.wifi.ip;
		this.wifiRssi = status.wifi.rssi;
		this.ledBrightness = status.led.brightness;
	}

	private applyState(state: SettingsState): void {
		if (!state || typeof state !== 'object') return;
		this.apply((state.active ?? {}) as Partial<EditableSettings>);
		this.pending = (state.pending ?? {}) as Partial<EditableSettings>;
	}

	private apply(patch: Partial<EditableSettings>): void {
		if (typeof patch.name === 'string') this.name = patch.name;
		if (typeof patch.hostname === 'string') this.hostname = patch.hostname;
		if (typeof patch.wifiSsid === 'string') this.wifiSsid = patch.wifiSsid;
		if (typeof patch.wifiPassword === 'string') this.wifiPassword = patch.wifiPassword;
		if (typeof patch.apMode === 'boolean') this.apMode = patch.apMode;
		if (typeof patch.apSsid === 'string') this.apSsid = patch.apSsid;
		if (typeof patch.apPassword === 'string') this.apPassword = patch.apPassword;
		if (patch.ipMode === 'dhcp' || patch.ipMode === 'static') this.ipMode = patch.ipMode;
		if (typeof patch.ipAddress === 'string') this.ipAddress = patch.ipAddress;
		if (typeof patch.mqttBroker === 'string') this.mqttBroker = patch.mqttBroker;
		if (typeof patch.watchdogSec === 'number') this.watchdogSec = patch.watchdogSec;
		if (typeof patch.ledBrightness === 'number') this.ledBrightness = patch.ledBrightness;
		if (typeof patch.sunspecId === 'number') this.sunspecId = patch.sunspecId;
		if (typeof patch.baudRate === 'number') this.baudRate = patch.baudRate;
		if (patch.p1Source === 'onboard' || patch.p1Source === 'external') {
			this.p1Source = patch.p1Source;
		}
		if (typeof patch.p1Topic === 'string') this.p1Topic = patch.p1Topic;
	}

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

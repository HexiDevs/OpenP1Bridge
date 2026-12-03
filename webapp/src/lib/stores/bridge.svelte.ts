import type { BridgeStatus, IpMode, NodeHealth, P1Source, SettingsState } from '#lib/types.js';
import { bridgeClient } from '#lib/ws.js';

const STORAGE_KEY = 'openp1bridge-settings';
const PENDING_KEY = 'openp1bridge-pending';

export interface EditableSettings {
	name: string;
	hostname: string;
	wifiSsid: string;
	wifiPassword: string;
	apMode: boolean;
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
	failSafeEnabled = $state(true);
	wifiConnected = $state(true);
	wifiSsid = $state('ThuisNetwerk');
	wifiPassword = $state('');
	apMode = $state(false);
	wifiRssi = $state(-58);
	ipMode = $state<IpMode>('dhcp');
	ipAddress = $state('192.168.1.42');
	mqttConnected = $state(true);
	mqttBroker = $state('192.168.1.10:1883');
	watchdogSec = $state(5);
	ledBrightness = $state(30);
	sunspecId = $state(2);
	baudRate = $state(115200);
	version = $state('1.0.0');

	name = $state('OpenP1Bridge');
	hostname = $state('openp1bridge.local');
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

	health = $derived<NodeHealth>(this.enabled ? 'ok' : 'off');
	latestPower = $derived(this.history[this.history.length - 1] ?? 0);

	init(): void {
		if (typeof window === 'undefined') return;

		let raw: string | null = null;
		try {
			raw = localStorage.getItem(STORAGE_KEY);
		} catch {
			// Storage kan geblokkeerd zijn (bijv. privémodus).
		}
		if (raw) {
			try {
				this.apply(JSON.parse(raw) as Partial<EditableSettings>);
			} catch {
				// Ongeldige opgeslagen waarden negeren.
			}
		}

		let pendingRaw: string | null = null;
		try {
			pendingRaw = localStorage.getItem(PENDING_KEY);
		} catch {
			// Storage kan geblokkeerd zijn.
		}
		if (pendingRaw) {
			try {
				this.pending = JSON.parse(pendingRaw) as Partial<EditableSettings>;
			} catch {
				// Ongeldige wachtende waarden negeren.
			}
		}

		this.connectToBridge();
	}

	update(patch: Partial<EditableSettings>): void {
		this.pending = { ...this.pending, ...patch };
		this.persist();
		// Stage the patch on the device; it is only persisted on restart.
		void bridgeClient.call('set_settings', patch).catch(() => {});
	}

	/** Pas alle wachtende wijzigingen toe (na een herstart). */
	restart(): void {
		this.apply(this.pending);
		this.pending = {};
		this.persist();
		// The device commits settings to NVS and reboots.
		void bridgeClient.call('restart').catch(() => {});
	}

	private connectToBridge(): void {
		bridgeClient.onConnection((state) => {
			this.connected = state === 'open';
			if (state === 'open') void this.hydrate();
		});
		bridgeClient.on('settings', (params) => {
			this.applyState(params as SettingsState);
		});
		bridgeClient.connect();
	}

	private async hydrate(): Promise<void> {
		try {
			const settings = await bridgeClient.call<SettingsState>('get_settings');
			this.applyState(settings);
			const status = await bridgeClient.call<BridgeStatus>('get_status');
			this.version = status.version;
			this.wifiConnected = status.wifi.connected;
			if (status.wifi.ssid) this.wifiSsid = status.wifi.ssid;
			this.wifiRssi = status.wifi.rssi;
			this.ledBrightness = status.led.brightness;
		} catch {
			// Device not reachable yet; keep the local/mock state.
		}
	}

	private applyState(state: SettingsState): void {
		if (!state || typeof state !== 'object') return;
		this.apply((state.active ?? {}) as Partial<EditableSettings>);
		this.pending = (state.pending ?? {}) as Partial<EditableSettings>;
		this.persist();
	}

	private apply(patch: Partial<EditableSettings>): void {
		if (typeof patch.name === 'string') this.name = patch.name;
		if (typeof patch.hostname === 'string') this.hostname = patch.hostname;
		if (typeof patch.wifiSsid === 'string') this.wifiSsid = patch.wifiSsid;
		if (typeof patch.wifiPassword === 'string') this.wifiPassword = patch.wifiPassword;
		if (typeof patch.apMode === 'boolean') this.apMode = patch.apMode;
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

	private persist(): void {
		if (typeof window === 'undefined') return;

		const snapshot: EditableSettings = {
			name: this.name,
			hostname: this.hostname,
			wifiSsid: this.wifiSsid,
			wifiPassword: this.wifiPassword,
			apMode: this.apMode,
			ipMode: this.ipMode,
			ipAddress: this.ipAddress,
			mqttBroker: this.mqttBroker,
			watchdogSec: this.watchdogSec,
			ledBrightness: this.ledBrightness,
			sunspecId: this.sunspecId,
			baudRate: this.baudRate,
			p1Source: this.p1Source,
			p1Topic: this.p1Topic
		};

		try {
			localStorage.setItem(STORAGE_KEY, JSON.stringify(snapshot));
		} catch {
			// Negeer opslagfouten.
		}

		try {
			if (Object.keys(this.pending).length > 0) {
				localStorage.setItem(PENDING_KEY, JSON.stringify(this.pending));
			} else {
				localStorage.removeItem(PENDING_KEY);
			}
		} catch {
			// Negeer opslagfouten.
		}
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

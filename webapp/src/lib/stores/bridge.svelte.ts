import type {
	BridgeStatus,
	EspnowStatus,
	HardwareInfo,
	IpMode,
	NodeHealth,
	P1Data,
	P1Source,
	P1SourceInfo,
	PinStatus,
	PowerInput,
	SettingsState,
	UnlockResult
} from '#lib/types.js';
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
	mqttEnabled: boolean;
	mqttBroker: string;
	mqttUsername: string;
	mqttPassword: string;
	mqttBaseTopic: string;
	mqttHomeAssistant: boolean;
	watchdogSec: number;
	ledBrightness: number;
	sunspecId: number;
	baudRate: number;
	espnowLr: boolean;
	p1Source: P1Source;
	p1Host: string;
	p1Token: string;
	p1PowerEntity: string;
	p1GasEntity: string;
	p1EnergyImportEntity: string;
	p1EnergyExportEntity: string;
	p1PowerTopic: string;
	p1GasTopic: string;
	p1EnergyImportTopic: string;
	p1EnergyExportTopic: string;
}

const EMPTY_P1: P1Data = {
	valid: false,
	power_w: 0,
	energy_import_kwh: 0,
	energy_export_kwh: 0,
	gas_m3: 0,
	voltage_v: 0,
	current_a: 0,
	last_update_ms: 0,
	source: ''
};

const EMPTY_POWER_INPUT: PowerInput = {
	valid: false,
	source: 'unknown',
	usb_present: false,
	usb_voltage_mv: 0
};

// The firmware keeps the trend buffers on-device: power over the last ~20 s and
// gas (relative to the window start) over the last ~10 min. These constants are
// only used as a fallback for older firmware that does not send the buffers.
const HISTORY_MAX = 20;
const GAS_MAX = 20;
const GAS_SAMPLE_MS = 30_000;

/** A single trend sample: timestamp (ms) and value. */
export interface TrendPoint {
	t: number;
	v: number;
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
	mqttEnabled = $state(false);
	mqttConnected = $state(false);
	/** Effective bridge state reported by the firmware ("running"/"disabled"/"p1Error"). */
	mqttState = $state('');
	mqttLastError = $state('');
	mqttBroker = $state('192.168.1.10:1883');
	mqttUsername = $state('');
	mqttPassword = $state('');
	mqttBaseTopic = $state('p1bridge');
	mqttHomeAssistant = $state(true);
	watchdogSec = $state(5);
	ledBrightness = $state(30);
	/** UI-only gate for the low-level settings. Persisted in localStorage. */
	advancedUnlocked = $state(false);
	sunspecId = $state(2);
	baudRate = $state(115200);
	espnowLr = $state(false);
	version = $state('0.0.0');

	/** True while the device demands the passcode before serving any data. */
	locked = $state(false);
	/** Whether a UI passcode is configured on the device. */
	pinEnabled = $state(false);
	/** Remaining seconds of the wrong-passcode lockout, 0 when not locked out. */
	pinLockoutSeconds = $state(0);
	/** Error text shown on the lock screen. */
	unlockError = $state<string | null>(null);
	/** True while an unlock request is in flight. */
	unlocking = $state(false);
	/** Passcode kept in memory only, to re-unlock silently after a reconnect. */
	private rememberedPin: string | null = null;
	private lockoutTimer: ReturnType<typeof setInterval> | null = null;

	name = $state('OpenP1Bridge');
	hostname = $state('openp1bridge');
	p1Source = $state<P1Source>('local');
	p1Host = $state('');
	p1Token = $state('');
	p1PowerEntity = $state('sensor.p1_power');
	p1GasEntity = $state('sensor.p1_gas');
	p1EnergyImportEntity = $state('');
	p1EnergyExportEntity = $state('');
	p1PowerTopic = $state('esphome/p1/sensor/power/state');
	p1GasTopic = $state('');
	p1EnergyImportTopic = $state('');
	p1EnergyExportTopic = $state('');

	/** Source plugins advertised by the firmware (`get_p1_sources`). */
	p1Sources = $state<P1SourceInfo[]>([]);

	/** Static board facts from the firmware (`get_hardware`), fetched on connect. */
	hardware = $state<HardwareInfo | null>(null);

	/** Current power input reported by the firmware (USB-C vs P1/external). */
	powerInput = $state<PowerInput>({ ...EMPTY_POWER_INPUT });

	/** Detached ESP-NOW link diagnostics, when reported by the firmware. */
	espnow = $state<EspnowStatus | null>(null);

	/** Latest live P1 reading pushed by the firmware. */
	p1 = $state<P1Data>({ ...EMPTY_P1 });

	/** Rolling power samples (W) for the dashboard chart. */
	history = $state<TrendPoint[]>([]);
	/** Rolling gas trend (m³, relative to the window start) for the chart. */
	gasHistory = $state<TrendPoint[]>([]);

	private lastGasSampleMs = 0;
	private initialized = false;

	/** Nog niet toegepaste wijzigingen; worden pas actief na een herstart. */
	pending = $state<Partial<EditableSettings>>({});
	hasPendingChanges = $derived(Object.keys(this.pending).length > 0);

	private restartTimer: ReturnType<typeof setTimeout> | null = null;

	/** OTA upload state (firmware + LittleFS in one file). */
	otaUploading = $state(false);
	/** Upload progress 0..1, or -1 while the device is flashing. */
	otaProgress = $state(0);
	otaError = $state<string | null>(null);

	/** Live log lines streamed from the firmware (`log` notifications). */
	liveLogs = $state<string[]>([]);

	health = $derived<NodeHealth>(this.enabled ? 'ok' : 'off');
	latestPower = $derived(this.p1.power_w);
	latestGas = $derived(this.p1.gas_m3);
	/** True when the active source has produced at least one valid reading. */
	p1Valid = $derived(this.p1.valid);

	init(): void {
		if (typeof window === 'undefined') return;
		// Idempotent: the layout may mount more than once (navigation, HMR), and
		// re-running this would register duplicate handlers and open extra
		// WebSocket connections.
		if (this.initialized) return;
		this.initialized = true;
		this.restoreAdvanced();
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

		this.beginRestart();

		// The device commits settings to NVS, replies, then reboots. The reply
		// may be lost when it drops the socket, so failures are expected here.
		void bridgeClient.call('restart').catch(() => {});
	}

	/** Show the restart overlay and arm the safety timer. */
	private beginRestart(): void {
		this.restarting = true;
		if (this.restartTimer) clearTimeout(this.restartTimer);
		// Safety net: never leave the overlay up forever.
		this.restartTimer = setTimeout(() => {
			this.restarting = false;
			this.restartTimer = null;
		}, 90_000);
	}

	/**
	 * Unlock the UI with a passcode. On success the session is remembered so a
	 * later reconnect (device reboot, Wi-Fi blip) re-unlocks without prompting.
	 */
	async unlock(pin: string): Promise<boolean> {
		if (this.unlocking) return false;
		this.unlocking = true;
		this.unlockError = null;
		try {
			const result = await bridgeClient.call<UnlockResult>('unlock', { pin });
			if (result?.unlocked) {
				this.locked = false;
				this.rememberedPin = pin;
				this.setLockout(0);
				await this.hydrate();
				return true;
			}
			this.rememberedPin = null;
			if (result?.reason === 'locked_out') {
				this.setLockout(result.retry_after_s ?? 60);
			} else {
				this.unlockError =
					result?.attempts_left != null
						? `Onjuiste code. Nog ${result.attempts_left} pogingen.`
						: 'Onjuiste code.';
			}
			return false;
		} catch {
			this.unlockError = 'Geen verbinding met de bridge.';
			return false;
		} finally {
			this.unlocking = false;
		}
	}

	/** Try the remembered passcode after a reconnect, without prompting. */
	private autoUnlock(): void {
		const pin = this.rememberedPin;
		if (!pin || this.unlocking || this.pinLockoutSeconds > 0) return;
		void this.unlock(pin);
	}

	/** "Forgot passcode": wipe all user data and reboot. */
	factoryReset(): void {
		this.rememberedPin = null;
		this.beginRestart();
		void bridgeClient.call('reset_pin').catch(() => {});
	}

	/** Refresh whether a UI passcode is configured on the device. */
	async refreshPinStatus(): Promise<void> {
		try {
			const pin = await bridgeClient.call<PinStatus>('get_pin_status');
			this.pinEnabled = pin?.enabled ?? false;
		} catch {
			// Keep the current value on a transient failure.
		}
	}

	/** Enable or change the passcode. */
	async setPin(pin: string): Promise<boolean> {
		try {
			const result = await bridgeClient.call<PinStatus>('set_pin', { pin });
			this.pinEnabled = result?.enabled ?? true;
			return true;
		} catch {
			return false;
		}
	}

	/** Disable the passcode. */
	async disablePin(): Promise<boolean> {
		try {
			const result = await bridgeClient.call<PinStatus>('set_pin', { enabled: false });
			this.pinEnabled = result?.enabled ?? false;
			return true;
		} catch {
			return false;
		}
	}

	private setLockout(seconds: number): void {
		this.pinLockoutSeconds = Math.max(0, Math.ceil(seconds));
		if (this.lockoutTimer) {
			clearInterval(this.lockoutTimer);
			this.lockoutTimer = null;
		}
		if (this.pinLockoutSeconds <= 0) return;
		this.lockoutTimer = setInterval(() => {
			this.pinLockoutSeconds = Math.max(0, this.pinLockoutSeconds - 1);
			if (this.pinLockoutSeconds <= 0 && this.lockoutTimer) {
				clearInterval(this.lockoutTimer);
				this.lockoutTimer = null;
			}
		}, 1000);
	}

	/** Fetch the recent firmware log lines (oldest first). */
	async getLogs(): Promise<string[]> {
		const logs = await bridgeClient.call<string[] | { logs: string[] }>('get_logs');
		return Array.isArray(logs) ? logs : (logs.logs ?? []);
	}

	/** Enable or disable live log streaming on the device (global switch). */
	setLogsLive(enabled: boolean): void {
		void bridgeClient.call('set_logs_live', { enabled }).catch(() => {});
	}

	/**
	 * Upload a combined OTA image (firmware + LittleFS) to the device.
	 *
	 * The device writes the app to the inactive OTA slot and the filesystem to
	 * the storage partition, then reboots into the new firmware. Progress is
	 * reported over the upload; once the device starts flashing it reboots and
	 * the restart overlay takes over.
	 */
	uploadOta(file: File): void {
		if (this.otaUploading) return;

		this.otaUploading = true;
		this.otaProgress = 0;
		this.otaError = null;

		const xhr = new XMLHttpRequest();
		xhr.open('POST', '/api/ota');
		xhr.setRequestHeader('Content-Type', 'application/octet-stream');

		xhr.upload.onprogress = (event) => {
			if (event.lengthComputable) {
				this.otaProgress = event.loaded / event.total;
			}
		};

		xhr.onload = () => {
			if (xhr.status >= 200 && xhr.status < 300) {
				// The device accepted the image and is rebooting into it.
				this.otaProgress = 1;
				this.restarting = true;
				if (this.restartTimer) clearTimeout(this.restartTimer);
				this.restartTimer = setTimeout(() => {
					this.restarting = false;
					this.restartTimer = null;
				}, 90_000);
			} else {
				this.otaError = this.parseOtaError(xhr.responseText) ?? `Upload mislukt (${xhr.status})`;
			}
			this.otaUploading = false;
		};

		xhr.onerror = () => {
			this.otaError = 'Verbinding verbroken tijdens upload';
			this.otaUploading = false;
		};

		xhr.send(file);
	}

	private parseOtaError(body: string): string | null {
		try {
			const parsed = JSON.parse(body) as { message?: string };
			return parsed.message ?? null;
		} catch {
			return null;
		}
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
		// The firmware tells a fresh socket that a passcode is required; it then
		// refuses all other traffic until `unlock` succeeds.
		bridgeClient.on('lock', (params) => {
			const locked = (params as { locked?: boolean } | undefined)?.locked === true;
			this.locked = locked;
			if (locked) {
				this.autoUnlock();
			}
		});
		// Live P1 readings are pushed about once a second.
		bridgeClient.on('p1', (params) => {
			this.applyP1(params as P1Data);
		});
		// New firmware log lines are streamed as they happen.
		bridgeClient.on('log', (params) => {
			const lines = Array.isArray(params) ? (params as string[]) : [];
			if (lines.length === 0) return;
			// Keep the last 500 lines to bound memory.
			this.liveLogs = [...this.liveLogs, ...lines].slice(-500);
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
			const sources = await bridgeClient.call<{ sources: P1SourceInfo[] } | P1SourceInfo[]>(
				'get_p1_sources'
			);
			this.p1Sources = Array.isArray(sources) ? sources : (sources.sources ?? []);
			// Older firmware does not implement `get_hardware`; leave the
			// technical block empty rather than showing guessed values.
			this.hardware = await bridgeClient.call<HardwareInfo>('get_hardware');
			// Passcode state is served separately (it never rides along in the
			// settings blob).
			await this.refreshPinStatus();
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
		// In AP mode `wifi.ssid` is the AP name, not the saved station SSID.
		// Don't let it overwrite the configured network in the settings form.
		if (status.wifi.ssid && !status.wifi.ap_mode) this.wifiSsid = status.wifi.ssid;
		if (status.wifi.ip && status.wifi.ip !== '0.0.0.0') this.wifiIp = status.wifi.ip;
		this.wifiRssi = status.wifi.rssi;
		this.ledBrightness = status.led.brightness;
		this.espnow = status.espnow ?? null;
		if (status.mqtt) {
			this.mqttConnected = status.mqtt.connected;
			this.mqttState = status.mqtt.state;
			this.mqttLastError = status.mqtt.last_error;
		}
		if (typeof status.activated === 'boolean') this.enabled = status.activated;
		if (status.power_input) {
			this.powerInput = { ...EMPTY_POWER_INPUT, ...status.power_input };
		}
		if (status.p1) this.applyP1(status.p1);
	}

	/** Apply a live P1 reading and refresh the trend buffers. */
	private applyP1(p1: P1Data): void {
		if (!p1 || typeof p1 !== 'object') return;
		this.p1 = p1;
		if (!p1.valid) return;

		// Prefer the device-side buffers; fall back to accumulating locally for
		// firmware that predates them.
		if (Array.isArray(p1.power_history)) {
			this.history = p1.power_history.map(([t, v]) => ({ t, v }));
		} else {
			const now = Date.now();
			this.history = [...this.history.slice(-(HISTORY_MAX - 1)), { t: now, v: p1.power_w }];
		}

		if (Array.isArray(p1.gas_history)) {
			this.gasHistory = p1.gas_history.map(([t, v]) => ({ t, v }));
		} else {
			const now = Date.now();
			if (this.lastGasSampleMs === 0 || now - this.lastGasSampleMs >= GAS_SAMPLE_MS) {
				this.lastGasSampleMs = now;
				this.gasHistory = [...this.gasHistory.slice(-(GAS_MAX - 1)), { t: now, v: p1.gas_m3 }];
			}
		}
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
		if (typeof patch.mqttEnabled === 'boolean') this.mqttEnabled = patch.mqttEnabled;
		if (typeof patch.mqttUsername === 'string') this.mqttUsername = patch.mqttUsername;
		if (typeof patch.mqttPassword === 'string') this.mqttPassword = patch.mqttPassword;
		if (typeof patch.mqttBaseTopic === 'string') this.mqttBaseTopic = patch.mqttBaseTopic;
		if (typeof patch.mqttHomeAssistant === 'boolean') {
			this.mqttHomeAssistant = patch.mqttHomeAssistant;
		}
		if (typeof patch.watchdogSec === 'number') this.watchdogSec = patch.watchdogSec;
		if (typeof patch.ledBrightness === 'number') this.ledBrightness = patch.ledBrightness;
		if (typeof patch.sunspecId === 'number') this.sunspecId = patch.sunspecId;
		if (typeof patch.baudRate === 'number') this.baudRate = patch.baudRate;
		if (typeof patch.espnowLr === 'boolean') this.espnowLr = patch.espnowLr;
		if (
			patch.p1Source === 'local' ||
			patch.p1Source === 'esphome' ||
			patch.p1Source === 'homewizard' ||
			patch.p1Source === 'homeassistant' ||
			patch.p1Source === 'espnow'
		) {
			this.p1Source = patch.p1Source;
		}
		if (typeof patch.p1Host === 'string') this.p1Host = patch.p1Host;
		if (typeof patch.p1Token === 'string') this.p1Token = patch.p1Token;
		if (typeof patch.p1PowerEntity === 'string') this.p1PowerEntity = patch.p1PowerEntity;
		if (typeof patch.p1GasEntity === 'string') this.p1GasEntity = patch.p1GasEntity;
		if (typeof patch.p1EnergyImportEntity === 'string') {
			this.p1EnergyImportEntity = patch.p1EnergyImportEntity;
		}
		if (typeof patch.p1EnergyExportEntity === 'string') {
			this.p1EnergyExportEntity = patch.p1EnergyExportEntity;
		}
		if (typeof patch.p1PowerTopic === 'string') this.p1PowerTopic = patch.p1PowerTopic;
		if (typeof patch.p1GasTopic === 'string') this.p1GasTopic = patch.p1GasTopic;
		if (typeof patch.p1EnergyImportTopic === 'string') {
			this.p1EnergyImportTopic = patch.p1EnergyImportTopic;
		}
		if (typeof patch.p1EnergyExportTopic === 'string') {
			this.p1EnergyExportTopic = patch.p1EnergyExportTopic;
		}
	}

	/** Restore the advanced-settings state from localStorage. */
	restoreAdvanced(): void {
		if (typeof localStorage === 'undefined') return;
		this.advancedUnlocked = localStorage.getItem('openp1bridge.advanced') === '1';
	}

	/** Webapp-only gate: showing the advanced sections is enough. */
	unlockAdvanced(): void {
		this.advancedUnlocked = true;
		if (typeof localStorage !== 'undefined') {
			localStorage.setItem('openp1bridge.advanced', '1');
		}
	}

	lockAdvanced(): void {
		this.advancedUnlocked = false;
		if (typeof localStorage !== 'undefined') {
			localStorage.removeItem('openp1bridge.advanced');
		}
	}

	async startEspnowPairing(): Promise<boolean> {
		try {
			await bridgeClient.call('espnow_start_pairing');
			return true;
		} catch {
			return false;
		}
	}

	async clearEspnowPairing(): Promise<boolean> {
		try {
			await bridgeClient.call('espnow_clear_pairing');
			return true;
		} catch {
			return false;
		}
	}

	/** Enable or disable the bridge on the device (mirrored over MQTT). */
	setActivated(activated: boolean): void {
		this.enabled = activated;
		void bridgeClient.call('set_activated', { activated }).catch(() => {});
	}

	toggle() {
		this.setActivated(!this.enabled);
	}
}

export const bridge = new BridgeStore();

export function formatWatts(watts: number): string {
	const sign = watts > 0 ? '+' : '';
	return `${sign}${watts.toLocaleString('nl-NL')} W`;
}

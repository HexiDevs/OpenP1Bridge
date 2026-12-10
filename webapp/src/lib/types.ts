export type NodeHealth = 'ok' | 'warn' | 'error' | 'off';

export type NavTab = 'status' | 'apparaten' | 'instellingen';

export type P1Source = 'local' | 'esphome' | 'homewizard' | 'homeassistant' | 'espnow';

/** Inverter/brand profile the bridge emulates on RS485 (one firmware file each). */
export type SunSpecType = 'none' | 'solaredge' | 'growatt' | 'generic';

export type IpMode = 'dhcp' | 'static';

export interface P1SourceInfo {
	id: P1Source;
	label: string;
}

/** One SunSpec/meter emulation profile advertised by `get_sunspec_types`. */
export interface SunSpecTypeInfo {
	id: SunSpecType;
	label: string;
	protocol: string;
}

/** Live status of the SunSpec/meter emulation, from the `status` push. */
export interface SunSpecStatus {
	/** A profile is running (false when the type is "none"). */
	active: boolean;
	type: string;
	label: string;
	protocol: string;
	/** Modbus slave address, or 0 while automatic detection is waiting. */
	slave_id: number;
	/** True when the address is discovered from the first inverter request. */
	auto_id: boolean;
	/** Detected RS485 baud rate. */
	baud: number;
	/** Configured parity ("none" or "even"). */
	parity: string;
	/** "running" | "waiting" | "disabled" | "p1Error" | "idle". */
	state: string;
	/** Age of the last inverter request in ms, or -1 when none yet. */
	last_request_age_ms: number;
}

/** Live P1 reading pushed by the firmware (source-agnostic shape). */
export interface P1Data {
	valid: boolean;
	power_w: number;
	energy_import_kwh: number;
	energy_export_kwh: number;
	gas_m3: number;
	/** Per-phase values. */
	voltage_l1_v?: number;
	voltage_l2_v?: number;
	voltage_l3_v?: number;
	current_l1_a?: number;
	current_l2_a?: number;
	current_l3_a?: number;
	last_update_ms: number;
	source: string;
	/** Device-side trend buffers: `[t_ms, value]` pairs, oldest first. */
	power_history: [number, number][];
	/** Gas over the last ~10 min, relative to the start of the window. */
	gas_history: [number, number][];
}

/** Current power input detected by the firmware's USB-C sense divider. */
export type PowerInputSource = 'usb_c' | 'p1' | 'unknown';

export interface PowerInput {
	valid: boolean;
	source: PowerInputSource;
	usb_present: boolean;
	/** Reconstructed USB-C voltage in millivolts (ADC pin voltage x 2). */
	usb_voltage_mv: number;
}

export interface WifiNetwork {
	ssid: string;
	rssi: number;
	secure: boolean;
}

/** Two-way MQTT bridge link status. */
export interface MqttStatus {
	/** The mqttEnabled setting. */
	enabled: boolean;
	/** Broker connection is up. */
	connected: boolean;
	/** Bridge activation (from MQTT or the web UI). */
	activated: boolean;
	broker: string;
	base_topic: string;
	/** "running" | "disabled" | "p1Error". */
	state: string;
	last_error: string;
}

/** Detached ESP-NOW long-range link diagnostics. */
export interface EspnowStatus {
	mode: string;
	active: boolean;
	paired: boolean;
	pairing: boolean;
	role: string;
	peer: string;
	channel: number;
	rssi: number;
	tx_count: number;
	tx_fail: number;
	rx_count: number;
	last_rx_age_ms: number;
	last_tx_age_ms: number;
	last_tx_ok: boolean;
}

/** A P1 meter / Home Assistant instance found via mDNS discovery. */
export interface DiscoveredHost {
	name: string;
	host: string;
	ip: string;
	/** SRV record port (Home Assistant: usually 8123). */
	port?: number;
	/** Home Assistant's advertised base URL (from mDNS TXT), when present. */
	url?: string;
	type: 'homewizard' | 'homeassistant';
}

/** One selectable row in a discovery list (mDNS host or HA entity). */
export interface DiscoveredOption {
	/** Value written to the setting on selection. */
	value: string;
	/** Primary, human-readable label. */
	label: string;
	/** Secondary line (type, address, unit, …). */
	hint?: string;
}

/** The outcome of a discovery fetch, plus an optional notice to show. */
export interface DiscoveryResult {
	options: DiscoveredOption[];
	/** Amber notice shown above the list (e.g. "using pending settings"). */
	warning?: string | null;
}

/** A Home Assistant sensor offered by the `list_ha_entities` command. */
export interface HassEntity {
	entity_id: string;
	name: string;
	unit: string;
	device_class: string;
}

/** Reply shape for the firmware `list_ha_entities` command. */
export interface HassEntityResult {
	/** True when the pending (not yet applied) host/token were used. */
	using_pending: boolean;
	entities: HassEntity[];
	/** Set when the list could not be built. */
	error?: string;
}

export interface StatusNode {
	status: string;
	health: NodeHealth;
}

/** Reply shape for the firmware `get_settings` / `set_settings` commands. */
export interface SettingsState {
	active: Record<string, unknown>;
	pending: Record<string, unknown>;
	has_pending: boolean;
}

/** Reply shape for the `locked` command. */
export interface LockedResult {
	locked: boolean;
	/** -1 when a passcode may be tried now, else the seconds still to wait. */
	retry_s: number;
}

/** Reply shape for `unlock`. Always a result, never a JSON-RPC error. */
export interface UnlockResult {
	unlocked: boolean;
	reason?: 'wrong' | 'locked_out';
	attempts_left?: number;
	retry_after_s?: number;
}

/** One app partition as reported by the firmware `get_hardware` command. */
export interface HardwarePartition {
	label: string;
	size: number;
}

/** Static board facts reported by the firmware `get_hardware` command. */
export interface HardwareInfo {
	chip: string;
	cores: number;
	revision: number;
	/** Base MAC address, colon-separated. Absent on older firmware. */
	mac?: string;
	flash_mb: number;
	framework: string;
	partitions: HardwarePartition[];
	running_partition: string;
	storage: {
		label: string;
		type: string;
		size: number;
		used: number;
		total?: number;
	};
	led: {
		gpio: number;
		count: number;
	};
	p1: {
		uart: number;
		rx_gpio: number;
		baud: number;
		protocol: string;
	};
	rs485?: {
		enabled: boolean;
		uart?: number;
		tx_gpio?: number;
		rx_gpio?: number;
		con_gpio?: number;
		baud?: number;
		parity?: string;
	};
}

/** Reply shape for the firmware `get_status` command. */
export interface BridgeStatus {
	version: string;
	uptime_ms: number;
	wifi: {
		connected: boolean;
		ap_mode: boolean;
		ssid: string;
		ip: string;
		rssi: number;
	};
	led: {
		brightness: number;
	};
	espnow?: EspnowStatus;
	power_input?: PowerInput;
	p1: P1Data;
	mqtt?: MqttStatus;
	sunspec?: SunSpecStatus;
	/** Bridge activation state (MQTT + web UI). */
	activated?: boolean;
}

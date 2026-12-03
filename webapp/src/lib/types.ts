export type NodeHealth = 'ok' | 'warn' | 'error' | 'off';

export type NavTab = 'status' | 'apparaten' | 'instellingen';

export type P1Source = 'onboard' | 'external';

export type IpMode = 'dhcp' | 'static';

export interface WifiNetwork {
	ssid: string;
	rssi: number;
	secure: boolean;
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
}

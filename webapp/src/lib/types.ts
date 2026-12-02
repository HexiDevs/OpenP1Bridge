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

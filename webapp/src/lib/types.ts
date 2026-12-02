export type NodeHealth = 'ok' | 'warn' | 'error' | 'off';

export type NavTab = 'status' | 'apparaten' | 'instellingen';

export interface StatusNode {
	status: string;
	health: NodeHealth;
}

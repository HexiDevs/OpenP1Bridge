import { bridge } from '#lib/stores/bridge.svelte.js';
import { bridgeClient } from '#lib/ws.js';
import type { IpMode, P1Source, WifiNetwork } from '#lib/types.js';

export type SettingType = 'text' | 'number' | 'select';

export interface SettingOption {
	value: string;
	label: string;
}

export interface SettingDef {
	id: string;
	label: string;
	description: string;
	type: SettingType;
	unit?: string;
	placeholder?: string;
	required?: boolean;
	secret?: boolean;
	min?: number;
	max?: number;
	options?: SettingOption[];
	/** Huidige waarde als string, voor het formulier. */
	get: () => string;
	/** Optionele extra validatie; retourneert een foutmelding of null. */
	validate?: (raw: string) => string | null;
	/** Optionele netwerkscan voor velden zoals de Wi-Fi SSID. */
	scan?: () => Promise<WifiNetwork[]>;
	/** Sla de (gevalideerde) ruwe waarde op. */
	save: (raw: string) => void;
}

export const settings: Record<string, SettingDef> = {
	name: {
		id: 'name',
		label: 'Naam',
		description: 'De naam van dit apparaat, zoals die in de app en op het netwerk verschijnt.',
		type: 'text',
		required: true,
		placeholder: 'OpenP1Bridge',
		get: () => bridge.pending.name ?? bridge.name,
		save: (raw) => bridge.update({ name: raw.trim() })
	},
	hostname: {
		id: 'hostname',
		label: 'Hostnaam',
		description: 'De hostnaam waarop het apparaat in het lokale netwerk bereikbaar is.',
		type: 'text',
		required: true,
		placeholder: 'openp1bridge.local',
		get: () => bridge.pending.hostname ?? bridge.hostname,
		save: (raw) => bridge.update({ hostname: raw.trim() })
	},
	'wifi-ssid': {
		id: 'wifi-ssid',
		label: 'Netwerk (SSID)',
		description: 'De naam van het Wi-Fi-netwerk waarmee de bridge verbindt.',
		type: 'text',
		required: true,
		placeholder: 'ThuisNetwerk',
		get: () => bridge.pending.wifiSsid ?? bridge.wifiSsid,
		save: (raw) => bridge.update({ wifiSsid: raw.trim() }),
		scan: async () => {
			try {
				const result = await bridgeClient.call<{ networks: WifiNetwork[] }>('wifi_scan');
				// Collapse networks that share an SSID (mesh/repeater setups) to the
				// strongest signal. The list is rendered as a keyed each on the SSID,
				// so duplicate keys would otherwise throw.
				const bySsid = new Map<string, WifiNetwork>();
				for (const network of result.networks ?? []) {
					const existing = bySsid.get(network.ssid);
					if (!existing || network.rssi > existing.rssi) {
						bySsid.set(network.ssid, network);
					}
				}
				return [...bySsid.values()].sort((a, b) => b.rssi - a.rssi);
			} catch {
				// Device unreachable: show an empty list instead of fake data.
				return [];
			}
		}
	},
	'wifi-password': {
		id: 'wifi-password',
		label: 'Wi-Fi-wachtwoord',
		description: 'Het wachtwoord van het gekozen Wi-Fi-netwerk.',
		type: 'text',
		secret: true,
		placeholder: '••••••••',
		get: () => bridge.pending.wifiPassword ?? bridge.wifiPassword,
		save: (raw) => bridge.update({ wifiPassword: raw })
	},
	'ap-ssid': {
		id: 'ap-ssid',
		label: 'Access point-naam',
		description:
			'Naam van het Wi-Fi-netwerk dat de bridge uitzendt in access point-modus (bijv. bij de eerste installatie).',
		type: 'text',
		required: true,
		placeholder: 'OpenP1Bridge-1A2B',
		get: () => bridge.pending.apSsid ?? bridge.apSsid,
		save: (raw) => bridge.update({ apSsid: raw.trim() })
	},
	'ap-password': {
		id: 'ap-password',
		label: 'Access point-wachtwoord',
		description:
			'Optioneel wachtwoord voor het access point (minimaal 8 tekens). Laat leeg voor een open netwerk.',
		type: 'text',
		secret: true,
		placeholder: 'Open (geen wachtwoord)',
		validate: (raw) =>
			raw.length === 0 || raw.length >= 8
				? null
				: 'Minimaal 8 tekens, of laat leeg voor een open netwerk',
		get: () => bridge.pending.apPassword ?? bridge.apPassword,
		save: (raw) => bridge.update({ apPassword: raw })
	},
	'ip-mode': {
		id: 'ip-mode',
		label: 'IP-configuratie',
		description:
			'Kies of de bridge automatisch een IP-adres via DHCP krijgt of een vast adres gebruikt.',
		type: 'select',
		options: [
			{ value: 'dhcp', label: 'Automatisch (DHCP)' },
			{ value: 'static', label: 'Statisch' }
		],
		get: () => bridge.pending.ipMode ?? bridge.ipMode,
		save: (raw) => bridge.update({ ipMode: raw as IpMode })
	},
	'ip-address': {
		id: 'ip-address',
		label: 'IP-adres',
		description: 'Het vaste IP-adres van de bridge in het lokale netwerk.',
		type: 'text',
		required: true,
		placeholder: '192.168.1.42',
		get: () => bridge.pending.ipAddress ?? bridge.ipAddress,
		validate: (raw) => {
			const parts = raw.trim().split('.');
			const valid =
				parts.length === 4 && parts.every((part) => /^\d{1,3}$/.test(part) && Number(part) <= 255);
			return valid ? null : 'Voer een geldig IPv4-adres in';
		},
		save: (raw) => bridge.update({ ipAddress: raw.trim() })
	},
	'mqtt-broker': {
		id: 'mqtt-broker',
		label: 'MQTT-broker',
		description: 'Adres en poort van de MQTT-broker, bijvoorbeeld 192.168.1.10:1883.',
		type: 'text',
		required: true,
		placeholder: '192.168.1.10:1883',
		get: () => bridge.pending.mqttBroker ?? bridge.mqttBroker,
		save: (raw) => bridge.update({ mqttBroker: raw.trim() })
	},
	watchdog: {
		id: 'watchdog',
		label: 'P1 watchdog',
		description:
			'Zet teruglevering naar 0 W als er langer dan deze tijd geen geldig P1-telegram binnenkomt.',
		type: 'number',
		unit: 's',
		min: 1,
		max: 60,
		get: () => String(bridge.pending.watchdogSec ?? bridge.watchdogSec),
		save: (raw) => bridge.update({ watchdogSec: Number(raw) })
	},
	'led-brightness': {
		id: 'led-brightness',
		label: 'LED-helderheid',
		description: 'Helderheid van de status-LED op de behuizing.',
		type: 'number',
		min: 0,
		max: 255,
		get: () => String(bridge.pending.ledBrightness ?? bridge.ledBrightness),
		save: (raw) => bridge.update({ ledBrightness: Number(raw) })
	},
	'sunspec-id': {
		id: 'sunspec-id',
		label: 'SunSpec ID',
		description: 'Modbus-adres waarop de omvormer de nagebootste meter verwacht.',
		type: 'number',
		min: 1,
		max: 247,
		get: () => String(bridge.pending.sunspecId ?? bridge.sunspecId),
		save: (raw) => bridge.update({ sunspecId: Number(raw) })
	},
	baudrate: {
		id: 'baudrate',
		label: 'P1 baudrate',
		description: 'Snelheid van de bedrade P1-verbinding (DSMR).',
		type: 'select',
		options: [
			{ value: '9600', label: '9600 baud' },
			{ value: '115200', label: '115200 baud' }
		],
		get: () => String(bridge.pending.baudRate ?? bridge.baudRate),
		save: (raw) => bridge.update({ baudRate: Number(raw) })
	},
	'p1-source': {
		id: 'p1-source',
		label: 'P1-bron',
		description:
			'Kies of de bridge de ingebouwde P1-aansluiting gebruikt of een externe meter via MQTT.',
		type: 'select',
		options: [
			{ value: 'onboard', label: 'Ingebouwd (bedraad)' },
			{ value: 'external', label: 'Extern (ESPHome / MQTT)' }
		],
		get: () => bridge.pending.p1Source ?? bridge.p1Source,
		save: (raw) => bridge.update({ p1Source: raw as P1Source })
	},
	'p1-topic': {
		id: 'p1-topic',
		label: 'P1-topic',
		description:
			'MQTT-topic waarop de externe meter het actuele vermogen publiceert, bijvoorbeeld esphome/p1/sensor/power/state.',
		type: 'text',
		required: true,
		placeholder: 'esphome/p1/sensor/power/state',
		get: () => bridge.pending.p1Topic ?? bridge.p1Topic,
		save: (raw) => bridge.update({ p1Topic: raw.trim() })
	}
};

export const settingIds = Object.keys(settings);

/** Weergavewaarde voor de instellingenlijst. */
export function settingValue(id: string): string {
	const def = settings[id];
	if (!def) return '';

	const raw = def.get();
	if (def.type === 'select') {
		return def.options?.find((option) => option.value === raw)?.label ?? raw;
	}
	return def.unit ? `${raw} ${def.unit}` : raw;
}

import { bridge } from '#lib/stores/bridge.svelte.js';
import { locale } from '#lib/stores/locale.svelte.js';
import { bridgeClient } from '#lib/ws.js';
import type {
	DiscoveredHost,
	DiscoveredOption,
	DiscoveryResult,
	HassEntity,
	HassEntityResult,
	IpMode,
	P1Source,
	SunSpecType,
	WifiNetwork
} from '#lib/types.js';

export type SettingType = 'text' | 'number' | 'select';

export interface SettingOption {
	value: string;
	label: string;
	/** Only shown when the advanced settings are unlocked. */
	advanced?: boolean;
}

export interface SettingDef {
	id: string;
	label: string;
	description: string;
	type: SettingType;
	unit?: string;
	placeholder?: string;
	/** Label shown in the overview when the stored value is empty. */
	emptyLabel?: string;
	required?: boolean;
	secret?: boolean;
	/** Only shown/editable when the advanced settings are unlocked. */
	advanced?: boolean;
	min?: number;
	max?: number;
	options?: SettingOption[];
	/** Huidige waarde als string, voor het formulier. */
	get: () => string;
	/** Voor geheime velden: of het apparaat al een waarde heeft opgeslagen. */
	isSet?: () => boolean;
	/** Optionele extra validatie; retourneert een foutmelding of null. */
	validate?: (raw: string) => string | null;
	/** Optionele netwerkscan voor velden zoals de Wi-Fi SSID. */
	scan?: () => Promise<WifiNetwork[]>;
	/**
	 * Optionele discovery voor velden zoals de P1-host (mDNS) of de
	 * Home Assistant-entiteiten. Levert selecteerbare opties en een optionele
	 * waarschuwing (bijv. dat nog niet toegepaste instellingen worden gebruikt).
	 */
	discover?: () => Promise<DiscoveryResult>;
	/** Kop boven de discovery-lijst (standaard "Gevonden apparaten"). */
	discoverTitle?: string;
	/** Meerdere waarden toestaan (komma-gescheiden; opgeslagen als array). */
	multiple?: boolean;
	/** Sla de (gevalideerde) ruwe waarde op. */
	save: (raw: string) => void;
}

const createSettings = (): Record<string, SettingDef> => ({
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
		// Secrets are never sent back by the device; the field starts empty and
		// only sends a value when you type a new one.
		get: () => '',
		isSet: () => bridge.wifiPasswordIsSet,
		save: (raw) => bridge.update({ wifiPassword: raw })
	},
	'ap-ssid': {
		id: 'ap-ssid',
		label: 'Access point-naam',
		advanced: true,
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
		advanced: true,
		description:
			'Optioneel wachtwoord voor het access point (minimaal 8 tekens). Laat leeg voor een open netwerk.',
		type: 'text',
		secret: true,
		placeholder: 'Open (geen wachtwoord)',
		validate: (raw) =>
			raw.length === 0 || raw.length >= 8
				? null
				: 'Minimaal 8 tekens, of laat leeg voor een open netwerk',
		get: () => '',
		isSet: () => bridge.apPasswordIsSet,
		save: (raw) => bridge.update({ apPassword: raw })
	},
	'ip-mode': {
		id: 'ip-mode',
		label: 'IP-configuratie',
		advanced: true,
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
		advanced: true,
		description: 'Het vaste IP-adres van de bridge in het lokale netwerk.',
		type: 'text',
		required: true,
		placeholder: 'bijv. 192.168.1.50',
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
		advanced: true,
		description: 'Adres en poort van de MQTT-broker, bijvoorbeeld mijndomein.local:1883.',
		type: 'text',
		required: true,
		placeholder: 'bijv. mijndomein.local:1883',
		get: () => bridge.pending.mqttBroker ?? bridge.mqttBroker,
		save: (raw) => bridge.update({ mqttBroker: raw.trim() })
	},
	'mqtt-username': {
		id: 'mqtt-username',
		label: 'MQTT-gebruikersnaam',
		advanced: true,
		description:
			'Optionele gebruikersnaam voor de MQTT-broker. Laat leeg als de broker geen aanmelding vereist.',
		type: 'text',
		placeholder: 'mqtt',
		get: () => bridge.pending.mqttUsername ?? bridge.mqttUsername,
		save: (raw) => bridge.update({ mqttUsername: raw.trim() })
	},
	'mqtt-password': {
		id: 'mqtt-password',
		label: 'MQTT-wachtwoord',
		advanced: true,
		description: 'Optioneel wachtwoord voor de MQTT-broker.',
		type: 'text',
		secret: true,
		placeholder: '••••••••',
		get: () => '',
		isSet: () => bridge.mqttPasswordIsSet,
		save: (raw) => bridge.update({ mqttPassword: raw })
	},
	'mqtt-base-topic': {
		id: 'mqtt-base-topic',
		label: 'MQTT-basis-topic',
		advanced: true,
		description:
			'Basis-topic waaronder de bridge publiceert en luistert, bijvoorbeeld p1bridge. De topics zijn <basis>/power, <basis>/status en <basis>/activated.',
		type: 'text',
		required: true,
		placeholder: 'p1bridge',
		get: () => bridge.pending.mqttBaseTopic ?? bridge.mqttBaseTopic,
		save: (raw) => bridge.update({ mqttBaseTopic: raw.trim() })
	},
	watchdog: {
		id: 'watchdog',
		label: 'P1 watchdog',
		advanced: true,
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
		advanced: true,
		description:
			'Modbus-adres van de nagebootste meter. Laat leeg voor automatisch: het adres wordt dan van de eerste geldige omvormer-aanvraag geleerd.',
		type: 'text',
		placeholder: 'Automatisch',
		emptyLabel: 'Automatisch',
		get: () =>
			(bridge.pending.sunspecId ?? bridge.sunspecId) > 0
				? String(bridge.pending.sunspecId ?? bridge.sunspecId)
				: '',
		validate: (raw) => {
			const value = raw.trim();
			if (value === '') return null;
			if (!/^\d+$/.test(value)) return 'Voer een adres van 1 tot 247 in, of laat leeg.';
			const id = Number(value);
			return id >= 1 && id <= 247 ? null : 'Voer een adres van 1 tot 247 in, of laat leeg.';
		},
		save: (raw) => bridge.update({ sunspecId: raw.trim() === '' ? 0 : Number(raw) })
	},
	'sunspec-type': {
		id: 'sunspec-type',
		label: 'Omvormer-type',
		advanced: false,
		description:
			'Kies welk merk/protocol de bridge op de RS485-bus nabootst. Elke omvormer heeft eigen instellingen.',
		type: 'select',
		options: [
			{ value: 'none', label: 'Uit (geen omvormer)' },
			{ value: 'solaredge', label: 'SolarEdge (SunSpec-meter)' },
			{ value: 'growatt', label: 'Growatt (SDM630-meter)' },
			{ value: 'generic', label: 'Generiek SunSpec (201/203)' }
		],
		get: () => bridge.pending.sunspecType ?? bridge.sunspecType,
		save: (raw) => bridge.update({ sunspecType: raw as SunSpecType })
	},
	'sunspec-phases': {
		id: 'sunspec-phases',
		label: 'Fasen (SunSpec-model)',
		advanced: true,
		description:
			'Welk SunSpec-metermodel wordt gebruikt: 201 (eenfasig) of 203 (driefasig). Automatisch kiest op basis van de P1-meting.',
		type: 'select',
		options: [
			{ value: 'auto', label: 'Automatisch' },
			{ value: 'single', label: 'Eenfasig (201)' },
			{ value: 'three', label: 'Driefasig (203)' }
		],
		get: () => bridge.pending.sunspecPhases ?? bridge.sunspecPhases,
		save: (raw) => bridge.update({ sunspecPhases: raw as 'auto' | 'single' | 'three' })
	},
	'sunspec-parity': {
		id: 'sunspec-parity',
		label: 'Pariteit',
		advanced: true,
		description:
			'Pariteit van de Modbus-verbinding. Kies dezelfde waarde als de omvormer gebruikt.',
		type: 'select',
		options: [
			{ value: 'none', label: 'Geen' },
			{ value: 'even', label: 'Even' }
		],
		get: () => bridge.pending.sunspecParity ?? bridge.sunspecParity,
		save: (raw) => bridge.update({ sunspecParity: raw as 'none' | 'even' })
	},
	'sunspec-baud': {
		id: 'sunspec-baud',
		label: 'RS485-snelheid',
		advanced: true,
		description:
			'Automatisch meet de snelheid met de UART-auto-baud. Kies een vaste waarde als de omvormer dat nodig heeft.',
		type: 'select',
		options: [
			{ value: '0', label: 'Automatisch' },
			{ value: '9600', label: '9600 baud' },
			{ value: '19200', label: '19200 baud' },
			{ value: '38400', label: '38400 baud' },
			{ value: '57600', label: '57600 baud' },
			{ value: '115200', label: '115200 baud' }
		],
		get: () => String(bridge.pending.sunspecBaud ?? bridge.sunspecBaud),
		save: (raw) => bridge.update({ sunspecBaud: Number(raw) })
	},
	baudrate: {
		id: 'baudrate',
		label: 'P1 baudrate',
		advanced: true,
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
		label: 'P1-meter',
		description:
			'Kies waar de bridge de P1-meterwaarden vandaan haalt. Elke bron heeft eigen instellingen.',
		type: 'select',
		options: [
			{ value: 'local', label: 'Ingebouwde P1' },
			{ value: 'homewizard', label: 'HomeWizard P1' },
			{ value: 'esphome', label: 'ESPHome / slimmelezer (MQTT)' },
			{ value: 'homeassistant', label: 'Home Assistant' },
			{ value: 'espnow', label: 'ESP-NOW' }
		],
		get: () => bridge.pending.p1Source ?? bridge.p1Source,
		save: (raw) => bridge.update({ p1Source: raw as P1Source })
	},
	'p1-host': {
		id: 'p1-host',
		label: 'P1-host',
		description:
			'Adres van de bron. HomeWizard: IP of hostnaam van de meter (API v2 moet aan staan in de HomeWizard-app). Home Assistant: basis-URL inclusief poort, bijv. http://homeassistant.local:8123.',
		type: 'text',
		required: true,
		placeholder: 'bijv. 192.168.1.50',
		get: () => bridge.pending.p1Host ?? bridge.p1Host,
		save: (raw) => bridge.update({ p1Host: raw.trim() }),
		discover: async () => {
			const options = await discoverP1Hosts();
			return { options };
		}
	},
	'p1-token': {
		id: 'p1-token',
		label: 'Home Assistant-token',
		advanced: true,
		description: 'Langlevend toegangstoken voor de Home Assistant REST API.',
		type: 'text',
		secret: true,
		placeholder: 'eyJ0eXAiOiJKV1Qi...',
		get: () => '',
		isSet: () => bridge.p1TokenIsSet,
		save: (raw) => bridge.update({ p1Token: raw.trim() })
	},
	'p1-power-entity': {
		id: 'p1-power-entity',
		label: 'Vermogen-entiteit',
		advanced: true,
		description:
			'Home Assistant-entiteit(en) met het actuele vermogen in watt. Meerdere scheiden met een komma; de waarden worden opgeteld.',
		type: 'text',
		placeholder: 'sensor.p1_power',
		multiple: true,
		get: () => formatEntityList(bridge.pending.p1PowerEntity ?? bridge.p1PowerEntity),
		save: (raw) => bridge.update({ p1PowerEntity: parseEntityList(raw) }),
		discover: () => discoverEntities('power'),
		discoverTitle: 'Beschikbare sensoren'
	},
	'p1-gas-entity': {
		id: 'p1-gas-entity',
		label: 'Gas-entiteit',
		advanced: true,
		description:
			'Home Assistant-entiteit(en) met de gasstand in m³. Meerdere scheiden met een komma; de waarden worden opgeteld.',
		type: 'text',
		placeholder: 'sensor.p1_gas',
		multiple: true,
		get: () => formatEntityList(bridge.pending.p1GasEntity ?? bridge.p1GasEntity),
		save: (raw) => bridge.update({ p1GasEntity: parseEntityList(raw) }),
		discover: () => discoverEntities('gas'),
		discoverTitle: 'Beschikbare sensoren'
	},
	'p1-energy-import-entity': {
		id: 'p1-energy-import-entity',
		label: 'Import-entiteit',
		advanced: true,
		description:
			'Home Assistant-entiteit(en) met de totale import in kWh. Meerdere scheiden met een komma (bijv. normaal + daluren); de waarden worden opgeteld.',
		type: 'text',
		placeholder: 'sensor.p1_energy_import',
		multiple: true,
		get: () => formatEntityList(bridge.pending.p1EnergyImportEntity ?? bridge.p1EnergyImportEntity),
		save: (raw) => bridge.update({ p1EnergyImportEntity: parseEntityList(raw) }),
		discover: () => discoverEntities('energy'),
		discoverTitle: 'Beschikbare sensoren'
	},
	'p1-energy-export-entity': {
		id: 'p1-energy-export-entity',
		label: 'Export-entiteit',
		advanced: true,
		description:
			'Home Assistant-entiteit(en) met de totale export in kWh. Meerdere scheiden met een komma (bijv. normaal + daluren); de waarden worden opgeteld.',
		type: 'text',
		placeholder: 'sensor.p1_energy_export',
		multiple: true,
		get: () => formatEntityList(bridge.pending.p1EnergyExportEntity ?? bridge.p1EnergyExportEntity),
		save: (raw) => bridge.update({ p1EnergyExportEntity: parseEntityList(raw) }),
		discover: () => discoverEntities('energy'),
		discoverTitle: 'Beschikbare sensoren'
	},
	'p1-power-topic': {
		id: 'p1-power-topic',
		label: 'Vermogen-topic',
		advanced: true,
		description: 'MQTT-topic waarop ESPHome het actuele vermogen publiceert.',
		type: 'text',
		placeholder: 'esphome/p1/sensor/power/state',
		get: () => bridge.pending.p1PowerTopic ?? bridge.p1PowerTopic,
		save: (raw) => bridge.update({ p1PowerTopic: raw.trim() })
	},
	'p1-gas-topic': {
		id: 'p1-gas-topic',
		label: 'Gas-topic',
		advanced: true,
		description: 'MQTT-topic waarop ESPHome de gasstand publiceert.',
		type: 'text',
		placeholder: 'esphome/p1/sensor/gas/state',
		get: () => bridge.pending.p1GasTopic ?? bridge.p1GasTopic,
		save: (raw) => bridge.update({ p1GasTopic: raw.trim() })
	},
	'p1-energy-import-topic': {
		id: 'p1-energy-import-topic',
		label: 'Import-topic',
		advanced: true,
		description: 'MQTT-topic waarop ESPHome de totale import in kWh publiceert.',
		type: 'text',
		placeholder: 'esphome/p1/sensor/energy_import/state',
		get: () => bridge.pending.p1EnergyImportTopic ?? bridge.p1EnergyImportTopic,
		save: (raw) => bridge.update({ p1EnergyImportTopic: raw.trim() })
	},
	'p1-energy-export-topic': {
		id: 'p1-energy-export-topic',
		label: 'Export-topic',
		advanced: true,
		description: 'MQTT-topic waarop ESPHome de totale export in kWh publiceert.',
		type: 'text',
		placeholder: 'esphome/p1/sensor/energy_export/state',
		get: () => bridge.pending.p1EnergyExportTopic ?? bridge.p1EnergyExportTopic,
		save: (raw) => bridge.update({ p1EnergyExportTopic: raw.trim() })
	}
});

/**
 * Settings metadata for the current locale. Reading the locale inside the
 * function makes callers in a reactive context (for example `$derived`) update
 * when the language changes. Building the object in a function also lets
 * Wuchale extract every label, description, placeholder and option label.
 */
export function getSettings(): Record<string, SettingDef> {
	void locale.current;
	return createSettings();
}

/** Split een komma-gescheiden invoer in een lijst entiteiten. */
function parseEntityList(raw: string): string[] {
	return raw
		.split(',')
		.map((value) => value.trim())
		.filter(Boolean);
}

/** Formatteer een lijst entiteiten voor het tekstveld. */
function formatEntityList(list: string[]): string {
	return (list ?? []).join(', ');
}

/**
 * De waarde die bij een gevonden mDNS-apparaat hoort. Home Assistant heeft een
 * volledige basis-URL nodig (schema + poort); HomeWizard luistert gewoon op een
 * IP of hostnaam.
 */
export function discoveredHostValue(device: DiscoveredHost): string {
	if (device.type === 'homeassistant') {
		if (device.url) return device.url;
		const host = device.ip || device.host;
		if (!host) return '';
		return `http://${host}:${device.port || 8123}`;
	}
	if (device.ip) return device.ip;
	return device.host.includes('.') ? device.host : `${device.host}.local`;
}

/** mDNS-hosts voor de P1-host, gefilterd op de actieve P1-bron. */
async function discoverP1Hosts(): Promise<DiscoveredOption[]> {
	let hosts: DiscoveredHost[];
	try {
		const result = await bridgeClient.call<DiscoveredHost[]>('discover_p1');
		hosts = Array.isArray(result) ? result : [];
	} catch {
		return [];
	}

	// Alleen de apparaten tonen die bij de gekozen bron horen, zodat je geen
	// Home Assistant-host kiest terwijl de bron HomeWizard is.
	const source = bridge.pending.p1Source ?? bridge.p1Source;
	const wanted = source === 'homeassistant' ? 'homeassistant' : 'homewizard';
	return hosts
		.filter((host) => host.type === wanted)
		.map((host) => ({
			value: discoveredHostValue(host),
			label: host.name || discoveredHostValue(host),
			hint: `${host.type === 'homeassistant' ? 'Home Assistant' : 'HomeWizard'}${
				host.ip ? ` · ${host.ip}` : ''
			}`
		}));
}

function pendingWarning(): string {
	return 'Let op: deze lijst gebruikt nog niet toegepaste Home Assistant-instellingen (host/token). Herstart de bridge om de actieve waarden te gebruiken.';
}

function entityErrorText(error?: string): string | null {
	switch (error) {
		case 'no_host':
			return 'Stel eerst de P1-host in (de basis-URL van Home Assistant).';
		case 'no_token':
			return 'Stel eerst een Home Assistant-toegangstoken in.';
		case 'oom':
		case 'unreachable':
			return 'Kon Home Assistant niet bereiken. Controleer de host en het token.';
		default:
			return null;
	}
}

type EntityKind = 'power' | 'energy' | 'gas' | 'any';

function entityMatches(entity: HassEntity, kind: EntityKind): boolean {
	if (kind === 'any') return true;
	const unit = (entity.unit || '').toLowerCase();
	const deviceClass = (entity.device_class || '').toLowerCase();
	switch (kind) {
		case 'power':
			return deviceClass === 'power' || unit === 'w' || unit === 'kw';
		case 'energy':
			return deviceClass === 'energy' || unit === 'kwh' || unit === 'wh' || unit === 'mwh';
		case 'gas':
			return deviceClass === 'gas' || unit === 'm³' || unit === 'm3';
	}
}

/** Discovery voor een Home Assistant-entiteitveld (vermogen, gas of energie). */
async function discoverEntities(kind: EntityKind): Promise<DiscoveryResult> {
	let result: HassEntityResult;
	try {
		// Ask the device to filter server-side so the reply stays small even on
		// a large Home Assistant install.
		result = (await bridgeClient.call<HassEntityResult>('list_ha_entities', { kind })) ?? {
			using_pending: false,
			entities: []
		};
	} catch {
		result = { using_pending: false, entities: [], error: 'unreachable' };
	}

	const warning = result.using_pending ? pendingWarning() : null;
	const errorText = entityErrorText(result.error);
	if (errorText) {
		// Geen lijst mogelijk: toon de reden in plaats van "geen sensoren".
		return { options: [], warning: errorText };
	}

	const options = result.entities
		.filter((entity) => entityMatches(entity, kind))
		.map((entity) => ({
			value: entity.entity_id,
			label: entity.name || entity.entity_id,
			hint: [entity.entity_id, entity.unit].filter(Boolean).join(' · ')
		}));
	return { options, warning };
}

export const settingIds = Object.keys(createSettings());

/**
 * Welke instellingen bij een P1-bron horen. De instellingenpagina rendert deze
 * dynamisch, zodat een nieuwe bron alleen hier en in `settings` toegevoegd hoeft
 * te worden.
 */
export const p1SourceFields: Record<P1Source, string[]> = {
	local: ['baudrate'],
	espnow: [],
	esphome: [
		'mqtt-broker',
		'p1-power-topic',
		'p1-gas-topic',
		'p1-energy-import-topic',
		'p1-energy-export-topic'
	],
	homewizard: ['p1-host'],
	homeassistant: [
		'p1-host',
		'p1-token',
		'p1-power-entity',
		'p1-gas-entity',
		'p1-energy-import-entity',
		'p1-energy-export-entity'
	]
};

/** Sources that are only offered after unlocking the advanced settings. */
const advancedP1Sources: P1Source[] = ['esphome', 'homeassistant', 'espnow'];

export function isAdvancedP1Source(source: P1Source): boolean {
	return advancedP1Sources.includes(source);
}

/**
 * Weergavenaam voor een P1-bron. Gebruikt de statische optielijst, zodat de UI
 * al klopt voordat de firmware `get_p1_sources` heeft beantwoord (voorkomt een
 * korte flits van de ruwe id, zoals "homewizard").
 */
export function formatP1Source(source: string): string {
	return (
		getSettings()['p1-source']?.options?.find((option) => option.value === source)?.label ?? source
	);
}

/**
 * Welke instellingen bij een SunSpec/omvormer-profiel horen. De
 * instellingenpagina rendert deze dynamisch, zodat een nieuw profiel alleen hier
 * en in `settings` toegevoegd hoeft te worden.
 */
export const sunspecTypeFields: Record<SunSpecType, string[]> = {
	none: [],
	solaredge: ['sunspec-id', 'sunspec-phases', 'sunspec-baud', 'sunspec-parity'],
	growatt: ['sunspec-id', 'sunspec-baud', 'sunspec-parity'],
	generic: ['sunspec-id', 'sunspec-phases', 'sunspec-baud', 'sunspec-parity']
};

/** Weergavenaam voor een omvormer-profiel, met fallback naar de ruwe id. */
export function formatSunSpecType(type: string): string {
	return (
		getSettings()['sunspec-type']?.options?.find((option) => option.value === type)?.label ?? type
	);
}

/** Weergavewaarde voor de instellingenlijst. */
export function settingValue(id: string): string {
	const def = getSettings()[id];
	if (!def) return '';

	if (def.secret) {
		return def.isSet?.() ? '••••••••' : 'Niet ingesteld';
	}

	const raw = def.get();
	if (raw === '' && def.emptyLabel) {
		return def.emptyLabel;
	}
	if (def.type === 'select') {
		return def.options?.find((option) => option.value === raw)?.label ?? raw;
	}
	return def.unit ? `${raw} ${def.unit}` : raw;
}

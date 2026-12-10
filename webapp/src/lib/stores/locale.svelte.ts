import { commitLocale, loadLocale } from 'wuchale/load-utils';
import { localeMeta, type Locale } from '#lib/i18n.js';

const STORAGE_KEY = 'openp1bridge-locale';
const DEFAULT_LOCALE: Locale = 'nl';

function isLocale(value: string | null): value is Locale {
	return value !== null && value in localeMeta;
}

function storedLocale(): Locale {
	if (typeof window === 'undefined') return DEFAULT_LOCALE;
	try {
		const stored = localStorage.getItem(STORAGE_KEY);
		return isLocale(stored) ? stored : DEFAULT_LOCALE;
	} catch {
		return DEFAULT_LOCALE;
	}
}

class LocaleStore {
	current = $state<Locale>(storedLocale());
	/** Invalidates a catalog load when a newer locale is selected. */
	private generation = 0;

	private async loadCatalog(target: Locale): Promise<boolean> {
		const generation = ++this.generation;
		await loadLocale(target, false);
		if (generation !== this.generation) return false;
		commitLocale(target);
		return true;
	}

	/** Load the current catalog. Safe to call repeatedly. */
	async load(): Promise<void> {
		await this.loadCatalog(this.current);
	}

	async setLocale(next: Locale): Promise<void> {
		if (next === this.current) return;
		// Commit the catalog before exposing the locale, so a reactive
		// getSettings() call never reads labels from the previous catalog.
		if (!(await this.loadCatalog(next))) return;
		this.current = next;
		this.apply(next);
	}

	/** Apply the persisted locale to the document without loading a catalog. */
	apply(locale: Locale = this.current): void {
		if (typeof document !== 'undefined') {
			document.documentElement.lang = locale;
		}
		try {
			localStorage.setItem(STORAGE_KEY, locale);
		} catch {
			// Storage can be unavailable (private mode); the in-memory locale still works.
		}
	}
}

export const locale = new LocaleStore();

export type Locale = 'nl' | 'en';

export interface LocaleMeta {
	/** Uppercase country code shown in the header. */
	code: string;
	/** Native language name shown in the menu. */
	label: string;
	/** Tile index in /flags-pixel.png. */
	flagIndex: number;
}

/**
 * Locale metadata. Keep this in a plain .ts module: Wuchale only transforms
 * .svelte files and .svelte.{js,ts}, so these labels stay stable constants.
 */
export const localeMeta: Record<Locale, LocaleMeta> = {
	nl: { code: 'NL', label: 'Nederlands', flagIndex: 0 },
	en: { code: 'EN', label: 'English', flagIndex: 1 }
};

const STORAGE_KEY = 'openp1bridge-theme';

class ThemeStore {
	dark = $state(false);

	init(): void {
		if (typeof window === 'undefined') return;

		let stored: string | null = null;
		try {
			stored = localStorage.getItem(STORAGE_KEY);
		} catch {
			// Storage kan geblokkeerd zijn (bijv. privémodus).
		}

		this.dark =
			stored === 'dark' ||
			(stored === null && window.matchMedia('(prefers-color-scheme: dark)').matches);
		this.apply();
	}

	toggle(): void {
		this.dark = !this.dark;
		this.apply();
	}

	private apply(): void {
		if (typeof document === 'undefined') return;

		document.documentElement.classList.toggle('dark', this.dark);

		try {
			localStorage.setItem(STORAGE_KEY, this.dark ? 'dark' : 'light');
		} catch {
			// Negeer opslagfouten; de klasse is al toegepast.
		}
	}
}

export const theme = new ThemeStore();

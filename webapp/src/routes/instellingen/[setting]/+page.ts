import { settingIds } from '#lib/settings.js';

// Prerender elke instellingpagina zodat de statische build directe links ondersteunt.
export const entries = () => settingIds.map((setting) => ({ setting }));

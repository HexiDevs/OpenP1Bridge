# sv

Everything you need to build a Svelte project, powered by [`sv`](https://github.com/sveltejs/cli).

## Creating a project

If you're seeing this, you've probably already done this step. Congrats!

```sh
# create a new project
npx sv create my-app
```

To recreate this project with the same configuration:

```sh
# recreate this project
bun x sv@1.7.1 create --template minimal --types ts --add prettier eslint tailwindcss="plugins:none" --install bun my-app
```

## Adding features

Add features to your project with `sv add`:

```sh
npx sv add
```

For example, to add Tailwind CSS:

```sh
npx sv add tailwindcss
```

## Developing

Once you've created a project and installed dependencies with `npm install` (or `pnpm install` or `yarn`), start a development server:

```sh
npm run dev

# or start the server and open the app in a new browser tab
npm run dev -- --open
```

## Building

To create a production version of your app:

```sh
npm run build
```

You can preview the production build with `npm run preview`.

> To deploy your app, you may need to install an [adapter](https://svelte.dev/docs/kit/adapters) for your target environment.

## Translations (Wuchale)

The webapp uses [Wuchale](https://wuchale.dev/) with Dutch (`nl`) as the source
locale. The English (`en`) catalog is extracted but intentionally left empty:
untranslated entries fall back to Dutch.

- Catalogs: `src/locales/nl.po` and `src/locales/en.po`
- Config: `wuchale.config.js`
- Generated loaders/compiled catalogs: `src/locales/`
- Locale state: `src/lib/stores/locale.svelte.ts`
- Locale metadata and flag indexes: `src/lib/i18n.ts`
- Header selector: `src/lib/components/LanguageMenu.svelte`

Commands:

```sh
bun run i18n         # extract messages and compile catalogs
bun run i18n:check   # verify all catalogs are valid
bun run i18n:status  # show translation progress per locale
```

Add a locale by adding it to `locales` in `wuchale.config.js`, running
`bun run i18n`, and adding an entry to `localeMeta` in `src/lib/i18n.ts`.

The language menu uses a single sprite at `static/flags-pixel.png`. Each locale
has a `flagIndex`; the CSS shifts the background by `flagIndex * -20px`, so the
whole sprite is downloaded once.

Settings metadata is created by `getSettings()` in `src/lib/settings.ts`. That
function reads the current locale before building the object, so all setting
labels, descriptions, placeholders and option labels are extracted by Wuchale
and update when the language changes.

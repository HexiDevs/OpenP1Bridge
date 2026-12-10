// theme/colors.typ

// --------------------------------------------------
// Base Brand Colors (Primitieven)
// --------------------------------------------------
#let _forest-green = rgb("#073F38")
#let _mint = rgb("#A8D6B5")
#let _coral = rgb("#F4A08D")
#let _peach = rgb("#F5C6A9")
#let _lime = rgb("#DDF56A")

#let _slate = rgb("#1F2937")
#let _sand = rgb("#F7F7F2")

// --------------------------------------------------
// Semantic Design Tokens (met tint-gradaties)
// --------------------------------------------------

// Primary: Hoofdkleur voor covers, headers, icon borders
#let primary = (
  base: _forest-green,
  light: _forest-green.lighten(20%),
  lighter: _forest-green.lighten(85%),
  dark: _forest-green.darken(15%),
)

// Secondary: Ondersteunende merkkleur (badges, borders, secundaire blokken)
#let secondary = (
  base: _mint,
  light: _mint.lighten(30%),
  lighter: _mint.lighten(75%), // Handig voor achtergronden van info-boxes
  dark: _mint.darken(25%),
)

// Accent Palette (Decoraties, tags, blobs)
#let accent = (
  coral: (
    base: _coral,
    light: _coral.lighten(25%),
  ),
  peach: (
    base: _peach,
    light: _peach.lighten(20%),
  ),
  lime: (
    base: _lime,
    light: _lime.lighten(20%),
  ),
)

// Neutral: Tekst en lijnen
#let neutral = (
  title: primary.base,
  body: _slate,
  muted: rgb("#64748B"),
  border: rgb("#D9E2DF"),
  white: rgb("#FFFFFF"),
)

// Surface: Achtergronden
#let surface = (
  default: rgb("#FFFFFF"),
  subtle: _sand,
  inverted: primary.base,
)

// Typografie tokens
#let font-sans = ("Liberation Sans", "DejaVu Sans")

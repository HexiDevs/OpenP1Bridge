// theme/components.typ
#import "@preview/lucide:0.1.0": *
#import "colors.typ": *
#import "layout.typ": doc-meta
#import "@preview/shadowed:0.3.0": shadow

// Small label / kicker
#let small-label(body) = {
  text(
    size: 8.5pt,
    weight: "bold",
    tracking: 0.18em,
    fill: primary.base,
  )[#body]
}

#let section-title(
  title,
  label: none,
  size: 28pt,
  color: primary.base,
) = {
  if label != none [
    #small-label[#upper(label)]
    #v(-25pt)
  ]
  text(size: size, weight: "bold", fill: color)[#title]
}


// Organic shape
#let blob(fill-color, width, height) = {
  ellipse(width: width, height: height, fill: fill-color)
}

// Icon helper
#let get-icon(name, color: neutral.white) = {
  text()[#lucide-icon(name, size: 15pt, stroke: 0.5pt + color, fill: color)]
}

// Tekstschaduw (offset-kopie achter de tekst)
#let drop-shadow(
  body,
  dx: 0.5pt,
  dy: 0.5pt,
  shadow-color: black.transparentize(35%),
) = box[
  #place(dx: dx, dy: dy)[
    #show text: set text(fill: shadow-color)
    #body
  ]
  #body
]

// Info box: standaard gebruik van secondary.lighter en primary.base
#let info-box(
  title,
  body,
  bg-color: secondary.lighter,
  border-color: none,
) = {
  block(
    width: 100%,
    fill: bg-color,
    stroke: border-color,
    inset: 16pt,
    [
      #text(size: 10pt, weight: "bold", fill: primary.base)[#title]
      #par()[#text(size: 9pt, fill: neutral.body)[#body]]
    ],
  )
}

// Cover pagina
// In theme/components.typ
#import "layout.typ": doc-meta
#import "colors.typ": *

// theme/components.typ
#import "@preview/lucide:0.1.0": *
#import "colors.typ": *
#import "layout.typ": doc-meta

#let cover(
  title: auto,
  subtitle: auto,
  author: auto,
  date: auto,
  imagePath: "./cover.webp",
  details: (),
  brandLogo: none,
  worksWith: none,
) = context {
  let meta = doc-meta.get()

  let actual-title = if title == auto { meta.title } else { title }
  let actual-subtitle = if subtitle == auto { meta.subtitle } else { subtitle }
  let actual-author = if author == auto { meta.author } else { author }
  let actual-date = if date == auto { meta.date } else { date }

  // Met een logo bovenin is de ondertitel de grote kop; zonder logo
  // wordt de titel zelf als kop gebruikt.
  let heading = if brandLogo != none and actual-subtitle != none and actual-subtitle != "" {
    actual-subtitle
  } else {
    actual-title
  }

  // Gegevens als twee lange kolommen met label/waarde-paren.
  let detail-column(items) = grid(
    columns: (auto, 1fr),
    column-gutter: 7mm,
    row-gutter: 4mm,
    align: (left + horizon, left + horizon),
    ..items
      .map(item => (
        text(size: 8pt, weight: "bold", tracking: 0.08em, fill: luma(110))[#upper(item.at(0))],
        text(size: 9.5pt, weight: "bold", fill: black)[#item.at(1)],
      ))
      .flatten(),
  )

  let detail-grid = if details.len() > 0 {
    let split = calc.ceil(details.len() / 2)
    grid(
      columns: (1fr, 1fr),
      column-gutter: 14mm,
      detail-column(details.slice(0, split)), detail-column(details.slice(split)),
    )
  }

  page(
    margin: (x: 24mm, top: 22mm, bottom: 22mm),
    fill: white,
    footer: none,
  )[
    // --------------------------------------------------------
    // 1. KOP: LOGO LINKS, AUTEUR EN DATUM RECHTS
    // --------------------------------------------------------
    #grid(
      columns: (1fr, auto),
      align: (left + horizon, right + horizon),
      column-gutter: 12pt,
      if brandLogo != none {
        image(brandLogo, width: 50mm)
      } else {
        text(size: 20pt, weight: "bold", fill: black)[#actual-title]
      },
      align(right)[
        #text(size: 9pt, weight: "bold", fill: black)[#actual-author]
        #linebreak()
        #v(2pt)
        #text(size: 8pt, fill: luma(110))[#actual-date]
      ],
    )

    #v(6mm)
    #line(length: 100%, stroke: 0.7pt + black)
    #v(11mm)

    // --------------------------------------------------------
    // 2. DOCUMENTTITEL
    // --------------------------------------------------------
    #text(size: 28pt, weight: "bold", fill: black)[#heading]

    // --------------------------------------------------------
    // 3. PRODUCTFOTO
    // --------------------------------------------------------
    // Het originele bestand blijft ongewijzigd. De fotolijst snijdt
    // alleen de lege witte rand weg, zodat het product meer ruimte
    // inneemt.
    #v(1fr)
    #block(
      width: 100%,
      height: 110mm,
      clip: true,
      image(imagePath, width: 100%, height: 100%, fit: "cover"),
    )
    #v(1fr)

    // --------------------------------------------------------
    // 4. COMPATIBELE APPARATEN BOVEN DE SCHEIDINGSLIJN
    // --------------------------------------------------------
    #if worksWith != none [
      #align(center)[#worksWith]
      #v(8mm)
    ]

    // --------------------------------------------------------
    // 5. GEGEVENS IN TWEE KOLOMMEN
    // --------------------------------------------------------
    #line(length: 100%, stroke: 0.5pt + luma(170))
    #v(8mm)
    #detail-grid
  ]
}

// Inhoudsopgave pagina
#let contents-page() = {
  page(fill: surface.subtle)[
    #outline(title: "Inhoudsopgave")
  ]
}

// BibTeX parser
#let parse-bib-entries(bib-path) = {
  let raw = read(bib-path)
  let items = ()
  let entry-matches = raw.matches(regex("@\\w+\\s*\\{\\s*([^,]+),([\\s\\S]*?)\\n\\}"))

  for m in entry-matches {
    let key = m.captures.at(0).trim()
    let body = m.captures.at(1)

    let get-field(fname) = {
      let fmatch = body.matches(regex(fname + "\\s*=\\s*\\{([\\s\\S]*?)\\}"))
      if fmatch.len() > 0 { fmatch.at(0).captures.at(0).trim() } else { "" }
    }

    items.push((
      key: key,
      title: get-field("title"),
      note: get-field("note"),
      url: get-field("url"),
      category: {
        let cat = get-field("category")
        if cat != "" { cat } else { "Overige Bronnen" }
      },
      icon: {
        let ic = get-field("icon")
        if ic != "" { ic } else { "globe" }
      },
    ))
  }
  items
}

// Bronnenlijst generator
#let render-bib(bib-file) = {
  // APA 7: "Literatuurlijst" (NL) of "References" (EN), bold, gecentreerd
  align(center)[
    #text(size: 12pt, weight: "bold")[Literatuurlijst]
  ]
  v(12pt)

  // Hanging indent van 0.5in (1.27cm) conform APA 7
  set par(hanging-indent: 0.5in, justify: false, leading: 0.8em)

  // Typst rendert het .bib-bestand automatisch alfabetisch en in sentence case
  bibliography(bib-file, title: none, style: "apa")
}


#let apa-figure(
  path,
  title: "",
  caption: none,
  note: none,
  source: none,
  width: 100%,
  fig-label: none,
) = {
  let fig-title = if caption != none { caption } else { title }

  // Caption styling boven de figuur (APA 7)
  show figure.caption: it => align(left)[
    #block(width: width)[
      #text(weight: "bold")[#it.supplement #context it.counter.display(it.numbering)] \
      #text(style: "italic")[#it.body]
      #v(6pt)
    ]
  ]

  let fig = figure(
    block(width: width)[
      #image(path, width: 100%)

      // Noot onder de figuur
      #if note != none or source != none [
        #v(4pt)
        #align(left)[
          #par(justify: false, leading: 0.6em)[
            #text(size: 9pt)[
              #text(style: "italic")[Noot.]
              #if note != none [ #note]
              #if source != none [ Overgenomen uit #source.]
            ]
          ]
        ]
      ]
    ],
    caption: figure.caption(position: top, fig-title),
  )

  if fig-label != none {
    [#fig #label(fig-label)]
  } else {
    fig
  }
}

#let user-story(
  id: "US-01",
  titel: "Titel",
  als: "",
  wil-ik: "",
  zodat: "",
  criteria: (),
) = block(
  width: 100%,
  stroke: 0.6pt + luma(80),
  inset: (x: 6pt, y: 5pt),
  breakable: false,
  [
    #grid(
      columns: (auto, 1fr),
      gutter: 6pt,
      text(weight: "bold", size: 9pt)[#id:], text(weight: "bold", size: 9pt)[#titel],
    )
    #v(-4pt)
    #line(length: 100%, stroke: 0.3pt + luma(160))
    #v(-4pt)
    #set text(size: 9pt)
    #set par(leading: 0.35em)
    #grid(
      columns: (27pt, 1fr),
      row-gutter: 7pt,
      [*Als*], als,
      [*wil ik*], wil-ik,
      [*zodat*], zodat,
    )
    #if criteria.len() > 0 [
      *Criteria:*
      #v(-4pt)
      #list(spacing: 7pt, ..criteria)
    ]
  ],
)

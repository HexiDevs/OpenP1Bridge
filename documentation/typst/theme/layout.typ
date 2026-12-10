// theme/layout.typ
#import "colors.typ": *

#let doc-meta = state("doc-meta", (
  title: "",
  subtitle: "",
  author: "",
  date: datetime.today().display("[day]/[month]/[year]"),
))



#let pad2(n) = if n < 10 { "0" + str(n) } else { str(n) }

#let project(
  title: "Document Title",
  subtitle: "",
  author: "Auteur",
  date: datetime.today().display("[day]/[month]/[year]"),
  doc,
) = {
  // 1. Schrijf naar de PDF properties
  set document(title: title, author: author)

  // 2. Sla op in de state voor componenten
  doc-meta.update((
    title: title,
    subtitle: subtitle,
    author: author,
    date: date,
  ))

  set text(font: font-sans, size: 10pt, fill: neutral.body, lang: "nl")
  set par(justify: true, leading: 0.75em)

  // Typografie: header duidelijk, maar niet schreeuwerig
  show table.cell.where(y: 0): set text(weight: "bold", fill: rgb("1e293b"))
  show table.cell.where(x: 1): set text(weight: "medium")

  // Booktabs-achtige lijnen: subtiel donkergrijs/slate
  let border-color = rgb("cbd5e1") // Lichte lijn tussen rijen

  let clean-frame(stroke) = (x, y) => (
    left: 0pt,
    right: 0pt,
    bottom: stroke,
  )

  set table(
    // Extra ademruimte binnen cellen maakt het direct fijner leesbaar
    inset: (x: 10pt, y: 7pt),
    // Zeer subtiele grijze tint i.p.v. het felle cyaanblauw
    fill: (x, y) => if y == 0 { rgb("f8fafc") } else if calc.even(y) { rgb("f1f5f9") } else { none },
    stroke: clean-frame(0.6pt + border-color),
  )

  set heading(numbering: (..nums) => {
    let list = nums.pos()
    if list.len() == 1 {
      str(list.first()) + "."
    } else {
      list.map(str).join(".")
    }
  })

  set page(
    paper: "a4",
    margin: (x: 2.5cm, top: 2.3cm, bottom: 2.4cm),
    footer: context {
      let cur = counter(page).get().first()
      let tot = counter(page).final().first()
      let meta = doc-meta.get()

      if cur > 1 {
        grid(
          columns: (1fr, auto),
          align(left, text(size: 8pt, weight: "bold", fill: primary.base, tracking: 0.08em)[#meta.author]),
          align(right, [
            #text(size: 8pt, weight: "bold", fill: primary.base)[#pad2(cur)]
            #text(size: 6pt, fill: neutral.muted)[`/ `#pad2(tot)]
          ]),
        )
      }
    },
  )

  doc
}


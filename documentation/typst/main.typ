#import "theme/colors.typ": *
#import "theme/components.typ": *
#import "theme/layout.typ": *
#import "@preview/wrap-it:0.1.1": wrap-content

// Layout configuratie

#show: project.with(
  author: "Daan Schenkel · Youri Oldenzeel",
  title: "OpenP1Bridge",
  subtitle: "Productdocumentatie",
)
#show regex("==([^=]+)=="): it => {
  highlight(it.text.slice(2, -2))
}
#show link: it => underline(text(fill: rgb("1a5fb4"), it))

// ------------------------------------------------------------
// Hulpfuncties
// ------------------------------------------------------------

// Grijs vak als plek voor een foto die nog toegevoegd moet worden.
// Vervang foto("...") door image("/afbeeldingen/naam.jpg") wanneer de foto er is.
#let foto(beschrijving, hoogte: 5cm) = rect(
  width: 100%,
  height: hoogte,
  stroke: (paint: luma(150), dash: "dashed"),
  fill: luma(245),
  inset: 8pt,
  align(center + horizon, text(size: 9pt, fill: luma(100), style: "italic")[Plaats hier: #beschrijving]),
)

// Foto met bijschrift waar de tekst omheen loopt.
// `tekst` is de alinea die naast de foto komt te staan.
#let wrapfig(inhoud, bijschrift, lbl, tekst, uitlijning: top + right, breedte: 6.5cm, columns: auto) = {
  let extra = if columns == auto { (:) } else { (columns: columns) }
  wrap-content(
    [#figure(box(width: breedte, inhoud), caption: bijschrift)#label(lbl)],
    tekst,
    align: uitlijning,
    column-gutter: 14pt,
    ..extra,
  )
}

// Titelblad & Inhoudsopgave

// Voorblad met de originele productfoto en de originele logo's.
#cover(
  imagePath: "../assets/logos/openp1bridge.jpg",
  brandLogo: "../assets/logos/openp1bridge-logo.svg",
  details: (
    ("Studiejaar", "1"),
    ("Klas", "1C"),
    ("Opleiding", "HBO-ICT"),
    ("Instelling", "NHL Stenden"),
    ("Poging", "1e"),
  ),
  worksWith: grid(
    columns: (auto, auto, auto, auto, auto),
    column-gutter: 4mm,
    align: horizon,
    image("./assets/logos/homewizard.svg", height: 5mm),
    image("./assets/logos/homeassistant.svg", height: 5mm),
    grid(
      columns: (auto, auto),
      column-gutter: 2mm,
      align: horizon,
      image("./assets/logos/slimmemeter.svg", height: 5mm), text(size: 9pt, weight: "bold", fill: black)[SlimmeLezer],
    ),
    image("./assets/logos/solaredge.svg", height: 5mm),
    image("./assets/logos/mqtt.svg", height: 5mm),
  ),
)

#contents-page()

// ============================================================
// 1. INLEIDING
// ============================================================

#pagebreak()

= Inleiding

Dit document beschrijft het technische ontwerp van OpenP1Bridge. Dit is een klein apparaat dat de bestaande slimme meter van een woning koppelt aan een zonne-omvormer. Het project is ontstaan vanuit de behoefte om bestaande P1-meters te kunnen gebruiken voor het aansturen van omvormers, zonder dat hiervoor een aparte energiemeter nodig is.


== Aanleiding

In 2027 verdwijnt de salderingsregeling. Hierdoor wordt het steeds belangrijker om zelf opgewekte stroom direct in huis te gebruiken, in plaats van deze terug te leveren aan het elektriciteitsnet. Wanneer er meer stroom wordt opgewekt dan nodig is, kan het interessant zijn om de productie van de omvormer hierop aan te passen.

Veel moderne omvormers ondersteunen deze vorm van aansturing al. Hiervoor hebben ze alleen wel informatie nodig over het actuele stroomverbruik en de teruglevering van de woning. Dit gebeurt meestal via een aparte energiemeter die op de omvormer wordt aangesloten. Zo'n meter brengt extra kosten met zich mee en moet vaak ook nog apart worden geïnstalleerd door een elektricien.

== Werking en toepassing

Vrijwel iedere Nederlandse woning met een slimme meter beschikt al over een P1-poort. Via deze aansluiting is het actuele stroomverbruik en de teruglevering uit te lezen. OpenP1Bridge maakt gebruik van deze bestaande gegevens en zet deze om naar het Modbus-protocol dat door de omvormer wordt verwacht.

Hierdoor kan de omvormer de bestaande slimme meter gebruiken alsof er een geschikte Modbus-energiemeter is aangesloten. De regeling van de stroomproductie wordt volledig door de omvormer zelf uitgevoerd. OpenP1Bridge zorgt alleen voor het uitlezen en doorgeven van de meetgegevens.

Het project richt zich op Nederlandse slimme meters die gebruikmaken van het P1/DSMR-protocol en omvormers die een Modbus-aansluiting voor een energiemeter ondersteunen. Er wordt bewust geen eigen stroommeting op de printplaat toegevoegd, omdat hiervoor de bestaande slimme meter wordt gebruikt. Ondersteuning voor andere meetprotocollen en aansluitingen valt buiten de scope van dit project.

== Gebruik van AI in het verslag

Bij het maken van dit verslag is AI gebruikt als hulpmiddel bij het opzetten en structureren van de tekst. De technische inhoud, gemaakte keuzes en projectinformatie zijn gebaseerd op eigen kennis en werkzaamheden.

// ============================================================
// 2. PROTOTYPE
// ============================================================

#pagebreak()

= Van idee naar prototype

Voordat er een eigen printplaat ontworpen kon worden, moest eerst worden getest of het idee in de praktijk werkte. Dit hoofdstuk beschrijft hoe het eerste prototype is opgebouwd, welke problemen daarbij naar voren kwamen en hoe deze zijn opgelost.

== Werking op hoofdlijnen

De slimme meter meet hoeveel stroom een woning van het elektriciteitsnet haalt of juist teruglevert. OpenP1Bridge leest deze gegevens uit en zet ze om naar de registers van een energiemeter. De omvormer leest deze registers uit via RS485 en kan op basis daarvan de hoeveelheid teruggeleverde stroom aanpassen.

#wrapfig(
  foto("Foto of schets van de totale opstelling: slimme meter, OpenP1Bridge en omvormer", hoogte: 5cm),
  [Overzicht van de opstelling in het huis],
  "fig:opstelling",
  [
    @fig:opstelling laat zien hoe de verschillende onderdelen met elkaar verbonden zijn. De slimme meter bevindt zich in de meterkast en is via de P1-poort aangesloten op OpenP1Bridge. Vervolgens is de bridge met een RS485-kabel verbonden met de omvormer. Voor de omvormer lijkt het hierdoor alsof er een gewone Modbus-energiemeter is aangesloten. OpenP1Bridge voert zelf geen regeling uit, maar zorgt alleen voor het omzetten en doorgeven van de meetgegevens. De omvormer bepaalt vervolgens zelf wat hiermee gebeurt.
  ],
)

#pagebreak()
== Het ESPHome-prototype

#wrapfig(
  image("./assets/lillygo.png", width: 100%),
  [LilyGO T-RSS3 devboard],
  "fig:lillygo",
  [
    Voor het eerste prototype is gebruikgemaakt van ESPHome. Hiermee kon snel een werkende opstelling worden gemaakt zonder direct zelf firmware te hoeven schrijven. Als basis diende een LilyGO T-RSS3 devboard (@fig:lillygo), met een HomeWizard P1-meter als bron voor de meetgegevens.
  ],
  breedte: 5cm,
  columns: (1.4fr, 1fr),
)

Het werkend krijgen van de Modbus-verbinding met de SolarEdge-omvormer bleek lastiger dan verwacht. De communicatie werkte niet goed, waardoor eerst moest worden uitgezocht waar het probleem zat. Hiervoor is een oscilloscoop aangeschaft om de signalen op de RS485-verbinding te kunnen bekijken (@fig:oscilloscoop).

Uiteindelijk bleek dat de RX- en TX-signalen op het LilyGO-board omgekeerd waren. Dit kwam door een ingebouwde level shifter die het 5V-signaal omzet naar 3,3V, maar daarbij ook het signaal omkeerde. Dit stond niet in de documentatie vermeld. Door de signalen in ESPHome te inverteren, werkte de communicatie wel goed.

Daarna kon de SolarEdge-omvormer de nagebootste energiemeter herkennen en werkte het prototype zoals bedoeld (@fig:prototype).

#grid(
  columns: (1fr, 0.6fr),
  column-gutter: 14pt,
  [
    #figure(
      image("./assets/ossilescope-prototype-data.jpg", width: 100%),
      caption: [Oscilloscoopmeting van het Modbus-signaal],
    ) <fig:oscilloscoop>
  ],
  [
    #figure(
      image("./assets/opstelling-prototype.jpg", width: 100%),
      caption: [Het werkende prototype],
    ) <fig:prototype>
  ],
)

// ============================================================
// 3. HARDWARE
// ============================================================

#pagebreak()


= De printplaat

Met het werkende prototype was aangetoond dat het idee in de praktijk werkt. Het gebruikte devboard was alleen vrij groot en bevatte veel onderdelen die voor dit project niet nodig waren. Daarom is besloten om een eigen printplaat te ontwerpen, met alleen de onderdelen die nodig zijn voor OpenP1Bridge.

In dit hoofdstuk wordt het ontwerp van de printplaat besproken. Ook komen de belangrijkste onderdelen, aansluitingen en de werking van de verschillende componenten aan bod.

== Ontwerp van de printplaat

De PCB is ontworpen in KiCad, aan de hand van de datasheets van alle onderdelen (@tbl:componenten). Het ontwerp bestaat uit een voeding, een microcontroller en een uitgang naar de omvormer.

#wrapfig(
  image("./assets/pcb-3d-view.png", width: 100%),
  [3D-weergave van de printplaat],
  "fig:pcb",
  [
    Het apparaat kan worden gevoed via USB-C of via de P1-poort. Beide ingangen gaan door een diode, zodat ze tegelijk aangesloten kunnen zijn zonder dat er stroom terugloopt naar de slimme meter of naar de USB-kabel. Daarna zet een LDO (AP2112K-3.3) de 5 V om naar 3,3 V, en die gaat rechtstreeks naar de ESP32-S3 @ap2112k. Voor de microcontroller is de ESP32-S3-WROOM-1 (8 MB) gekozen vanwege de ingebouwde Wi-Fi en USB, en omdat er genoeg geheugen is voor de webapp en OTA-updates @esp32s3. @fig:pcb toont de print.
  ],
)

De uitgang naar de omvormer is een geïsoleerde RS485-module (TD301D485H) @td301d485h. De isolatie zorgt dat er geen aardlus kan ontstaan tussen de slimme meter en de omvormer, want zo'n aardlus kan de elektronica beschadigen. Voor de P1-ingang zijn niveauschakelaars (BSS138) @bss138 en een TVS-diode voor overspanningsbeveiliging gebruikt.

#figure(
  image("./assets/schematic-pcb.png", width: 100%),
  caption: [Elektrisch schema van OpenP1Bridge],
) <fig:schema>

#pagebreak()
== Sensoren

Het product heeft twee sensoren (@tbl:sensoren). De belangrijkste is de P1-poort van de slimme meter, die de meetwaarden in het DSMR-formaat levert @dsmr. De tweede is een spanningsdeler op de USB-C-lijn die vóór de diode zit. Daarmee kan de software zien of de stroom van USB-C of van de P1-poort komt. Dit is nodig omdat de P1-poort maximaal 250 mA mag leveren. Bij voeding via P1 kan het apparaat daarom in een zuinigere modus voor Wi-Fi draaien.

#figure(
  table(
    columns: (auto, 1fr, 1fr),
    align: left,
    [*Sensor*], [*Wat wordt gemeten*], [*Doel*],
    [P1-poort slimme meter],
    [Vermogen (import en export), energiestanden, gas, spanning en stroom per fase via UART (115200 baud).],
    [Hoofdbron voor de regeling van de omvormer.],

    [Spanningsdeler op USB-C (ADC)],
    [Of er 5 V op de USB-C-lijn staat.],
    [Bepalen van de voedingsbron en het zuinige gedrag.],
  ),
  caption: [Overzicht van de sensoren],
) <tbl:sensoren>

== Actuatoren

Naast de sensoren zijn er drie actuatoren (@tbl:actuatoren). Een WS2812B-ledje toont de status @ws2812b, een buzzer was bedoeld als alarm, en de RS485-uitgang stuurt de omvormer aan. De buzzer is op het eindproduct niet genriolt. Door de nieuwe invoerrechten van Europa en Nederland zou hij het product aanzienlijk duurder maken, en daarom is hij om kosten te besparen weggelaten. De plek op de PCB is wel aanwezig.

#figure(
  table(
    columns: (auto, 1fr, 1fr),
    align: left,
    [*Actuator*], [*Functie*], [*Opmerking*],
    [WS2812B-ledje],
    [Toont de status: opstarten, Wi-Fi, P1-gezondheid, koppelen, updaten en fouten.],
    [Aangestuurd via GPIO48.],

    [RS485-uitgang],
    [Bootst een energiemeter na (Modbus RTU), waarop de omvormer zijn teruglevering regelt.],
    [Belangrijkste uitgang van het product.],

    [Buzzer (MLT-5020)],
    [Geluidsalarm bij fouten.],
    [Geen gebruik van gemaakt, maar staat wel op de printplaat als mogelijkheid.],
  ),
  caption: [Overzicht van de actuatoren],
) <tbl:actuatoren>

#pagebreak()
== Overzicht van de componenten

@tbl:componenten toont de belangrijkste componenten, met hun functie. De datasheets van deze onderdelen staan in de bronnenlijst. (Sommige weerstandjes en condensatoren zijn buiten wegen gelaten aangezien dit niet erg van toepassing is om daarover toelichting te geven.)

#figure(
  table(
    columns: (auto, auto, 1fr),
    align: left,
    [*Nr.*], [*Component*], [*Functie*],
    [U2], [ESP32-S3-WROOM-1], [Microcontroller met Wi-Fi en USB],
    [U3], [TD301D485H], [Geïsoleerde RS485-module],
    [U4], [AP2112K-3.3], [LDO, 5 V naar 3,3 V],
    [D2], [WS2812B-2020], [Statusled],
    [BUZZER1], [MLT-5020], [Buzzer (niet bestukt)],
    [J1], [USB-C-aansluiting], [Voeding en USB],
    [J2], [P1-poort (4-pins)], [Ingang van de slimme meter],
    [D1, D3, D4], [MBR120VLSFT1G, B140], [Voedingsdiodes tegen terugvoeding],
    [TV2], [SMBJ5.0A], [Overspanningsbeveiliging],
    [Q1, Q2], [BSS138], [Niveauomzetting P1],
    [R4], [120 Ω], [RS485-afsluitweerstand],
    [BOOT1, RST1], [Drukknoppen], [Fabrieksreset en reset],
  ),
  caption: [Overzicht van de gerealiseerde componenten],
) <tbl:componenten>

// ============================================================
// 4. ARCHITECTUUR
// ============================================================

#pagebreak()

= Architectuur

Zodra de hardware vaststond, is vastgelegd wat elk onderdeel doet en hoe ze samenwerken. Dit hoofdstuk toont het goedgekeurde architectuurschema, het schema van het eindproduct en de diagrammen van het programma.

== Architectuurschema

Het goedgekeurde architectuurschema uit het projectplan staat in @fig:architectuur. De P1-meter levert het vermogen aan de ESP32, die via RS485 een energiemeter nabootst voor de omvormer. Status en vermogen worden via MQTT gedeeld, zodat het apparaat vanaf een telefoon te bedienen is.

#figure(
  image("./assets/overzicht.png", width: 100%),
  caption: [Goedgekeurd architectuurschema uit het projectplan],
) <fig:architectuur>

Tijdens de ontwikkeling is het systeem uitgebreid met een webapp, meerdere P1-bronnen, meerdere omvormerprofielen en een draadloze verbinding tussen twee apparaten (ESP-NOW). @fig:architectuur-eind toont de uiteindelijke opbouw. De data loopt van de P1-bronnen naar een manager die de laatste meting bewaart. Het SunSpec-onderdeel zet die meting om naar registers, en de Modbus-server beantwoordt daarmee de vragen van de omvormer. De webapp en MQTT lezen dezelfde data mee en laten de gebruiker het apparaat bedienen.

#figure(
  foto("Bijgewerkt architectuurschema van het eindproduct", hoogte: 6.5cm),
  caption: [Architectuur van het eindproduct],
) <fig:architectuur-eind>

== Activiteitendiagram

Het activiteitendiagram laat zien wat het programma doet (@fig:activiteit). Links staat het opstarten: verbinden met Wi-Fi en de MQTT-broker, het abonneren op het activatietopic en het starten van de P1- en RS485-verbinding. Rechts staat de lus die daarna continu draait. Als het apparaat actief is, wordt de P1-data gelezen. Is die ouder dan 5 seconden, dan volgt de fail-safe en wordt er 0 W gemeld, zodat de omvormer niet blijft teruglevereren op oude data. Is de data vers, dan wordt op het verzoek van de omvormer geantwoord met de SunSpec-meterdata.

#figure(
  grid(
    columns: (0.8fr, 1.2fr),
    column-gutter: 12pt,
    image("./assets/activity-diagram-startup.png", height: 8cm),
    image("./assets/activity-diagram-loop.png", height: 8cm),
  ),
  caption: [Activiteitendiagram van het opstarten (links) en de hoofdlus (rechts)],
) <fig:activiteit>

== Sequentiediagram

Het sequentiediagram in @fig:sequentie laat zien hoe de onderdelen met elkaar praten. Elke seconde stuurt de P1-module het actuele vermogen naar de ESP, en de ESP beantwoordt de vraag van de omvormer en publiceert het vermogen en de status naar MQTT. Via de telefoon kan de bridge aan- of uitgezet worden. De ESP meldt daarna de nieuwe status terug.

#wrapfig(
  image("./assets/sequencediagram.png", width: 100%),
  [Sequentiediagram van de communicatie],
  "fig:sequentie",
  [
    Er zijn twee foutsituaties in het diagram opgenomen. Ontvangt de ESP langer dan 5 seconden geen P1-data, dan gaat de omvormer op 0 W export en wordt de status `p1Error` gepubliceerd. Reageert de omvormer niet meer, dan wordt de status `transformerError` gepubliceerd. Op deze manier is altijd zichtbaar in welke toestand het apparaat zit, ook als niemand ernaar kijkt.

    Het diagram komt uit de eerste ontwerpfase. In het eindproduct komen daar nog meerdere P1-bronnen, de webapp en ESP-NOW bij, maar het principe van de dataflow is gelijk gebleven.
  ],
  breedte: 8cm,
  columns: (1fr, 1fr),
)

// ============================================================
// 5. ALGORITME
// ============================================================

#pagebreak()

= Algoritme en data

Dit hoofdstuk beschrijft hoe een P1-meting wordt omgezet in een meterwaarde voor de omvormer. Eerst komt de gebruikte data aan bod, daarna de veiligheidsfunctie en tot slot de communicatie met de omvormer.

== Gebruikte data

Elke P1-bron levert een meting in hetzelfde formaat, zodat de rest van het programma niet hoeft te weten waar de data vandaan komt. Bij een bedrade meter wordt eerst de CRC-16 van het DSMR-telegram gecontroleerd. Daarna worden de waarden omgezet @dsmr (@tbl:obis). Het vermogen is positief bij import en negatief bij export:

$ P = (P_"import" - P_"export") dot 1000 $

#figure(
  table(
    columns: (auto, 1fr, 1fr),
    align: left,
    [*OBIS-code*], [*Betekenis*], [*Verwerking*],
    [`1-0:1.7.0`], [Vermogen import (kW)], [Opgeteld bij het vermogen in W],
    [`1-0:2.7.0`], [Vermogen export (kW)], [Afgetrokken van het vermogen in W],
    [`1-0:1.8.1` en `1.8.2`], [Energie import (kWh)], [Tarief 1 en 2 samen],
    [`1-0:2.8.1` en `2.8.2`], [Energie export (kWh)], [Tarief 1 en 2 samen],
    [`0-1:24.2.1`], [Gas (m³)], [Laatste waarde, tijdstip overgeslagen],
    [`1-0:32.7.0` e.a.], [Spanning per fase], [In V],
    [`1-0:31.7.0` e.a.], [Stroom per fase], [In A],
  ),
  caption: [Gebruikte OBIS-codes],
) <tbl:obis>

== Veiligheidsfunctie

Als de P1-data ouder is dan 5 seconden, of als het apparaat is uitgezet, meldt de bridge 0 W aan de omvormer. De omvormer kan dan niet meer terugleveren op basis van verouderde data. De statusled kleurt rood als er langer dan 15 seconden geen P1-data is binnengekomen.

== Communicatie met de omvormer

Elke 250 ms bouwt het programma een lijst met registers op volgens de SunSpec-standaard @sunspec. Daarin staan de apparaatgegevens en de meterwaarden, met model 201 voor één fase en model 203 voor drie fasen. Voor Growatt-omvormers wordt een Eastron SDM630 nagebootst. De omvormer vraagt de registers op via Modbus RTU @modbus. De bridge controleert elk bericht met een CRC16 en beantwoordt leesopdrachten (functiecode 3 en 4).

Het apparaat zoekt zelf de juiste instellingen. Het Modbus-adres wordt overgenomen van het eerste geldige bericht, en de baudrate wordt automatisch herkend en daarna gecontroleerd met een echt Modbus-bericht.

// ============================================================
// 6. SOFTWARE
// ============================================================

#pagebreak()

= Software en code

Met de hardware en de architectuur vastgelegd kon de software gemaakt worden. Dit hoofdstuk beschrijft de keuze van de ontwikkelomgeving, de opbouw van de firmware en de webapp, MQTT, het open-sourcekarakter, het gebruik van AI en de codeconventies.

== Keuze van de ontwikkelomgeving

Voor de firmware zijn drie opties overwogen (@tbl:omgeving). Arduino is snel te starten, maar was voor dit project te hoog niveau. PlatformIO is een tijd gebruikt, maar gaf veel problemen met Python-pakketten die niet klopten, en dat kostte meer tijd dan het opleverde. ESP-IDF heeft native ondersteuning voor de ESP32-S3 en wordt door Espressif aangeraden voor productiehardware @espidf. Omdat dit product echt verkocht moet kunnen worden, is daarom voor ESP-IDF gekozen.

#figure(
  table(
    columns: (auto, 1fr, 1fr),
    align: left,
    [*Optie*], [*Voordeel*], [*Nadeel*],
    [Arduino], [Snel te starten], [Te hoog niveau, weinig controle],
    [PlatformIO], [Veel ondersteuning], [Problemen met Python-pakketten],
    [ESP-IDF], [Native ondersteuning en aangeraden voor productie], [Meer kennis nodig],
  ),
  caption: [Vergelijking van de ontwikkelomgevingen],
) <tbl:omgeving>

== Opbouw van de firmware

De firmware gebruikt FreeRTOS, zodat de P1-uitlezing, de Modbus-server, de webserver en MQTT naast elkaar kunnen draaien. De code is volledig bestandsgebaseerd opgebouwd. Een nieuwe P1-bron of een nieuw omvormerprofiel is een nieuw bestand met één regel in een lijst, waardoor alles herbruikbaar en makkelijk uit te breiden is. Bij elke keuze is gekeken of iets echt nodig was, zodat het geheel zo klein en dynamisch mogelijk bleef.

== Webapp

Het team is verdeeld over de frontend en de backend. Voor de webapp is Svelte gekozen @svelte, vanwege het lichte formaat en de bestaande kennis. De webapp is gebouwd als SPA en PWA. Alle verzoeken worden door één bestand afgehandeld en de PWA cachet alles, waardoor de pagina razendsnel lijkt, ook op een kleine microcontroller.

#wrapfig(
  image("./assets/webapp-status-page.png", width: 100%),
  [De webapp van OpenP1Bridge],
  "fig:webapp",
  [
    Voor de communicatie is gekozen voor WebSockets, omdat de webapp live data toont. Dit is het simpelst en het zuinigst voor een ESP32-S3. Het apparaat hoeft niet bij elk verzoek de HTTP-overhead uit te pakken, maar stuurt de data direct als broadcast naar iedereen die verbonden is. Iedereen krijgt zo tegelijk dezelfde waarden.

    In @fig:webapp is het dashboard te zien met het live vermogen en de grafieken. Daarnaast is er een overzicht van apparaten in het netwerk, een instellingenpagina, live logs, een updatepagina en een inlogscherm met toegangscode.
  ],
  uitlijning: top + right,
  breedte: 5cm,
)

== MQTT en Home Assistant

Voor MQTT is een aparte uitbreiding gemaakt die los staat van de rest van de code. Het apparaat publiceert het vermogen, de energiestanden, het gas en de status. De status wordt bewaard en heeft een last-will, zodat zichtbaar is wanneer het apparaat offline gaat. Het apparaat meldt zichzelf ook automatisch aan bij Home Assistant. Via het activatietopic kan de bridge op afstand worden aan- of uitgezet.

== Open source en updates

Het hele project is open source en te vinden op #link("https://github.com/HexiDevs/OpenP1Bridge"). Er zijn CI/CD-pipelines geschreven die de webapp en de firmware bouwen en testen, voor zowel de ESP32-S3 als de gewone ESP32. Bij een nieuwe versie worden de firmware, de printbestanden en de behuizing automatisch als release gepubliceerd. Gebruikers kunnen hun apparaat daardoor via OTA updaten, zonder het los te halen en met ESP-IDF te flashen.

== Gebruik van AI

Omdat één periode voor dit project erg kort is, is veel gebruikgemaakt van AI. Ongeveer 80% van de code is door AI geschreven. Het design van de frontend en de keuze van de technische stack zijn door ons zelf gemaakt. Dankzij kennis uit eerdere projecten is er een goed beeld van wat best practices zijn en wat niet, en die kennis is gedeeld met de AI om te beschrijven wat er voor ogen stond. De code is dus niet blindelings samengesteld. AI is gebruikt als gereedschap om het gewenste niveau haalbaar te maken.

== Codeconventies

In de code zijn vaste afspraken aangehouden. Headerbestanden beginnen met `#pragma once` en er wordt met twee spaties ingesprongen. Functies en variabelen zijn in `snake_case`, bestandsstatische variabelen beginnen met `s_` en constante tabellen met `k_`. Publieke functies beginnen met de naam van de module, zoals `p1_dsmr_parse`. Logging gebeurt met `ESP_LOGI`, `ESP_LOGW` en `ESP_LOGE` en foutcodes zijn van het type `esp_err_t`. Opmerkingen leggen uit waarom iets zo is, en niet alleen wat het doet.

Logica zonder hardware, zoals de DSMR-parser, staat in eigen bestanden en kan daardoor op een computer getest worden. De webapp is geschreven in TypeScript met Svelte 5, met kleine componenten, aparte stores en één bestand voor de WebSocket-client. Commitberichten volgen de vorm `feat(firmware): ...`, `fix(...)` of `chore: ...`.

// ============================================================
// 7. REALISATIE
// ============================================================

#pagebreak()

= Realisatie

Dit hoofdstuk beschrijft hoe het ontwerp een fysiek product is geworden: de productie van de printplaten, de assemblage, de behuizing en de punten die nog openstaan.

== Productie en assemblage

De printplaten zijn in China gemaakt. Er is overwogen om de assemblage daar ook te laten doen, zodat het product als geheel naar Nederland verzonden kon worden. Dat bleek duurder door de extended parts en de through-hole connectoren. Daarom is gekozen om de PCB zelf te assembleren. Er lagen al genoeg smd-weerstanden uit eerdere projecten, en uiteindelijk is voor ongeveer 100 euro aan onderdelen gekocht (Dit voor genoeg om 5 van deze apparaten te maken).

#grid(
  columns: (1fr, 1fr),
  column-gutter: 14pt,
  [
    #figure(
      image("./assets/geassembleert-product.png", width: 100%),
      caption: [Het geassembleerde product],
    ) <fig:assemblage>
  ],
  [
    #figure(
      image("./assets/workspace-setup.jpg", width: 100%),
      caption: [De werkplek voor assemblage en test],
    ) <fig:werkplek>
  ],
)

== Behuizing

Voor het apparaat is ook een behuizing ontworpen, bestaande uit een onderdeel en een deksel. Het ontwerp is parametrisch gemaakt in SolidCraft en op school 3D-gePCB (@fig:behuizing en @fig:printen).

#grid(
  columns: (1fr, 1fr),
  column-gutter: 14pt,
  [
    #figure(
      image("./assets/3d-model.png", width: 100%),
      caption: [Ontwerp van de behuizing],
    ) <fig:behuizing>
  ],
  [
    #figure(
      foto("Foto van het printen en de geprinte behuizing", hoogte: 5.5cm),
      caption: [Het printen van de behuizing],
    ) <fig:printen>
  ],
)

== Bekende beperkingen

Tijdens de realisatie zijn een aantal punten gevonden die nog aandacht nodig hebben. De PCB gebruikt de RS485-module in de uitvoering `-A`, terwijl de firmware een richtingspin (GPIO40) van de uitvoering `-E` verwacht. Dit staat in de documentatie van de firmware. De buzzer heeft nog geen software en is niet bestukt. De DRC-controle van de PCB geeft daarnaast nog 30 meldingen (19 fouten en 11 waarschuwingen) die nog moeten worden opgelost.

// ============================================================
// 8. TESTEN
// ============================================================

#pagebreak()

= Testen en verificatie

Om te controleren of het product werkt zoals bedoeld, zijn automatische tests en praktijktests gebruikt. Dit hoofdstuk beschrijft beide.

== Automatische tests

De onderdelen die zonder hardware te testen zijn, hebben eigen tests (@tbl:tests). Die draaien in de CI bij elke wijziging, samen met de controle op de webapp en de build van de firmware voor beide chips.

#figure(
  table(
    columns: (auto, 1fr, auto),
    align: left,
    [*Test*], [*Wat wordt gecontroleerd*], [*In CI*],
    [DSMR], [CRC, OBIS-codes, gas, spanning en stroom per fase], [Ja],
    [ESP-NOW-pakket], [Omzetten heen en terug, foute pakketten, koppelberichten], [Ja],
    [Modbus/SunSpec], [CRC, schaling, registeropbouw, vermogen met teken, energie], [Nog toe te voegen],
    [Webapp], [Vertalingen, typecontrole en productiebuild], [Ja],
    [Firmware-build], [ESP32-S3 en gewone ESP32], [Ja],
  ),
  caption: [Overzicht van de automatische tests],
) <tbl:tests>

== Praktijktest

#wrapfig(
  foto(
    "Bewijs van de praktijktest, bijvoorbeeld het SolarEdge-scherm of een grafiek van de teruglevering",
    hoogte: 5cm,
  ),
  [Resultaat van de praktijktest],
  "fig:praktijktest",
  [
    *Nog aan te vullen:* beschrijf hier de test met de echte SolarEdge-omvormer en de slimme meter. Vermeld wat is gemeten, wat de uitkomst was en of de teruglevering inderdaad werd beperkt. @fig:praktijktest laat het resultaat zien.
  ],
)

// ============================================================
// 9. CONCLUSIE
// ============================================================

#pagebreak()

= Conclusie en aanbevelingen

Dit hoofdstuk vat het project samen en geeft aan wat de volgende stappen zijn.

== Conclusie

Er is een werkend product gemaakt dat een Nederlandse slimme meter koppelt aan een zonne-omvormer, zonder dat er een extra energiemeter nodig is. Het project begon met een ESPHome-prototype en is uitgegroeid tot een eigen PCB, firmware, webapp en behuizing. Alles is open source en het apparaat kan via OTA worden bijgewerkt.

== Aanbevelingen

Als eerste is het verstandig om de RS485-module op de PCB en in de firmware op elkaar af te stemmen en de DRC-meldingen op te lossen. Daarnaast moet de Modbus-test aan de CI worden toegevoegd en moeten het activiteiten- en sequentiediagram worden bijgewerkt naar het eindproduct. Verder is het goed om meer omvormers te testen naast de SolarEdge, en om de buzzer opnieuw te bekijken als de kosten dalen.

== Reflectie

In deze paragraaf mag in de ik-vorm worden geschreven. *Nog aan te vullen:* wat ging goed, wat was lastig (zoals de Modbus-verbinding en PlatformIO), en wat is geleerd over samenwerken met AI en over hardwareontwerp.

// ============================================================
// BRONNEN
// ============================================================

#pagebreak()

#show bibliography: it => {
  set par(hanging-indent: 0.5in, first-line-indent: 0pt)
  it
}

#bibliography("bronnen.bib", title: "Bronnen", style: "apa")

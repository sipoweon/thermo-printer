# ThermoCam – Sofortbildkamera mit Thermodrucker

Firmware für das **Elecrow AI Camera Module** (ESP32-S3R8, 2-MP-Kamera, 1,83"-Touchdisplay),
die einen günstigen **Bluetooth-Thermodrucker** aus der „Fun Print"-Familie (hier: C15 Toy
Instant Printer) direkt ansteuert. Das Ziel: schnell fotografieren, sofort drucken.

**Phase 1 (dieses Repo):** Der Drucker bleibt zusammengebaut. Das ESP32 verbindet sich per BLE
wie die Fun-Print-App. **Phase 2:** eigenes 3D-gedrucktes Gehäuse (siehe unten).

```
 ┌──────────────── Elecrow AI Camera ───────────────┐        BLE        ┌──────────────┐
 │ GC2145 ─► Vorschau im Thermo-Look ─► Auslösen    │  ───────────────► │  C15 / Fun   │
 │                 Core 1                 │         │   0xAE30-Dienst   │  Print-      │
 │                                        ▼         │                   │  Drucker     │
 │      Core 0: Warteschlange ─► Rastern 384 px ─► V5G/V5X-Protokoll    │  (384 Punkte)│
 └──────────────────────────────────────────────────┘                   └──────────────┘
```

## Funktionen

- **Vorschau zeigt, was gedruckt wird:** Live-Bild wird mit derselben Pipeline wie der Druck
  gerastert und in Papier-/Tintenfarben angezeigt – im Vollbild. Die Kamera startet ohne
  Bedienelemente, ein Tipp blendet sie ein; nach 2 s ohne Berührung verschwinden sie wieder.
- **Schnelles Auslösen:** Das Foto ist das gerade angezeigte Kamerabild (keine Umschaltung
  der Auflösung). Bis zu **4 Fotos warten in der Warteschlange**, während der Drucker
  arbeitet – du kannst also direkt weiter fotografieren. Rastern und Senden laufen auf dem
  zweiten Kern, die Vorschau ruckelt dabei nicht.
- **Druckformate:** **Full** (Vollbild) wie das Display (6:5 quer gehalten, 384×454, Standard),
  **Square** 1:1 (384×384) und **Wide** 12:5 – zwei Vollbilder nebeneinander als langer
  Streifen (384×908). Hochkant gehalten heißen sie 5:6 und 5:12.
- **Vier Looks = vier Rasterverfahren:** Atkinson (kontrastreich), Stucki (weiche Verläufe),
  Blue Noise (gleichmäßig, ohne Muster), Halftone (runde Punkte wie im Zeitungsdruck).
- **Tonwert für Thermopapier:** Auto-Kontrast (Histogramm), Helligkeit, Kontrast, Gamma
  (gleicht den „Punktzuwachs" des Thermodrucks aus), Schärfe.
- **Drucker-Automatik:** sucht kompatible Drucker, verbindet sich, merkt sich den Drucker,
  verbindet neu nach Abbruch. Protokoll (V5G/V5X) wird automatisch erkannt.
- **2×-Zoom** durch doppeltes Tippen aufs Bild.
- **Belichtungskorrektur** ±3 Blenden mit [− ☀ +] direkt im Sucher, **Querformat** als
  Standard (alles gedreht, hochkant wählbar), **Auslöseton** über den eingebauten Lautsprecher
  (fünf klassische Verschlussgeräusche zur Auswahl).
- **Ein/Aus mit der AI-Taste:** 1 s halten = aus, ein Klick = an.
- **Externer Auslöser** (optional) an der UART-Buchse, ohne an der winzigen AI-Taste zu löten.
- **Akku-Anzeige** für Drucker und Kamera in der Vorschau, mit Ladeanzeige (Kamera-Akku nur
  mit nachgerüstetem Messchip, siehe „Akku der Kamera“).
- **Letztes Bild drucken**, Testdruck (bei V5X mit Streifen für Druckdichte 1–5), Papier vorschieben, Blitz/Dauerlicht über die Zusatz-LED.
- **Englische Oberfläche** auf dem Display und auf der Handy-Seite.
- **Einstellen am Handy:** Die Kamera öffnet auf Wunsch ein eigenes WLAN und zeigt einen
  QR-Code. Auf der Handy-Seite lassen sich alle Einstellungen bequem ändern (die Vorschau auf
  der Kamera zeigt die Wirkung sofort), Fotos fernauslösen (die Lampe blitzt kurz zur
  Bestätigung) und **Bilder vom Handy drucken**.
- **Alle Fotos auf microSD:** jedes Foto farbig als JPG, auf Wunsch zusätzlich das gedruckte
  Schwarzweißbild als BMP – gespeichert im Hintergrund, ohne das Auslösen zu bremsen.

## Bedienung

Die Vorschau füllt das ganze Display, und im Format **Vollbild** (Standard) wird genau
dieser Ausschnitt gedruckt (384 × 454 Punkte, gleiches Seitenverhältnis wie das Display).
Bei anderen Formaten ist der Bereich außerhalb des Drucks abgedunkelt. Die Bedienelemente
sind groß und halten Abstand zu den runden Display-Ecken:

Standard ist **quer** (Kamera gegen den Uhrzeigersinn gedreht):

```
   [☰]    ● MX06    [− ☀ +]     ← Belichtung (Sonne = Belichtung, kein Zoom)
        🔍 2x tippen      +1      ← Zoom-Hinweis / aktuelle Korrektur (nur wenn nicht 0)

   [‹]    •••• Atkinson      [›]
```

Hochkant steht der Druckerstatus in der zweiten Zeile links.

| Aktion | Wirkung |
|---|---|
| **AI-Taste** (GPIO0) kurz | Foto aufnehmen und drucken (gedruckt wird beim Loslassen) |
| **AI-Taste** 1 s halten | ausschalten (das Foto dieses Drucks wird verworfen) |
| **AI-Taste** im ausgeschalteten Zustand | einschalten |
| **Externer Auslöser** (optional, UART-Buchse) | wie die AI-Taste, auch zum Einschalten, siehe „Externer Auslöser“ |
| Vorschau antippen | Bedienelemente aus-/einblenden (nach dem Einschalten ausgeblendet) |
| **‹ / ›** unten | vorheriger / nächster **Look** (auch: Look-Anzeige antippen) |
| **☰** oben links | Menü (Menu): Karten Phone, Look, Image & Print, Camera, SD card, Printer |
| **− ☀ +** oben rechts | Belichtungskorrektur, eine Blende pro Tipp (−3 … +3) |
| Doppelt aufs Bild tippen | Zoom 2x an/aus (auch: „tap 2x“ antippen, Menu → Image & Print, Handy-Seite) |
| Status oben in der Mitte | Drucker suchen / wählen |
| Wischen links/rechts | Look wechseln |
| Wischen hoch/runter | Belichtung +/− (eine Blende je Wisch) |

Status: grüner Punkt = verbunden, gelb = suche/verbinde, blau = druckt; blaue Zahl =
Fotos in der Warteschlange. Status und Zoom-Hinweis sind zwei gleich große Pillen, die nicht
über die Knöpfe wachsen (quer zusammen mittig zwischen Menüknopf und Belichtung); passt der Text nicht (quer mit Warteschlange oder Akku), bleibt nur
der farbige Punkt. Das ☰-Symbol leuchtet orange, solange das WLAN an ist.

**Zoom 2x:** Gedruckt wird die Bildmitte, halb so breit und halb so hoch, auf Druckgröße
vergrößert. Das Bild ist dadurch etwas weicher; nach dem Rastern fällt das auf dem
Thermopapier wenig auf. Unter dem Druckerstatus steht „tap 2x“; ist der Zoom an, steht
dort orange „Zoom 2x“. Im Vollbild (Bedienelemente ausgeblendet) gibt es keinen Hinweis –
den Zoom sieht man am Bild. Nach dem Einschalten ist der Zoom immer aus.
Der Touch wird mehrmals pro Sucherbild abgefragt, damit der kurze Abstand zwischen zwei
Tipps nicht verloren geht.

Den Zoom direkt am Sensor einzustellen (Mitte 640 × 480 ohne Verkleinerung, das wäre
schärfer) wurde ausprobiert und wieder entfernt: Der Sensor lieferte dann die Bilder so
schnell, dass fast nur noch unvollständige Bilder ankamen und der Sucher stehen blieb.

**Akku des Druckers:** Neben dem Druckernamen erscheint ein Batteriesymbol. Drucker der
V5X-Familie (z. B. MXW01) melden den Füllstand in Prozent, das Symbol zeigt ihn an. Die
klassischen V5G-Drucker (GB01, MX06 …) melden laut den bekannten Protokollbeschreibungen nur
„Battery low“: Dann wird das Symbol rot und es kommt einmal ein Hinweis. Die Kamera fragt
den Status im Leerlauf jede Minute ab. Alle Meldungen des Druckers stehen im seriellen
Monitor (`[printer] Meldung: …`) – falls ein Drucker doch mehr verrät, lässt es sich dort
herausfinden.

**Laden:** Über die USB-C-Buchse lädt der Akku immer, ob die Kamera an oder aus ist. Das
macht der Ladechip allein, ohne Firmware. Eingeschaltet geht ein Teil des Stroms an die
Kamera, das Laden dauert dann länger. Die rote Power-LED hängt an der 3,3-V-Versorgung, die
nie abschaltet. Sie leuchtet deshalb auch ausgeschaltet und zieht dabei etwa 0,3 mA, etwa so
viel wie der ESP32 im leichten Schlaf. Wer den Strom sparen will, lötet die LED D6 oder ihren
Vorwiderstand R43 (5,1 kΩ) aus.

**Akku der Kamera:** Die Elecrow-Platine misst ihren Akku nicht. Der Ladechip (TP4059)
meldet „lädt“ und „voll“ nur an die zweifarbige LED auf der Platine, und die Akkuspannung
führt an keinen ESP32-Pin. Für eine Anzeige braucht es einen kleinen Akku-Messchip
**MAX17048** (oder MAX17049), z. B. das Breakout von Adafruit (Produkt 5580). Die Firmware
findet ihn beim Start selbst (I2C-Adresse 0x36). Dann zeigt die zweite Pille unter dem
Druckerstatus rechts ein Kamera-Symbol mit Batterie:

- **Füllstand:** in fünf Stufen im Symbol, rot unter 15 %.
- **Laden:** grün mit gelbem Blitz, solange der Akku messbar voller wird (über etwa 2 % pro
  Stunde). Ist er voll, verschwindet der Blitz.
- **Platz:** Hochkant wie quer entfällt dafür der Text „tap 2x“, die Lupe bleibt.

Anschluss (die Pads P1–P4 sind 1,5 mm groß und liegen am Platinenrand):

| Messchip | Kamera |
|---|---|
| GND | P2 (Masse) |
| VIN (Versorgung der I2C-Pegel) | P1 (3,3 V) |
| SDA | P3 (GPIO16) |
| SCL | P4 (GPIO15) |
| Akku + / − | parallel zum Akku: die beiden Akku-Leitungen anzapfen oder den Akku über den Chip anschließen |

Wichtig: Die I2C-Leitungen des Moduls dürfen nur auf 3,3 V hochgezogen sein. Bei Modulen, die
SDA/SCL auf die Akkuspannung (bis 4,2 V) ziehen, deren Pull-up-Widerstände entfernen. Beim
Adafruit-Modul geht das über VIN, das deshalb an 3,3 V gehört.

**Belichtung:** Die Korrektur gilt für alle Looks. Nach dem Einschalten steht sie immer auf 0. Ist sie nicht 0,
leuchtet die Sonne orange und der Wert (z. B. `+1`) steht darunter. Sie wirkt wie eine
längere/kürzere Belichtung: „+“ macht Mitteltöne heller und lässt helle Stellen ausfressen,
„−“ umgekehrt – anders als „Brightness“ im Look, die alles gleichmäßig verschiebt.
Deshalb gehört sie nicht zum Look: Der Look ist der Stil, die Belichtung passt das Bild an
das Licht der Situation an, wie das Belichtungsrad an einer Kamera.
**Letztes Bild drucken** gibt es im Menü (Printer → „Print last image“) und auf der
Handy-Seite.

**Format Wide:** Der Sucher zeigt einen breiten Streifen, oben und unten abgedunkelt. Gedruckt
wird er über die doppelte Länge eines Vollbilds (384 × 908 Punkte, ca. 11 cm). Dafür nutzt
er nur einen schmalen Teil des Kamerabilds (ca. 200 × 480 Pixel) und wirkt deshalb etwas
weicher als Vollbild.

**Druckdichte (1–5):** wie heiß der Druckkopf wird. 1 = sehr hell, 3 = normal, 5 = satt
schwarz. Mehr Hitze gibt tieferes Schwarz, feine Grautöne laufen dann aber eher zu. Welche
Stufe zum eingelegten Papier passt, zeigt der Testdruck.

**Nur bei V5X-Druckern einstellbar.** Bei V5G-Druckern ist die Druckdichte gesperrt (an der
Kamera grau mit „auto“, am Handy ausgegraut): Ein Diagnosedruck mit dem C15 (meldet sich als
MX06) hat gezeigt, dass er keinen der Hitze-Befehle beachtet – weder `F2` (Dichte 50 / 180 /
gar nicht gesendet) noch `AF` (Energie 3000 / 30000), `A4` (Schwärzung), das Motortempo
(`BD` 8 / 60) oder den Textmodus (`BE 01`). ThermoCam schickt bei V5G deshalb immer die Werte
der Fun-Print-App für „normal“ (`F2` 180, `A4` 3, `AF` 10000). Ist kein Drucker verbunden,
zählt die Protokollwahl im Menü Printer (nur „V5X“ schaltet die Dichte frei).
Bei V5X geht die Dichte als eigener Befehl (`A2`, 0x58–0x62) an den Drucker.

Genauso verhält sich der **SC03h** (Tiny-Familie, siehe unten): Eine Hitze-Diagnose mit zehn
Streifen (`A4` 1 / 5, `AF` 3000 / 60000, Tempo 8 / 60, `F2` 200, Textmodus, mit und ohne
`A3`/`A6`-Lattice) sah in allen Streifen gleich aus. Er bekommt deshalb immer die Werte der
Tiny-Print-App (`A4` 3, `AF` 20000, ohne `F2` und ohne `A3`/`A6`-Lattice). Die Diagnose ist
danach wieder aus dem Menü geflogen; zum Prüfen eines Druckers reicht der Testdruck.

Dabei fiel außerdem auf: **Nach einer Pause druckt der kalte Druckkopf die ersten
Millimeter deutlich blasser** (auf dickem Papier fast unsichtbar), danach bleibt die
Schwärzung gleich. Der Testdruck beginnt deshalb mit einem schwarzen Balken, der den Kopf
vorwärmt.

Auf dem Gerät und am
Handy steht die Erklärung direkt bei der Einstellung (ebenso bei Drucktempo, Abreißrand und
Format).

**Ausrichtung:** Standard ist „Landscape“ (Kamera gegen den Uhrzeigersinn gedreht,
Oberkante zeigt nach links). Menu → Camera → **Orientation** stellt „Portrait“ ein. Das Sucherbild muss dafür nicht gedreht werden – Kamera und Display drehen sich
ja gemeinsam. Gedreht werden alle Bedienelemente, Menüs und das Antippen/Wischen. Gedruckt
wird wie immer über die Papierbreite; dreht man den Streifen, ist es ein Querformat-Foto.
Die Fotos auf der SD-Karte werden gedreht gespeichert, damit sie am Rechner aufrecht stehen.
Automatisch drehen geht nicht: Die Platine hat keinen Lagesensor. Mit einem kleinen
Beschleunigungssensor am I2C-Anschluss (P1–P4) ließe sich das nachrüsten.

**Ein/Aus:** AI-Taste 1 s halten – nach 0,4 s erscheint „Powering off …“ mit Fortschritt,
loslassen bricht ab. Danach sind Display, WLAN und Bluetooth aus und die Kamera im leichten
Schlaf. Zum Einschalten die AI-Taste oder den externen Auslöser **einmal klicken**: Die
Kamera startet beim Loslassen neu. GPIO0 ist der Boot-Pin, wäre er beim Neustart
noch gedrückt, bliebe der ESP32 im Flash-Modus hängen. Reset schaltet ebenfalls ein. Das
Druckbild einer langen Betätigung wird nicht gedruckt. Wer die Taste nach dem Einschalten noch hält, löst dadurch kein Foto aus.

**Externer Auslöser:** Die AI-Taste sitzt winzig auf der Platine. Ein großer Taster lässt
sich stattdessen an die 4-polige UART-Buchse J5 anschließen (HY2.0, 2,0 mm Raster,
Durchsteckmontage):

| J5 | Signal | Taster |
|---|---|---|
| Pin 1 | Masse | Kontakt 1 |
| Pin 2 | 5-V-Eingang (lädt den Akku) | **nicht anschließen** |
| Pin 3 | RX → Pegelwandler → GPIO44 | Kontakt 2 |
| Pin 4 | TX | **nicht anschließen** |

Pin 1 findet der Durchgangsprüfer: Er piept gegen das Metall der USB-C-Buchse. Einstellen
muss man nichts. Der Taster wirkt genau wie die AI-Taste: auslösen, 1 s halten = aus, ein
Klick = an.

- **Warum leichter Schlaf:** GPIO44 kann den ESP32 nicht aus dem Tiefschlaf wecken, deshalb
  ist „aus“ ein leichter Schlaf (WLAN und Bluetooth aus). Der ESP32 allein zieht dabei etwa
  0,25 mA, grob doppelt so viel wie die ganze Platine vorher im Tiefschlaf. Ein Akku mit
  1000 mAh hält ausgeschaltet so eher 2–3 Monate (geschätzt, nicht gemessen). Hängt beim
  Ausschalten der Funk (etwa mitten im Druck), fällt die Kamera in den Tiefschlaf zurück.
  Dann weckt nur die AI-Taste oder Reset.
- **Kein serieller Eingang mehr:** Die Ausgabe im seriellen Monitor bleibt, Eingaben über RX
  zählen als Tastendruck. Die Firmware liest keine Eingaben, daher stört das normal nicht.
- **USB:** An RX hängt auch der USB-Seriell-Chip (CH340). Steckt USB, hält er die Leitung
  auf High, ein Tastendruck zieht seinen Ausgang kurz gegen Masse. Kurzes Drücken ist
  unkritisch, beim Flashen aber nicht drücken. Ohne USB liegen an Pin 3 etwa 3,3 V
  (gemessen: 3,28 V).

**Auslöseton:** Verschlussgeräusch über den eingebauten Lautsprecher; Menu → Camera →
**Shutter sound** wählt aus einer Liste, beim Antippen ist der Ton gleich zu hören:

| Ton | Klang |
|---|---|
| Off | still |
| Click | einfacher Verschluss, auf und zu (Standard) |
| SLR | Spiegelreflex: Spiegel schlägt hoch, Verschluss, Spiegel zurück |
| Rangefinder | leises, feines Klicken eines Zentralverschlusses |
| Instant | Klick, dann surrt der Motor das Bild heraus (0,8 s) |
| Wind-on | Klick, dann Filmtransport mit Sperrklinke |

Die Geräusche werden beim Start bzw. bei der Auswahl berechnet (keine Audiodateien). Der
Verstärker ist nur während des Tons eingeschaltet.

**Menü:** Die Oberfläche auf dem Display und auf der Handy-Seite ist englisch. Die Startseite
zeigt sechs Karten mit dem aktuellen Stand darunter: **Phone** (QR-Code fürs Einstellen am
Handy), **Look**, **Image & Print** (Exposure, Format, Print density, Print speed, Tear-off
margin in mm (0–30, Standard 5 mm), Zoom 2x, Mirror, Upside down), **Camera** (Orientation, Shutter sound, Light, Display
brightness (1–10), Camera clock, Power off), **SD card** und **Printer**
(Test print, Feed paper, Print last image, Find printer, Protocol, Forget
printer). Eine Karte antippen öffnet ihre kurze Liste, längere Listen scrollen mit dem
Finger. Zahlenwerte öffnen eine eigene Seite mit großen **−** / **+**-Tasten. Bei den
Werten des Looks (Brightness, Contrast, Gamma, Sharpness) läuft dahinter das Sucherbild
weiter, unten liegt nur ein schmales Feld mit − Wert + – die Wirkung ist sofort zu sehen.
Auswahlen Auswahlen (Look, Format, Print speed, Shutter sound, Light, …) öffnen eine Liste, in
der die aktuelle Wahl markiert ist – antippen wählt. Schalter (On/Off) wechseln direkt.
„Back“ führt Seite für Seite zurück. Ein Druck auf den Auslöser im Menü führt nur zurück
zum Sucher; das Foto macht erst der nächste Druck.

### Looks

Es gibt vier feste **Looks**, je eines der vier Rasterverfahren, die sich sichtbar
unterscheiden. Name und Raster eines Looks stehen fest; einstellbar bleiben je Look
Helligkeit, Kontrast, Gamma, Schärfe und Auto-Kontrast (Menu → Look oder Handy, Tab
**Looks**). Wechseln mit ‹ › im Sucher.

| Look | Wirkung |
|---|---|
| Atkinson | gibt nur 6/8 des Rundungsfehlers weiter: kräftig, helle und dunkle Bereiche kippen nach Weiß/Schwarz – klassischer Mac-Look |
| Stucki | ganzer Fehler auf 12 Nachbarn verteilt: genaue Grautöne, weichste Verläufe, etwas weniger scharf |
| Blue Noise | gleichmäßiges Korn ohne Muster und Würmer, wie Filmkorn |
| Halftone | runde Punkte im 45°-Raster (~36 lpi) wie im Zeitungsdruck – Retro |

Blue Noise und Halftone sind Schwellenmatrizen; `tools/gen_dither_tables.py` erzeugt sie
(`ThermoCam/src/dither_tables.h`). Bayer und Threshold gibt es als Look nicht mehr; ältere
gespeicherte Looks bekommen beim Update wieder ihr festes Raster und ihren festen Namen.

**Look zurücksetzen** („Reset look“ auf der Handy-Seite unter den Look-Reglern oder Menu → Look, dort zweimal
tippen) stellt Helligkeit, Kontrast, Gamma, Schärfe und Auto-Kontrast des gewählten Looks
wieder auf die Werkswerte.

### Einstellen am Handy

1. **☰** → Karte **Phone** – das Display zeigt einen QR-Code.
2. QR-Code mit der Handy-Kamera scannen → „Mit WLAN ThermoCam-xxxx verbinden".
3. Sobald das Handy verbunden ist, zeigt das Display einen **zweiten QR-Code** – auch den mit
   der Handy-Kamera scannen. Die Seite öffnet sich dann im normalen Browser (Safari/Chrome).
   Alternativ `http://192.168.4.1` von Hand eingeben.
4. Sobald die Seite offen ist, springt die Kamera zurück zur Live-Vorschau – Änderungen am
   Handy sind dort sofort zu sehen.

Die Seite ist wie die Kamera aufgebaut, mit vier Tabs unten:
**Camera** (Drucker-Status, Look ‹ ›, Belichtung − ☀ +, großer Auslöser, Print last image / Feed
paper / Test print), **Looks** (Look wählen, Brightness, Contrast, Gamma, Sharpness),
**From phone** (Bild vom Handy drucken) und **Settings** (Image & Print, Camera,
SD-Karte, Drucker, WLAN beenden, Ausschalten).

**Vollbild:** Unter Android geht die Seite beim ersten Antippen in den Vollbildmodus.
Safari auf dem iPhone kann das nicht. Dort über Teilen → **„Zum Home-Bildschirm“** ein
App-Symbol anlegen: Von dort startet die Seite ohne Browserleisten, solange das Handy mit
dem Kamera-WLAN verbunden ist.

Warum zwei Codes? Würde sich die Seite von selbst öffnen (wie ein Hotel-WLAN-Login), liefe
sie in einem Mini-Fenster, in dem man keine Fotos auswählen kann. Die Kamera meldet dem
Handy deshalb „Internet ok“, und die Seite wird im richtigen Browser geöffnet.

Das WLAN-Passwort wird einmal zufällig erzeugt und bleibt gleich, das Handy verbindet sich
später also wieder von selbst. Das WLAN schaltet sich ab über „Turn off Wi-Fi" (Handy),
„Wi-Fi off" (Kamera) oder nach 10 Minuten ohne verbundenes Handy. Solange es läuft, steht
das ☰-Symbol orange. WLAN und Bluetooth teilen sich die Antenne – Drucke können
währenddessen etwas länger dauern.

**Bild vom Handy drucken:** „Choose photo“ → das Handy verkleinert es auf 384 Punkte Breite
(„Print landscape photos lengthwise“: um 90° gedreht über die Papierlänge, also größer) und schickt es als Graustufenbild; gerastert wird auf
der Kamera mit dem aktuellen Look.

### Fotos auf der microSD-Karte

Karte (FAT32) einstecken – jedes Foto wird automatisch gespeichert:

```
ThermoCam/IMG_0001.jpg        Farbfoto, Bildausschnitt des Formats in Kameraauflösung
ThermoCam/IMG_0001_druck.bmp  genau das gedruckte Schwarzweißbild (384 Punkte breit, 203 dpi)
```

Menu → **SD card → Save**: *Off*, *Photo* (nur JPG) oder *Photo+print* (Standard).
Die Nummerierung zählt nach dem höchsten vorhandenen Bild weiter. Eine später eingesteckte
Karte wird beim nächsten Foto (spätestens nach einer Minute) oder über **Karte prüfen**
erkannt. Auf der Handy-Seite steht, wie viele Bilder auf der Karte sind und wie viel Platz
frei ist. Bilder vom Handy werden nicht gespeichert (die hast du ja schon).

## Bauen und Flashen

Der Ordner `ThermoCam/` ist ein normaler Arduino-Sketch (`ThermoCam.ino` + `src/`). Er lässt
sich mit der **Arduino IDE** (empfohlen) oder mit **PlatformIO** bauen.

### Arduino IDE (empfohlen)

1. [Arduino IDE 2](https://www.arduino.cc/en/software) installieren.
2. **Boardverwalter** (linke Leiste, Board-Symbol): nach `esp32` suchen und
   **„esp32 by Espressif Systems"** in Version **3.3.x** installieren.
3. **Bibliotheksverwalter** (Bücher-Symbol): **LovyanGFX** (von lovyan03) und
   **NimBLE-Arduino** (von h2zero, Version 2.x) installieren.
4. **Datei → Öffnen…** → `ThermoCam/ThermoCam.ino`.
5. Unter **Werkzeuge** einstellen:

   | Einstellung | Wert |
   |---|---|
   | Board | ESP32S3 Dev Module |
   | USB CDC On Boot | Disabled |
   | CPU Frequency | 240 MHz |
   | Flash Mode | QIO 80 MHz |
   | Flash Size | 16 MB (128 Mb) |
   | Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
   | PSRAM | OPI PSRAM |
   | Upload Speed | 921600 |
   | Port | der Port des Boards (z. B. `/dev/cu.usbserial-…` / `COM5`) |

   Die Firmware ist ca. 2,3 MB groß, das Standard-Partitionsschema (1,2 MB) reicht **nicht**.
6. **Hochladen** (Pfeil-Symbol). Danach **Werkzeuge → Serieller Monitor**, 115200 Baud.

### PlatformIO

`platformio.ini` nutzt die **pioarduino**-Plattform (Arduino-ESP32 3.x – Elecrow selbst
nutzt 3.2), 16 MB Flash, OPI-PSRAM. Abhängigkeiten: LovyanGFX 1.2.36, NimBLE-Arduino 2.5.2.
pioarduino braucht ein Python **mit `lzma`-Modul**; das von der VS-Code-Erweiterung
mitgebrachte Python hat das auf manchen Macs nicht.

```bash
pio run -t upload
```

```bash
pio device monitor
```

### Updates einspielen (empfohlen)

Einmal einrichten:
1. Projekt per **git clone** holen (nicht als ZIP), damit Updates mit `git pull` kommen.
2. `platformio_local.example.ini` als **`platformio_local.ini`** kopieren und den Port des
   Boards eintragen (`ls /dev/cu.*`). Diese Datei verwaltet Git nicht – sie bleibt bei
   Updates erhalten.

Danach ist jedes Update ein Befehl im Projektordner (holt die neue Version, baut, lädt hoch
und öffnet den seriellen Monitor; beenden mit Strg+C):

```bash
./update.sh
```

Nur die eigenen lokalen Änderungen hochladen, ohne `git pull`: `./update.sh --no-pull`.

### Falls das Board beim Flashen nicht erkannt wird

AI-Taste (= BOOT/GPIO0) gedrückt halten, kurz Reset drücken, loslassen, erneut hochladen.

**macOS:** Der USB-Seriell-Chip des Boards ist ein **WCH CH340** (USB-ID `1a86:7522`). Diese
Variante braucht den WCH-Treiber („CH34XSER_MAC" von wch-ic.com): `CH34xVCPDriver.app` in
den Ordner *Programme* legen, öffnen, *Install*, dann unter *Systemeinstellungen → Allgemein →
Anmeldeobjekte & Erweiterungen → Treibererweiterungen* freigeben und neu starten. Danach
erscheint das Board als `/dev/cu.wchusbserial…`. Ein `/dev/cu.usbmodem…` ist **nicht** das
Board (z. B. ein Monitor). Den Port in `platformio_local.ini` als
`upload_port`/`monitor_port` eintragen.

### Tests am PC

Protokoll, Bildverarbeitung und das Übernehmen alter Einstellungen sind
plattformunabhängig und werden am PC getestet – die Pakete werden gegen die Bytefolgen der
Reverse-Engineering-Projekte geprüft:

```bash
./test/host/run.sh
```

## Erste Inbetriebnahme

1. Drucker einschalten (Fun-Print-App auf dem Handy schließen – der Drucker nimmt nur
   eine Verbindung an).
2. ThermoCam starten. Sie sucht automatisch nach Druckern, die den Dienst `0xAE30/0xAF30`
   anbieten oder einen bekannten Namen haben, und merkt sich den ersten Treffer. Ist der
   gespeicherte Drucker nicht zu sehen, nimmt sie den stärksten anderen und merkt sich dann
   diesen. Alle gefundenen Geräte stehen im seriellen Monitor (`[printer] gefunden: …`).
   Wird nichts gefunden: Status oben in der Mitte antippen → Liste aller BLE-Geräte → Drucker
   antippen (Einträge mit ✓ sehen kompatibel aus).
3. **Menu → Printer → Test print.** Ein schwarzer Kopfbalken (wärmt den Druckkopf vor),
   darunter ein Streifen mit Graustufen, Vollschwarz, Haarlinien und kleiner Schrift
   (ca. 9 mm), immer mit Stucki und neutraler Tonkurve gerastert, unabhängig vom Look. Bei
   V5X-Druckern sind es fünf Streifen mit **Druckdichte 1 bis 5**, die eingestellte ist
   markiert. Jeder Streifen ist dann ein eigener Druckauftrag (die Dichte wird pro Auftrag
   gesetzt), ohne Vorschub dazwischen; die Kamera schiebt sie nach, sobald in der
   Warteschlange Platz ist. Richtig ist die niedrigste Dichte, bei der das Schwarz satt ist,
   ohne dass die dunklen Stufen und die Linien zulaufen. Der Testdruck ersetzt nicht das
   „letzte Bild“.
4. Im seriellen Monitor steht, welches Protokoll erkannt wurde, z. B.
   `verbunden mit C15, MTU 247, Protokoll V5X, AE03 ja`.

Getestet: Der **C15 toy instant meldet sich als `MX06` und spricht V5G** (MTU 248,
Druck eines Hochformat-Fotos ≈ 2,7 s). `MX06` ist fest als V5G eingetragen, die Probe
beim Verbinden entfällt.

## Recherche: Wie funktionieren die „Fun Print"-Drucker?

Diese Drucker (oft als „Cat Printer" verkauft: GB01, MX05/06/10, MXW01, viele
Kinder-Sofortbildkameras) sprechen kein ESC/POS, sondern ein eigenes BLE-Protokoll. Die
Fun-Print-App (Android-Paket `com.fun.mxw`) bedient laut TiMini-Print zwei Familien:

**Gemeinsam:** BLE-Dienst `0xAE30` (manchmal `0xAF30`), Schreiben auf `0xAE01`,
Antworten/Notifications auf `0xAE02`. Rahmen:
`Präfix(2) | Befehl | 00 | Länge(LE, 2) | Nutzdaten | CRC-8 | FF`.
CRC-8: Polynom 0x07, Startwert 0, nur über die Nutzdaten. Bildzeilen haben 384 Punkte =
48 Byte, **LSB zuerst**, 1 = schwarz.

**V5G** (Präfix `51 78`, klassische Cat Printer):
`A3` Status → `A4` Schwärzung (0x31–0x35) → `A6` „Lattice"-Start → `AF` Energie →
`BE 00` Bildmodus → `BD` Motortempo → je Zeile ein `A2`-Paket → `BD` → `A1` →
`A6` „Lattice"-Ende → `A3`. Flusskontrolle: Notification `AE 10` = Pause, `AE 00` = weiter.
Status-Byte: 0x01/0x09 kein Papier, 0x04 überhitzt, 0x08 Akku schwach.

**V5X** (Präfix `22 21`, neuere Geräte wie MXW01, C17, viele Kinderkameras):
- Verbindung: `B1` (Firmware-Info; letzte Ziffer = Druckkopftyp).
- Der Drucker kann eine **Signatur-Challenge `B3`** (10 Byte) schicken – Antwort ist ein
  HMAC-SHA256 mit einem zeitabhängigen Schlüssel (in `protocol.cpp` implementiert).
- Druck: `A2` Dichte (0x58…0x62) → `A9` Start (Höhe, 0x30 = 48 Byte/Zeile, Modus; **ohne**
  CRC/FF) → Drucker antwortet `A9 00` (OK) oder `A9 01` (beschäftigt, wiederholen) →
  **gesamtes Raster am Stück über `0xAE03`** → `AD` Abschluss. Während des Drucks meldet
  der Drucker `A1`-Status (Zustand, Akku, Temperatur, Fehler).
- Wichtig: `A3` mit `22 21`-Präfix bewegt bei V5X das Papier – nicht zum Statusabfragen
  benutzen.

**Tiny** (z. B. SC03h, FC02, X2H, GB01–GB06): dieselben Pakete wie V5G (Präfix `51 78`,
gleiche Bitreihenfolge), die Kamera zeigt deshalb „V5G“ an. Unterschied: kein `F2`, kein
`A3`/`A6`-Lattice am Anfang, `AF` 20000. Die Hitze regelt der SC03h selbst (getestet).
Erkannt wird die Familie am Bluetooth-Namen. TiMini-Print führt diese Drucker mit Vorliebe für klassisches Bluetooth
(SPP), das der ESP32-S3 nicht kann; gedruckt wird über BLE.

Die Firmware probiert beim Verbinden zuerst die harmlose V5X-Infoabfrage (`B1`) und dann die
V5G-Statusabfrage (`A3`) und nimmt das Protokoll, das antwortet. Notfalls unter Menu → Printer →
„Protocol" fest einstellen.

### Quellen

- [TiMini-Print](https://github.com/Dejniel/TiMini-Print) (Apache-2.0) – umfangreichste
  Sammlung, inkl. Fun-Print-Modelle, V5G/V5X, Signatur, Flusskontrolle. Hauptquelle.
- [rbaron/catprinter](https://github.com/rbaron/catprinter) (MIT) – Python, V5G-Befehle,
  Rasterformat.
- [NaitLee/Cat-Printer](https://github.com/NaitLee/Cat-Printer) – Web/Python-Variante.
- [WerWolv: Thermal Printer BLE Protocol reverse engineering](https://werwolv.net/blog/cat_printer)
- [joepie91/cat-printer-protocol](https://codeberg.org/joepie91/cat-printer-protocol) –
  Protokolldoku, nennt iBleem und Fun Print als typische Apps.
- [Elecrow AI Camera – GitHub](https://github.com/Elecrow-RD/AI_Camera_Development_Board_Vision_Sensor_Board_Powered_By_ESP32)
  und [Wiki](https://www.elecrow.com/wiki/AI-Camera-Development-Board-Vision-Sensor-Board-Powered-By-ESP32.html)
  – Pinbelegung, Display/Touch-Konfiguration, IO-Expander, 3D-Modell (STEP).

Es wurde kein Code kopiert; die Protokolldetails sind nachimplementiert und per Test
gegen die Referenzwerte geprüft.

## Hardware-Details (Elecrow AI Camera)

| Funktion | Anschluss |
|---|---|
| Display ST7789 240×284 | SPI: SCK 14, MOSI 13, DC 9, CS 10 |
| Touch CST816S (0x15) | I2C: SDA 16, SCL 15, INT 11 |
| IO-Expander AW9523 (0x5A) | gleicher I2C-Bus |
| ↳ Versorgung halten | AW P1_0 (Pin 8) – **muss beim Start an**, sonst geht das Gerät im Akkubetrieb aus |
| ↳ Zusatzlicht | AW P1_1 (Pin 9) |
| ↳ Display-Beleuchtung | AW P1_3 (Pin 11, PWM) |
| ↳ RGB-LED | AW P0_4/5/6 (G/R/B, PWM) |
| ↳ Lautsprecher stumm | AW P1_4 (Pin 12) |
| Kamera GC2145 | XCLK 39, SCL 40, SDA 41, D0–D7 20/18/17/19/21/47/38/46, VSYNC 42, HREF 45, PCLK 48 |
| AI-Taste | GPIO0 (low-aktiv) |
| UART-Buchse J5 (HY2.0) | 1 GND, 2 5-V-Eingang, 3 RX (GPIO44, über BSS138), 4 TX (GPIO43); RX ist der externe Auslöser |
| I2C-Pads P1–P4 (1,5 mm) | P1 3,3 V, P2 GND, P3 SDA (GPIO16), P4 SCL (GPIO15); optional Akku-Messchip MAX17048 (0x36) |
| Ladechip TP4059 | Status (lädt / voll) nur an der zweifarbigen LED D2, Akkuspannung nicht am ESP32 |
| microSD | SPI: SCK 7, MISO 6, MOSI 8, CS 10 (mit dem Display geteilt) |
| Mikrofon (PDM) | CLK 1, DIN 2 (ungenutzt) |
| Lautsprecher (I2S) | BCLK 5, WS 4, DOUT 3 (Auslöseton) |

Alle Werte stehen in `ThermoCam/src/config.h`.

## Fehlersuche

- **Touch trifft daneben:** In `ThermoCam/src/config.h` `TOUCH_FLIP_X` / `TOUCH_OFFSET_Y` anpassen (die
  Werte stammen aus Elecrows Firmware).
- **Bild seitenverkehrt / kopfüber:** Menu → Image & Print → Mirror / Upside down.
- **Drucke zu dunkel/matschig:** Gamma erhöhen (1.3–1.6) oder Druckdichte senken.
  Zu blass: Druckdichte erhöhen.
- **Drucker wird nicht gefunden:** Fun-Print-App beenden, Drucker aus/an, dann
  „Find printer". Im seriellen Monitor erscheinen Verbindungsversuche.
- **Druck bricht ab / Streifen:** Die Senderate steht in `ThermoCam/src/printer.cpp`
  (`writeStream(..., 15000)` für V5G, `6000` für V5X, Byte/s). Etwas verringern.
- **Papier bleibt stecken / Motor rutscht durch** (dickes oder Sticker-Papier):
  Menu → Image & Print → **Print speed** auf *Slow*. Langsamer = mehr Zugkraft am Motor. Bei dickem
  Papier ggf. auch die Druckdichte um eine Stufe erhöhen. Die Druckzeit steht im seriellen
  Monitor (`Gedruckt (x s)`).
- **Handy-Seite lädt nicht:** Den zweiten QR-Code scannen oder `http://192.168.4.1`
  (mit `http://`) im Browser eingeben. Android fragt evtl. „WLAN ohne Internet – verbunden
  bleiben?" → Ja. Lädt die Seite auf Android trotzdem nicht, kurz die **mobilen Daten
  ausschalten** – manche Android-Handys schicken sonst alles übers Mobilnetz.
- **„Choose photo" am Handy tut nichts:** Die Seite läuft in einem Anmelde-Mini-Fenster.
  Schließen und den zweiten QR-Code mit der Kamera-App scannen.
- **SD-Karte wird nicht erkannt:** FAT32-formatieren (Karten bis 32 GB sind am
  unproblematischsten), dann Menu → SD card → **Check card**. Im seriellen Monitor steht
  `[sd] Karte bereit …` oder `[sd] keine Karte gefunden`.
- **Vorschau ruckelt / hängt kurz:** Menu → Camera → **Camera clock** (8 / 10 / 16 / 20 MHz,
  Standard 20 MHz, auch am Handy). Höher = mehr Bilder/s (10 MHz ≈ 6, 16 MHz ≈ 9–10, 20 MHz ≈ 11), aber
  bei schnellen Wechseln von hell nach dunkel verwirft der Kameratreiber dann viele
  unvollständige Bilder, und die Vorschau steht, bis wieder ein gültiges kommt. Elecrow
  selbst nutzt 10 MHz. Der Takt bestimmt auch den Start: Gemessen kam das erste Sucherbild
  mit 20 MHz nach 0,7 s, mit 10 MHz erst nach 1,15 s. Bei wenig Licht wird jede Kamera
  langsamer (längere Belichtung).
  Im seriellen Monitor steht alle 5 s, wo die Zeit pro Bild bleibt, jeder Ruckler
  (`[ui] Ruckler bei … s`) und die Zahl verworfener Bilder
  (`[ui] Kamera: N unvollständige Bilder verworfen`). Die Einzelmeldungen `cam_hal: FB-SIZE`
  des Treibers werden unterdrückt: Ihre Ausgabe über den seriellen Port blockierte den
  Kamera-Task zusätzlich.
- **Kamera geht nach dem Ausschalten sofort wieder an:** Geweckt wird, wenn GPIO0 oder
  GPIO44 (externer Auslöser) mindestens 30 ms lang LOW war (`POWER_ON_HOLD_MS`, ein Klick) und dann wieder
  HIGH ist. Ein externer Taster muss gegen GND schalten und darf in Ruhe nicht nach GND ziehen.
- **Taste schaltet nicht wieder ein:** Im seriellen Monitor steht beim Ausschalten
  `[printer] Bluetooth aus (… ms)`, `[board] aus (leichter Schlaf, …)` und nach dem
  Einschalten `[board] mit dem Auslöser eingeschaltet`. Steht stattdessen
  `[printer] Bluetooth lässt sich nicht abschalten` und `[board] aus (Tiefschlaf, …)`, weckt
  nur die AI-Taste (Meldung `[board] mit der AI-Taste eingeschaltet`). Ein laufender
  Verbindungsversuch und die Druckersuche werden beim Ausschalten abgebrochen, nur ein
  laufender Druck kann das Abschalten aufhalten. Zeigt das ROM stattdessen `boot:0x… (DOWNLOAD…)`, wurde mit gedrückter
  Taste neu gestartet. Dann Reset drücken. Ein zweiter Start direkt nach dem Aufwachen
  (`rst:0x5 (DSLEEP)`, dann `rst:0x1 (POWERON)`) ist normal: Beim Einschalten der
  Versorgung für Display, Kamera und SD bricht die Spannung kurz ein. Aus dem leichten
  Schlaf wird die Versorgung deshalb schon vor dem Neustart eingeschaltet, damit es bei
  einem Start bleibt.
- **Startzeit messen:** Der serielle Monitor zeigt `[ThermoCam] Start (Grund) nach … ms`,
  dann `[boot] Versorgung an`, `[boot] Display an`, `[boot] Kamera bereit`, `[boot] Start
  fertig`, `[boot] erstes Sucherbild`, `[boot] Bluetooth bereit` und beim ersten Auslösen
  `[boot] erstes Foto`, jeweils mit Millisekunden ab Programmstart. Display und Kamera
  starten gleichzeitig (Display auf Core 0), Bluetooth im Hintergrund. Die Zeit davor (ROM
  und Bootloader) steht nicht im Log; mit Zeitstempeln im seriellen Monitor sieht man sie
  als Abstand zwischen `[board] mit dem Auslöser eingeschaltet` und `[ThermoCam] Start`.
- **Display bleibt nach dem Einschalten dunkel / Kamera startet nicht:** Hält man die
  AI-Taste (= BOOT) beim *Einstecken* von USB oder Akku gedrückt, startet der ESP32 im
  Flash-Modus. Kurz Reset drücken.
- **Kein Auslöseton:** Menu → Camera → **Shutter sound** nicht auf Off? Im seriellen Monitor darf kein
  `[sound] I2S-Start fehlgeschlagen` stehen.

## Projektstruktur

```
ThermoCam/
  ThermoCam.ino   Start, Aufgabenverteilung (setup/loop)
  src/
    config.h        Pins und Konstanten
    board.*         Display (LovyanGFX), Touch, IO-Expander AW9523
    camera.*        GC2145, Ausschnitt/Format, Aufnahme in Druckauflösung
    imaging.*       Tonwert, Schärfen, Rastern (plattformunabhängig)
    protocol.*      V5G/V5X-Pakete, CRC-8, Signatur (plattformunabhängig)
    printer.*       BLE-Verbindung, Erkennung, Warteschlange, Senden (Core 0)
    settings.*      Einstellungen im Flash (NVS)
    sound.*         Auslöseton über I2S-Lautsprecher (Core 0)
    storage.*       Fotos auf die microSD-Karte schreiben (Core 0, im Hintergrund)
    ui.*            Vorschau, Menü, Druckerwahl, QR-Code-Bildschirm
    web.*           WLAN-Access-Point, Web-API (Core 0, nur bei Bedarf)
    web_page.h      Einstellungsseite fürs Handy (HTML/JS)
    dither_tables.h Schwellenmatrizen für Blue Noise und Halbton (erzeugt)
test/host/        PC-Tests und Raster-Demo
tools/            gen_dither_tables.py (Blue-Noise- und Halbton-Tabellen)
update.sh         git pull + bauen + hochladen + Monitor
platformio_local.example.ini   Vorlage für den eigenen USB-Port
```

## Phase 2: eigenes Gehäuse – Notizen

- **Empfehlung:** Die Drucker-Platine (Akku-Laden, BLE, Motortreiber, Kopfansteuerung)
  komplett übernehmen und nur Mechanik (Druckkopf, Walze, Motor, Papierfach) neu anordnen.
  Die Firmware hier funktioniert dann unverändert, ESP32 und Drucker sprechen weiter BLE.
- Den Druckkopf direkt vom ESP32 anzusteuern ist möglich (Kopf meist 384 Punkte, SPI-artige
  Daten + Latch + Strobe-Gruppen, dazu Schrittmotortreiber), braucht aber eigene
  Leistungselektronik (7,4–8,4 V Kopfspannung, Strobe-Timing nach Temperatur) und ist
  deutlich aufwendiger.
- Elecrow stellt ein **STEP-Modell** des Kameramoduls bereit
  (`3D file/000_ai_camera_module_esp32-all_asm-20260116.stp` im Elecrow-Repo) – praktisch
  für die Gehäusekonstruktion.
- Abmessungen Kameramodul: 56,05 × 44,5 × 18,6 mm.

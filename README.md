# ATTENTION - this fork from [IdleManager](https://github.com/RonnyBarthmann/IdleManager) is HEAVLY AI-Coded (vibe-coded based on a non-vibe-coded base)

# Panoptycus – Idle-RPG-Manager (SDL2, C)

Idle-Spiel im Stil von "Panoptyca": mehrere Helden laufen autonom (Autopilot) durch Karten, besiegen Monster, sammeln Kisten und werden durch Ausrüstung, Handwerk und Tränke stärker.

Bauen: `make` (benötigt SDL2, SDL2_image). Android-APK: `make android` (einmalig `make android-init`, siehe `android/README.md`). Tests: `make -C tests` bzw. `tests/test_items.c`.

## Inhalt

- 7 Klassen (Krieger, Magier, Bogenschütze, Assassine, Ritter, Schamane, Priester), je 6 Skills (4 belegbar), je 24 Waffen; 96 Rüstungsteile
- 4 Heldenplätze, wachsend bis 16 mit dem Spielerlevel; Helden- und Spieler-XP
- 6 Seltenheitsstufen mit durchgehendem Farbschema (grau, blau, gelb, orange, rot, rosa)
- Kisten pro Kill (1/10 … 1/1M), Tragekapazität 10 + bis 60 durch Beutel/Brustrüstung
- 14 Ausrüstungsplätze, Tränke (dauerhaft, laden sich bei Kills auf), Ringe, Amulette, Flügel
- Handwerk, Item-Verbesserung (Stufe 0–21, 19→21 per Zufallssprung), Shop (nur Material)
- Alle Grafiken (Helden, Monster, Symbole) und alle Karten werden beim Start bzw. während des Spiels **erzeugt**; im Ordner `assets/` liegt nur noch Entwickler-Material (`assets/map`, wird nicht mehr benutzt).
- Karten: 12 Layouts (10 Geschichts-Karten je Kapitel, 1 Tempel, 1 Ruinen) aus `data/maps.dat`, jedes in 10 Gestaltungen (Kapitel 1 = friedlich, Kapitel 10 = Endzeit; Tempel/Ruinen werden mit der Nummer dunkler). Wege sind 500 Pixel breit (100 Pixel = 1 m), Karten 16k x 32k Pixel (Tempel/Ruinen 64k x 64k) mit Seitengassen, Häusern, Bäumen, Teichen, Torbögen u.v.m. Kartenstücke (Standard 512 x 512) entstehen bei Bedarf in Hintergrund-Threads, innerhalb einer Speichergrenze (`map_*` in `panoptycus.conf`); nicht mehr gebrauchte Stücke werden verworfen.
- Offline-Fortschritt: Beim Start wird die Zeit seit dem letzten Speichern (höchstens `offline_max_hours`, Standard 8 h) nachgespielt (Fortschrittsbalken, `ESC` überspringt).
- Ansichten: Vollbild pro Held, 2x2-Raster mit 4 speicherbaren Anordnungen
- Balancing aus `Strength.ods` (Y3:AU27), logarithmisch

## Tasten

- Global: `Tab` / `Shift+Tab` blättert durch Vollbild, Raster, Helden, Inventar, Handwerk, Shop, Karten, Einstellungen; `g` alle Kisten einsammeln; `ESC` zurück/beenden; `9` Raster
- `F1` (gehalten): Skill-Hilfe mit allen Icons, Level und Beschreibung
- Vollbild-Held: `.` / `,` nächster/voriger Held, `1-3` Tränke, `q w e r` Skills, `a` Autopilot, `n` Auto-Weiter, `f` Kisten des Helden; im Reiter Helden Schalter "Nur Hauptweg / Alle Abzweige" je Held
- Reiter Helden: `↑`/`↓` Held wählen, `a` Autopilot, `n` Auto-Weiter, `f` Kisten einsammeln, `x` entlassen (zweimal drücken)
- Reiter Inventar: Pfeiltasten wählen, `Enter`/`e` anlegen, `s` verkaufen (Stapel: eins), `Shift+S` ganzer Stapel, `o` sortieren, `v` verbessern
- Reiter Shop: `n m s e b l` kauft von jedem Material der Stufe (Normal, Magisch, Selten, Einzigartig, Boss, Legendär) reihum eines, solange Vorrat und Gold reichen
- Maus: Klick = laufen (halten = weiterlaufen), Klick auf Monster = angreifen
- Debug (`PANOPTYCUS_DEBUGKEYS=uk`): `0` Neustart, `u` Spielerlevel, `k` Gold/Material, `l` Level

## Start, Dateien und Konfiguration

Programm: `./panoptycus` (Windows: `panoptycus.exe`). Mit `--local` (Alias `--portable`) oder über `panoptycus-portable.sh` / `panoptycus-portable.bat` liegen Einstellungen und Spielstand im Ordner `data/`.

| Datei | normal (Linux) | mit `--local` |
|---|---|---|
| Einstellungen | `~/.config/panoptycus/panoptycus.conf` | `data/panoptycus.conf` |
| Spielstand | `~/.local/share/panoptycus/panoptycus.dat` | `data/panoptycus.dat` |

Unter Windows liegen beide Dateien in `%APPDATA%\panoptycus`. Die jeweils andere Variante wird ignoriert. Fehlt `panoptycus.conf`, wird sie aus der Vorlage `data/panoptycus.default.conf` angelegt.

Alle Balancing-Werte liegen in lesbaren Textdateien (`#` = Kommentar, `key = wert`). Fehlerhafte Pflichtdateien werden beim Start als Liste gemeldet.

- `panoptycus.conf` – Fenster (`force_software`), Bildrate, VSync, Spielgeschwindigkeit (auch <1 = Zeitlupe), Fortschritt, Monster-/Helden-Wachstum, XP, Gold, Tempel/Ruinen, Kisten, Shop. Einstellungen, die im Spiel änderbar sind, haben `name_min`, `name_max` und `name_step` (Schrittweite); Werte außerhalb des Bereichs bleiben aus der Datei erhalten, bis sie in der Ansicht "Einstellungen" geändert werden.
- `hero_unlock_levels` (in `panoptycus.conf`) – Mindest-Spielerlevel für den 2. bis 16. Helden. `debug = 1` (oder Parameter `--debug`) zeigt in den Einstellungen zusätzlich Sichtweite, Spielgeschwindigkeit und Autospeichern.
- `data/strength.dat` – Rechenwerte für Waffen-/Rüstungsstärke.
- `data/tiers.dat` – Stärke je Stufe (normal … legendär), welche Waffenlevel es je Stufe gibt, stufenabhängige Monstervariablen, Shop-Nachschub (`shop_stock_base/random`, Obergrenze `shop_stock_max`). Die Zahl der Stufen ist fest. Der Nachschub wird zum Vorrat addiert, bis das Maximum erreicht ist.
- `data/monsters.dat` – Monstertypen.
- `data/maps.dat` – Kartenvorlagen, Kapitel (Level erste/letzte Karte, linear skaliert), Tempel und Ruinen. Anzahl der Karten, Kapitel, Tempel und Ruinen ist frei wählbar. Alte Spielstände (10 x 5 Karten) werden beim Laden automatisch auf den neuen Aufbau umgerechnet. Die Beschreibung der `[layout]`-Werte steht im Kopf der Datei.

Bedienung: Zahlenfelder per Klick + Tippen; `+`/`-` und Mausrad ändern den Wert sofort. Namen von Helden sind im Spiel editierbar. Lange Listen haben Scrollbalken und Mausrad-Scrolling. Ansicht "Einstellungen" im Menü für Anzeige und Spielgeschwindigkeit; Änderung von `render_height` wirkt nach Neustart.

## Software-Renderer (ohne Grafikkarte / Portierungen)

`sdl_wrapper_sw.[hc]` zeichnet das Spiel komplett auf der CPU, ohne `SDL_Renderer`. Er wird benutzt, wenn

* das Spiel mit `--software` gestartet wird,
* die Umgebungsvariable `PANOPTYCUS_SOFTWARE_RENDERING=1` gesetzt ist,
* `force_software = 1` in `panoptycus.conf` steht oder
* die normale (Hardware-)Initialisierung fehlschlägt (automatischer Rückfall, Meldung auf stderr).

Lässt sich SDL gar nicht initialisieren (kein SDL-Videotreiber), wird das Fenster direkt über X11 geöffnet (Linux/Unix; `libX11` wird erst zur Laufzeit geladen, MIT-SHM wenn möglich, `PANOPTYCUS_NOSHM=1` schaltet es ab). Der Rest des Spiels merkt davon nichts: nur `SDL_Wrapper_Init(..., software)` hat einen Parameter mehr.

Auslegung: Geschwindigkeit vor Optik. Nearest-Neighbor ohne Filterung, Ganzzahl-Blending (alle vier Kanäle mit zwei Multiplikationen), je Zeichenart eine eigene Schleife (Kopie, Tönung, Alpha, Screen), Festkomma-Skalierung/-Drehung mit zeilenweiser Sichtbarkeitsprüfung, vollständig deckende Bilder werden ohne Alpha-Test kopiert, der Fensterpuffer ist bei X11/SHM direkt der X-Bildspeicher. Die Renderauflösung wird **nicht** heimlich verkleinert (dafür gibt es `render_height` in den Einstellungen). Sehr große Bilder (`LoadImageGpu`) werden auf höchstens 4096 x 4096 Pixel verkleinert. Typisch ca. 10x schneller als der Software-Modus von SDL (`PANOPTYCUS_SOFTWARE=1`, nur für Tests). Vergleichstest: `tests/test_sw.c`.

**Streifen-Threads (`sw_threads`):** Der Renderer kann die Zeichenbefehle eines Frames sammeln und das Bild in Streifen auf mehrere Arbeits-Threads verteilen (das Ergebnis ist Pixel für Pixel identisch). `sw_threads = 0` schaltet das ab (Sofort-Modus, kein Overhead), `-1` (Standard) nimmt die halbe Anzahl der System-Threads (unter 2 bleibt es beim Sofort-Modus), `n >= 1` eine feste Anzahl (auch `1` = ein Arbeits-Thread). `PANOPTYCUS_SW_THREADS=n` überschreibt die Einstellung (zum Messen). Der Hauptthread (Spiellogik, Befehle aufzeichnen) wartet beim Fertigzeichnen; gelesen wird aus einem Bild erst, wenn alle Befehle dafür fertig sind. Messung auf einer 2-Kern-Maschine (1080p intern, Headless, ohne Bildratenbegrenzung): 0 Threads ca. 90 fps, 1 Thread ca. 90 fps, 2 Threads ca. 115 fps, 4 Threads ca. 115 fps; bei 2160p ca. 25 -> 31 fps. Gemessen auf einem Ryzen 5900X (4K intern, Tempel mit vielen Projektilen): 0 Threads 4 fps, 12 Threads 25 fps (Raster-Ansicht, 1280x720); Vollbild 4K 12 -> 40 fps; mehr als 12 Threads bringen nichts mehr.

## Savegame-Editor

Start mit `./panoptycus --editor` (zusätzlich `--touch`: Slots werden nur markiert und per Buttons „Überschreiben (set)“ / „Übernehmen (get)“ bearbeitet statt per Links-/Rechtsklick). Der Editor bearbeitet den Spielstand (vor dem ersten Speichern entsteht `panoptycus.dat.bak` daneben; mit `--local` zusammen: `--editor --local`). Das Spiel sollte dabei nicht laufen, es überschreibt den Spielstand regelmäßig.

- **Helden:** alle 16 Heldenplätze mit ihrer Ausrüstung. Klick auf das Klassensymbol öffnet die Held-Daten (Level, EP, Name, Karte, Kisten, Skills, ...).
- **Spieler:** das Inventar mit 168 Slots. Das Symbol "Spieler-Daten" öffnet Gold, Level, EP, Anordnungen, geschaffte Karten, Shop-Vorrat und Timer.
- **Editor-Slot** (rechts): Kategorie, Stufe, Art, Nummer, Item-Level bzw. Anzahl einstellen. Linke Maustaste halten und über Slots fahren setzt das Item in jeden Slot, der es annimmt (Helm nur in Helm-Slots). Rechtsklick auf einen Slot kopiert ihn in den Editor-Slot.
- Zahlenfelder: anklicken, tippen, Enter. `-`/`+` ändern um 1.

Der Spielstand wird automatisch geschrieben.

---------------------------------------------------------------

### Author:

Ronny Barthmann (Germany/Schulzendorf)

### License:

GNU General Public License v3.0 or later

## Karten-Werkzeuge (Desktop)

* `./panoptycus --livemap` (Alias `--mapview`) – Live-Vorschau: links die komplette Karte (immer eingepasst), rechts alle `[layout]`-Parameter, Variation (1-10), Ansicht (Map, Overlay, Collision Map, Map mit Overlay, Markers, Map mit Marker). `export` speichert ein PNG in Originalgröße (Overlay/Markers mit Transparenz), `dump` gibt den `[layout]`-Block auf stdout aus und speichert ihn; Dateiname jeweils `YYYYMMDD_HHmmss`.
* `./panoptycus --showsave [--local] [--all]` – Spielstand-"Disassembler": schreibt ohne Fenster ein Listing nach stdout (Adresse, Bytes, Deutung je Feld, z. B. `0740: 1C 00 00 00 - Level = 28`). `--all` zeigt auch unbenutzte Heldenplätze. Dieselbe Funktion gibt es als eigenständiges Programm `make savegame-parser` -> `./savegame-parser [--local] [--all] [Datei]` (Quelltext `savegame-parser.c`; die Feldadressen kommen per `offsetof` aus den Strukturen, das Listing bleibt bei Änderungen am Spielstandformat automatisch passend).
* `./panoptycus --dumpmaps [Ordner]` – rendert alle Layouts in allen Variationen (Map mit Overlay) ohne Fenster als `Nr_Layout - Nr_Kapitel.png`, Fortschritt im Terminal.
* Benötigt zlib (`-lz`). Hintergrund: siehe `MAPGEN.md`, Autopilot: `AUTOPILOT.md`.

## Fertige Pakete (GitHub Actions)

Jeder Push baut automatisch (Reiter *Actions*, Artifacts): `panoptycus-apk` (Android), `panoptycus-windows` (`panoptycus-windows-x64.zip`: `panoptycus.exe`, SDL2-DLLs, `data/`, `panoptycus-portable.bat`, `savegame-parser.exe`) und `panoptycus-linux` (`panoptycus-linux-x86_64.tar.gz`: `panoptycus`, `data/`, `panoptycus-portable.sh`, `savegame-parser`; benötigt installierte `libsdl2` und `libsdl2-image`).

# Kartengenerator (MapGen)

Quellen: `mapgen.c` / `mapgen.h` (Generator und Chunk-Verwaltung), `raster.c` / `raster.h` (kleiner
Software-Rasterizer mit Kantenglättung), `maps.c` (Chunks zeichnen, Kollision abfragen), `data.c`
(liest `data/maps.dat`), `livemap.c` (Vorschau-Werkzeug), `export.c` / `pngout.c` (PNG-Ausgabe).

## 1. Überblick

* Karten werden **zur Laufzeit** erzeugt. Es gibt keine vorgerenderten Karten-Bilder.
* Eine Karte = **Layout** (Wegenetz, Parameter im Block `[layout]` in `data/maps.dat`) × **Variante**
  (Gestaltung 1–10, je Kapitel eine: Grenzland, Dunkelwald, Sumpf, Aschewüste, Verlorene Stadt, Frostgipfel, Vulkanschmiede, Abgrund, Schattenreich,
  Kristallhöhlen; die Welt wird mit der Nummer zerstörter. Tempel und Ruinen werden mit der Nummer dunkler).
* Jeder Karte gehört ein fester Platz in einer riesigen virtuellen Welt: Layout *n*, Variante *v* liegt bei
  `(n · MAP_GRID, v · MAP_GRID)` mit `MAP_GRID = 102400` Pixeln (100 Pixel = 1 m).
* Die Welt ist in **Chunks** (Kartenstücke, `map_chunk_size`, Standard 512 × 512 px, Zweierpotenz 128–4096) geteilt.
* **Alles ist eine reine Funktion der Koordinaten.** Boden, Overlay und Kollision eines Pixels hängen nur von
  (Layout, Seed, Variante, x, y) ab. Deshalb passen Chunks nahtlos zusammen, ohne dass Nachbarn bekannt sein
  müssen, und sie können in beliebiger Reihenfolge und in beliebigen Threads entstehen.

## 2. Der `[layout]`-Block

Jedes Layout steht in `data/maps.dat` (der Kopf der Datei beschreibt dieselben Schlüssel):

```
[layout]
name = Grenzpfad          # nur zur Orientierung
style = field             # field | temple | ruins
width = 12288             # Größe der Karte in Pixeln (4096 .. 101888)
height = 8192
seed = 1001               # Startwert des Zufalls: anderer Wert = anderes Wegenetz
spacing = 2800            # Abstand der Wegknoten in Pixeln (>= 1000): kleiner = engeres, verwinkelteres Netz
spine_nodes = 30          # Länge des Hauptwegs Start -> Boss in Knoten
branches = 10             # Zahl der Seitengassen (Sackgassen/Schleifen, manche enden in einem Zwischenboss)
branch_min = 2            # Länge der Seitengassen in Knoten (min/max)
branch_max = 5
density = 3.0             # Monster je 1000 Pixel Weg (mal monster_density aus panoptycus.conf)
tour_branches = 0         # 1 = Autopilot läuft auch alle Seitengassen ab, 0 = nur Hauptweg
plazas = 2                # zusätzliche Plätze (große runde Flächen)
```

* `style = field` : Geschichts-Karten. **Ein Kapitel besteht aus allen `field`-Layouts in der Reihenfolge der
  Datei** (10 field-Layouts = 10 Karten je Kapitel; ihr Monster-Level wächst linear von `level_first` bis `level_last`).
* `style = temple` / `ruins`: Es zählt jeweils das **erste** Layout dieser Art; alle Tempel (bzw. Ruinen) nutzen es,
  nur mit anderer Variante (Nummer) und anderem Level.
* Insgesamt höchstens `MAPGEN_MAX_LAYOUTS = 32` Layouts, `MAPGEN_MAX_WAY = 6000` Wegknoten und `MAPGEN_MAX_SPAWN = 4000`
  Monsterpunkte je Layout (Konstanten in `mapgen.h`).
* Die Blöcke `[chapter]`, `[temple]`, `[ruins]` legen Namen, Level, Gruppengröße (`party`), Variante (`variant`) und die
  Freischaltung (`after_chapter`) fest; siehe Kopf der Datei und [MANUAL.md](MANUAL.md).

### Seed

Der Seed gehört **zum Layout** (`seed` im Block), nicht zum Spielstand. Dasselbe Layout sieht deshalb bei jedem Spieler
und bei jedem Start gleich aus. Mit dem Seed ändern Sie das Wegenetz; die Gestaltung (Boden, Häuser, Bäume …) kommt
zusätzlich aus Variante und Position. (Der Umgebungswert `PANOPTYCUS_SEED` setzt nur `srand()` für Zufallsereignisse
im Spiel – Kisten, Treffer – nicht die Karte.)

## 3. Wegnetz

1. Ein Gitter aus Knoten mit Abstand `spacing`, leicht verschoben (Jitter).
2. **Hauptweg** (`spine_nodes`): Pfad durch das Gitter vom Start zum Boss.
3. **Seitengassen** (`branches`, Länge `branch_min..branch_max`), manche mit Zwischenboss am Ende; **Plätze** (`plazas`).
4. Ergebnis ist ein **Baum** (`parent`, `kind`: 0 Hauptweg, 1 Seitengasse), Strecken je Knoten–Elternknoten
   (Plätze als Kreise) und ein Beschleunigungsgitter (Zellen à 512 px → Segmente).
5. `PathField(x, y)` = vorzeichenbehafteter Abstand zum Wegnetz (negativ = auf dem Weg; Halbbreite `PATH_HALF = 250` px,
   also Wege 500 px = 5 m breit). Das ist die Grundlage für Boden, Kollision und Monster-Platzierung
   (`MapgenPathValue`, ohne Chunks) und für die Navigation des Autopiloten (`MapgenSegmentNodes`, `MapgenLayoutTree`).
6. Monster-Spawns liegen entlang der Segmente (`density`); Rollen: normal / Zwischenboss / Boss.

Der Wegbaum wird beim Start **einmal** gebaut (`MapgenBuildLayout`, Hauptthread) und ist danach unveränderlich;
Wegpunkte des Autopiloten sind genau die Knoten des Baums (siehe [AUTOPILOT.md](AUTOPILOT.md)).

## 4. Chunk-Rendering (`RenderCore`)

Ein Chunk liefert wahlweise **Kollision** (1 Byte je Pixel, in 2-px-Blöcken berechnet) und/oder **Grafik** (Boden + Overlay, RGBA).
Ebenen von unten nach oben:

1. Boden-Textur (Thema je Stil/Variante),
2. Kopfsteinpflaster auf dem Weg,
3. Objektschichten: große Zellen 768 px, mittlere 256, kleine 96, Wegrand-Deko 190 px,
4. **Overlay**: alles, was über Helden und Monstern liegt (Baumkronen, Dächer, Torbogen-Querbalken).

Objekte sitzen in Zellen; jede Zelle würfelt ihre Objekte aus einem Hash (Layout, Seed, Zelle). Ein Chunk zeichnet
auch die Objekte der Nachbarzellen mit, die in ihn hineinragen. **Torbögen** bestehen aus Pfeilern rechts und links des Wegs
(Abstand `PATH_HALF + 12`) und einem Querbalken im Overlay (Winkel = Wegnormale).
Themen (`Theme`): Farben, Dichten (Häuser, Bäume, Teiche, Gärten, Deko, Bögen), Verfall (`decay`), Leuchten (`glow`).

## 5. Chunk-Verwaltung (Threads)

```
Hauptthread ── MapgenGetChunk(cx,cy,create) ──► Hash-Tabelle (4096 Buckets)
      │  Enqueue                                    ▲
      ▼                                             │ Upload ≤ 3 Chunks/Frame (MapgenFrame)
 Anfrageliste ──► PreGen-Thread ──► Kollisions-Queue (Vorrang) ─┐
                                └─► Grafik-Queue ───────────────┴─► Worker-Threads (map_workers)
```

* **Threads:** `map_workers` (Konfiguration): 0 = automatisch (Kerne − 1), −1 = keine Threads (alles synchron im
  Hauptthread). Dazu kommt ein Vorbereitungs-Thread, der die Anfragen sortiert.
* **Zustände je Chunk:** 0 Dummy (alles blockiert), 1 Kollision fertig, 2 Grafik fertig. Dummy-Chunks halten Helden
  zurück, bis die echte Kollision da ist; `MapgenCollision` erzeugt notfalls **synchron** im Aufrufer, damit ein Held nie
  auf eine Lücke läuft.
* **Synchronisation:** ein Mutex + eine Condition-Variable; die Chunk-Felder `state`, `jobs`, `claim`, `useStamp` sind atomar.
  `claim` (Compare-and-Swap) sorgt dafür, dass die Kollision genau einmal erzeugt wird. Hash-Tabelle und Freigabe nur im
  Hauptthread; Worker sehen nur Chunks mit `jobs > 0`, die nicht freigegeben werden.
* **Speicher:** `map_memory_mb` (0 = automatisch: ¼ des freien RAM, 128–2048 MB). Über dem Limit oder nach
  `map_timeout_seconds` ohne Benutzung wird der am längsten unbenutzte Chunk ohne laufende Jobs verworfen (LRU).
  Fertige Grafik wird als Textur gehalten; der Pixelpuffer wird nach dem Upload freigegeben. Nie erzeugte Platzhalter-Chunks
  verschwinden nach 10 s. Das Aufräumen durchsucht die Tabelle einmal je Durchgang (höchstens 64 Chunks pro Durchgang).
* **Veraltete Anfragen:** Ein Grafikauftrag ist veraltet, wenn sein Chunk im letzten vollständigen Bild nicht angefordert wurde
  (`useStamp` älter als der vorletzte `MapgenFrame`-Aufruf). Der Hauptthread streicht sie jedes Bild aus der Warteschlange, Worker und
  Vorbereitungs-Thread überspringen sie; so ist nach einem Ansichtswechsel (z. B. God-View → Vollbild) sofort Platz für die neuen Chunks.
* **Fertigliste:** Fertige Grafiken trägt der Worker unter dem Mutex in eine Liste ein (`inUpl = 1`, solange sie darin stehen wird der
  Chunk nicht freigegeben); der Hauptthread wählt den Upload nur daraus. Chunks, die 3 s nicht benutzt wurden, fallen heraus und kommen
  bei erneutem Bedarf über `MapgenGetChunk` zurück.
* **Priorität:** Jede Ansicht meldet je Bild ihre Mitte als *Interessenspunkt* (`MapgenInterestAdd`); Aufträge und der
  Upload (3 Chunks/Frame) werden nach Abstand zum nächsten Interessenspunkt sortiert. Die Kollisions-Queue hat Vorrang
  vor der Grafik-Queue (Helden dürfen nicht durch Wände laufen).
* **Vorausschau** (`mapgen_lookahead`, Sekunden, Standard 1, 0 = aus): zusätzlich zur Heldenposition wird die
  voraussichtliche Position gemeldet (`HeroFuturePos`: Autopilot entlang des Wegbaums, manuell in Richtung Laufziel).
  Dort entstehen Chunks zuerst – wichtig mit Flügeln und Tempo-Tränken.
* **Offline-Fortschritt** schaltet mit `MapgenSetSync(1)` auf synchrone Kollision um: Fehlende Chunks werden sofort erzeugt.

Wichtige Schnittstellen (`mapgen.h`): `MapgenBuildLayout/FreeLayout/LayoutInfo/LayoutTree`, `MapgenRegister`,
`MapgenStart/Stop/Frame`, `MapgenGetChunk`, `MapgenCollision`, `MapgenEnsureCollision`, `MapgenRenderChunk`
(synchron, für Werkzeuge und Tests), `MapgenPathValue`, `MapgenSegmentNodes`, `MapgenOverview`.

## 6. Werkzeuge

### `--mapview` (Alias `--livemap`)

`./panoptycus --mapview` öffnet eine **Live-Vorschau** für das Layout-Design (`livemap.c`; Desktop und UEFI, nicht Android; auch über den [Launcher](LAUNCHER.md)):

* links die **komplette Karte** (immer eingepasst), rechts alle `[layout]`-Parameter als Zahlenfelder,
* Auswahl der **Variation** (1–10) und der **Ansicht**: Map, Overlay, Collision Map, Map mit Overlay, Markers, Map mit Marker,
* die Karte entsteht mit der normalen Chunk-Verwaltung (Threads); jedes fertige Stück wird sofort auf eine Vorschau-Leinwand
  (≤ 2048 px) verkleinert. Ändert sich ein Wert, wird neu gestartet; die Leinwand wird Stück für Stück überschrieben,
* **export** speichert ein PNG in Originalgröße (Overlay/Markers mit Transparenz), **dump** gibt den fertigen `[layout]`-Block
  auf stdout aus und speichert ihn; Dateiname jeweils `YYYYMMDD_HHmmss`. So übernehmen Sie ein gelungenes Layout in `maps.dat`.

### `--dumpmaps [Ordner]`

Rendert alle Layouts in allen Variationen (Map mit Overlay) ohne Fenster als `Nr_Layout - Nr_Kapitel.png`; Fortschritt im Terminal.

### Tests und Vorschau-Bilder

* `make test-mapgen` – Chunk-Verwaltung (Threads, Speichergrenze, Nahtlosigkeit).
* `make mapgen-preview`, danach `tests/bin/mapgen_preview STIL VARIANTE SEED PRÄFIX` (STIL 0 Feld, 1 Tempel, 2 Ruinen) –
  schreibt PPM-Bilder.
* `PANOPTYCUS_GFXDUMP=<Ordner>` speichert alle erzeugten Grafiken (Helden, Monster, Symbole) als `.ppm`.

## 7. Ideen / offene Punkte

* **Grobe Vorschau-Chunks:** zuerst eine verkleinerte Fassung (¼ Auflösung, ~16× schneller), Overlay später – das Sichtfeld wäre
  sofort gefüllt, wenn auch unscharf.
* **Messung** der „zu spät“ erzeugten Chunks bei Flügeln, bevor weiter optimiert wird.
* Ein eigener Prioritäts-Thread ist *nicht* sinnvoll: Er bräuchte dieselbe Sperre und sortiert Listen, die sich gleichzeitig
  ändern; die Auswahl beim Entnehmen unter dem vorhandenen Mutex ist einfacher und liefert dieselbe Reihenfolge.

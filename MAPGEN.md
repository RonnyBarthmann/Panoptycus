# Map-Generator (`mapgen.c`, `raster.c`)

Dieses Dokument beschreibt Aufbau und Arbeitsweise des Kartengenerators und sammelt Überlegungen zur Chunk-Priorisierung (Abschnitt 6).

## 1. Überblick

* Karten werden **zur Laufzeit** erzeugt, nichts ist vorgerendert (außer den Heldenköpfen in `assets/map`).
* Eine Karte = **Layout** (Wegenetz, 12 Stück in `data/maps.dat`) × **Variante** (10 Gestaltungen; Kapitel 1 friedlich … Kapitel 10 Endzeit; Tempel/Ruinen immer dunkler).
* Weltkoordinaten: Karte (Layout L, Variante V) liegt bei `(L·MAP_GRID, V·MAP_GRID)`, `MAP_GRID = 102400`. Chunks sind `map_chunk_size` (Standard 512, Zweierpotenz) groß und **nahtlos**.
* **Alles ist eine reine Funktion der Koordinaten**: Boden, Overlay und Kollision eines Pixels hängen nur von (Layout, Seed, Variante, x, y) ab. Darum passen Chunks ohne Kopieren zusammen und können in beliebiger Reihenfolge entstehen.

## 2. Wegenetz (Layout)

1. Gitter aus Knoten mit `spacing`, leicht verschoben (Jitter).
2. **Hauptweg** (`spine_nodes`): Pfad durch das Gitter von Start zu Boss.
3. **Seitengassen** (`branches`, Länge `branch_min..branch_max`), manche mit Zwischenboss am Ende; **Plätze** (`plazas`).
4. Ergebnis: Baum (`parent`, `kind`), Segmente (Strecke je Knoten–Elternknoten, Plätze als Kreise), Beschleunigungsgitter (Zellen à 512 px → Segmente).
5. `PathField(x, y)` = vorzeichenbehafteter Abstand zum Wegnetz (< 0 = auf dem Weg, Halbbreite `PATH_HALF = 250`). Basis für Boden, Kollision, Monster-Platzierung (`MapgenPathValue`, ohne Chunks) und Navigation (`MapgenSegmentAt/Nodes`).
6. Monster-Spawns entlang der Segmente (`density`), Rollen: normal / Zwischenboss / Boss.

## 3. Chunk-Rendering (`RenderCore`)

* Ein Chunk liefert wahlweise **Kollision** (1 Byte je Pixel, in 2-px-Blöcken berechnet) und/oder **Grafik** (Boden + Overlay, RGBA).
* Ebenen von unten nach oben: Boden-Textur (Thema je Stil/Variante) → Kopfsteinpflaster auf dem Weg → Objektschichten (große Zellen 768 px, mittlere 256, kleine 96, Wegrand-Deko 190 px) → Overlay (alles, was über Helden/Monstern liegt: Baumkronen, Dächer, Torbogen-Querbalken).
* Objekte sitzen in Zellen; jede Zelle würfelt ihre Objekte aus einem Hash (Layout, Seed, Zelle). Ein Chunk zeichnet auch Objekte der Nachbarzellen mit, die hineinragen (Offsets `Gfx.ox/oy`).
* **Torbögen**: Pfeiler (Boden + Overlay) rechts/links des Wegs im Abstand `PATH_HALF + 12`, Querbalken quer zur Wegrichtung (Winkel = Wegnormale), nur im Overlay.
* Themen (`Theme`): Farben, Dichten (Häuser, Bäume, Teiche, Gärten, Deko, Bögen), Verfall (`decay`), Leuchten (`glow`). 10 Feld-Varianten + je 10 Tempel/Ruinen.

## 4. Chunk-Verwaltung (Laufzeit)

```
Hauptthread ── MapgenGetChunk(cx,cy,create) ──► Hash-Tabelle (4096 Buckets)
      │  Enqueue                                    ▲
      ▼                                             │ Upload ≤ 3 Chunks/Frame (MapgenFrame)
 Anfrageliste ──► PreGen-Thread ──► Kollisions-Queue (Vorrang) ─┐
                                └─► Grafik-Queue ───────────────┴─► Worker-Threads (map_workers)
```

* Zustände je Chunk: 0 Dummy (alles blockiert), 1 Kollision fertig, 2 Grafik fertig. Dummy-Chunks (`gDummyColl`) halten Helden zurück, bis die echte Kollision da ist.
* Synchronisation: **ein** Mutex + Condition (`CondBroadcast`); Chunk-Felder `state`, `jobs`, `claim`, `useStamp` sind atomar. `claim` (CAS) sorgt dafür, dass die Kollision genau einmal erzeugt wird; `MapgenCollision` erzeugt notfalls **synchron** im Aufrufer (Helden dürfen nie auf eine Lücke laufen).
* Hash-Tabelle und Freigabe nur im Hauptthread; Worker sehen nur Chunks mit `jobs > 0`, die nicht freigegeben werden.
* Speicher: `map_memory_mb` (Standard: ¼ des freien RAM, 128–2048). Über dem Limit oder nach `map_timeout_seconds` ohne Benutzung wird der am längsten unbenutzte Chunk ohne laufende Jobs verworfen (LRU).
* Grafik wird nach dem Upload als Textur gehalten (Pixelpuffer freigegeben).
* Anfragen veralten: `DoJob` verwirft Grafikaufträge, deren Chunk seit > 4 s nicht mehr benutzt wurde (`useStamp`).

## 5. Schnittstellen (Auswahl)

`MapgenBuildLayout/FreeLayout/LayoutInfo/LayoutTree`, `MapgenRegister`, `MapgenStart/Stop/Frame`, `MapgenGetChunk`, `MapgenCollision`, `MapgenEnsureCollision`, `MapgenRenderChunk` (synchron, für Werkzeuge), `MapgenPathValue`, `MapgenSegmentAt`, `MapgenSegmentNodes`, `MapgenTargetOnSegment`, `MapgenOverview`.

## 6. Brainstorming: Chunks nach Dringlichkeit abarbeiten

**Problem.** Die Queues sind FIFO. Wenn ein schneller Held (Flügel, Tränke) viele Chunks anfordert, werden zuerst die *alten* (inzwischen irrelevanten) fertig, die neuen im Sichtfeld erscheinen verspätet.

**Frage: geht ein Verwaltungsthread mit Prioritäten thread-sicher?** Ja, aber ein **zusätzlicher Thread ist nicht nötig** und bringt eher Race-Conditions als Nutzen. Besser:

### Variante A (empfohlen): Auswahl beim Entnehmen, unter dem vorhandenen Mutex
* Der Hauptthread veröffentlicht jedes Frame eine kleine Liste **Interessenspunkte** `(x, y, radius)` – je Ansicht einer (Raster: bis zu 4–16, Vollbild: 1, Livemap: Mausbereich) – in ein Array hinter dem Mutex (kopieren, ~16 Einträge).
* Ein Worker nimmt nicht den Kopf der Queue, sondern **den Eintrag mit dem kleinsten Abstand** zu einem Interessenspunkt (Abstand Chunk-Mitte – Punkt − Radius). Queue-Länge ist durch die Anfragen der Ansichten begrenzt (einige Hundert) ⇒ lineares Durchsuchen unter dem Mutex kostet Mikrosekunden.
* Einträge, deren Abstand > `Sichtweite + Reserve` ist, werden beim Durchsuchen **sofort verworfen** (`wantGfx = 0`, `jobs--`) – das ist das "Aufträge löschen, die sowieso egal sind".
* Kein Race: Priorität wird *zum Zeitpunkt des Entnehmens* aus dem aktuellen Stand berechnet, nichts Veraltetes wird gespeichert. Die Interessenspunkte sind Daten unter demselben Mutex wie die Queues.
* Kollisions-Queue behält Vorrang vor Grafik (Helden dürfen nicht durch Wände); innerhalb dieser Queue ebenfalls nach Abstand zum **Helden** (nicht zum Bildrand).
* Mehrere Ansichten: der Abstand wird zum *nächstgelegenen* Punkt gebildet; ein Chunk, den zwei Ansichten brauchen, existiert nur **einmal** (Hash-Tabelle) und wird einmal gerechnet – das löst auch die Sorge "Ansicht B merkt nicht, dass A schon generiert hat".

### Variante B: eigener Prioritäts-Thread
Ein Thread sortiert die Anfrageliste neu. Probleme: Er braucht dieselbe Sperre wie Worker und Hauptthread, sortiert Listen, die sich gleichzeitig ändern (Listenelemente werden in drei Queues verkettet – `rnext`/`qnext`), und die Reihenfolge ist beim Entnehmen schon wieder veraltet. Mehr Komplexität, keine bessere Reihenfolge als A. **Nicht empfohlen.**

### Variante C: je Ansicht eine eigene Liste, jedes Frame neu
Rechnerisch billig (die Listen sind klein: nur Chunks, die im Sichtfeld liegen), *wenn* die Anfragen ohnehin jedes Frame gestellt werden (so ist es heute: `DrawMap` ruft `MapgenGetChunk(…, create)`). Die Hash-Tabelle verhindert Doppelarbeit. Brauchbar als Ergänzung: der Hauptthread **vergibt eine Priorität** (`prio = Abstand zum Ansichtsmittelpunkt`) beim `Enqueue` und aktualisiert sie bei jedem erneuten Anfordern – ohne Extra-Thread. Das ist Variante A mit "Priorität aus dem Hauptthread" statt "aus Interessenspunkten".

### Weitere Ideen
* **Vorausschau** in Laufrichtung: Interessenspunkt = Heldenposition + Geschwindigkeit · 1,5 s, Radius wächst mit dem Tempo ("Flügel-Modus").
* **Grobe Vorschau-Chunks**: zuerst eine verkleinerte Variante (1/4 Auflösung, ~16× schneller) und nur das Overlay später; das Sichtfeld ist dann sofort gefüllt, wenn auch unscharf.
* **Upload-Budget** (3/Frame) nach Priorität statt Hash-Reihenfolge sortieren (aktuell iteriert `MapgenFrame` über Buckets – zufällige Reihenfolge!). Das ist wahrscheinlich ein Teil des beobachteten Aufbau-Effekts und billig zu beheben.
* **Livemap** (`--livemap`) nutzt dasselbe System; Interessenspunkt = Bildmitte, Priorität von innen nach außen.

### Empfehlung (Punkte 1 und 2 sind umgesetzt: Upload nach Abstand, Interessenspunkte via `MapgenInterestAdd`)
1. Upload-Reihenfolge nach Abstand sortieren (klein, sofort).
2. Variante A mit Interessenspunkten (mittlerer Aufwand, ~100 Zeilen), TSAN-Lauf zur Kontrolle.
3. Danach messen (Anzahl Chunks "zu spät" bei Flügeln), erst dann Vorausschau/Grobvorschau.

## Vorausschau

`mapgen_lookahead` (Sekunden, Standard 1, 0 = aus): zusätzlich zur Heldenposition wird als Interessenspunkt die voraussichtliche Position gemeldet (`HeroFuturePos`: Autopilot entlang des Wegbaums, manuell Richtung Laufziel). Dort werden Chunks zuerst erzeugt.

# Autopilot der Helden

Stand: Code in `sim.c` (Abschnitt "Autopilot: Wegpunkte mit Backtracking", `HeroAI`, `HeroPatrol`, `HeroStepTo`), Wegbaum aus `mapgen.c`.
Dieses Dokument beschreibt, **wie** der Autopilot vorgeht, und sammelt offene Fragen zum Brainstormen.

## 1. Ziel

Ein Held soll ohne Zutun
1. vom Start Richtung Boss laufen und dabei alle Seitengassen (wenn `tour_branches = 1`) abarbeiten,
2. Gegner in Reichweite bekämpfen, ohne den Weg zu verlieren,
3. **von jeder beliebigen Position** (nach Kampf, manueller Steuerung, Gedränge, Teleport) wieder einen sinnvollen nächsten Punkt finden,
4. sich nie dauerhaft festfahren.

## 2. Datenmodell

* Das Wegnetz ist ein **Baum**: Knoten 0 = Start, jeder Knoten `i > 0` hat einen Elternknoten `par[i] < i`.
  `kind[i] = 0` Hauptweg (Start → Boss), `1` Seitengasse (Sackgasse oder Schleifenstück, kann ein Zwischenboss-Ende haben).
* Ein **Wegstück** (Segment) ist die gerade Strecke Knoten `i` – `par[i]`; jedes Segment weiß, zu welchem Knoten es gehört (`sNode`).
  **Plätze** sind runde Flächen um einen Knoten (Segment mit `sNode < 0`, "Kind = Elternteil = Knoten").
* Wegpunkte = Knoten. Kinderlisten (`cFirst/cNext`): Seitengassen zuerst, Hauptweg zuletzt (Template, `data.c`).
* Zustand je Held (nur Laufzeit, **nicht** im Spielstand):
  `gVis[h][knoten]` erreicht?, `gTgt[h]` aktuelles Ziel (-1 = keines), `gVisCnt[h]` Anzahl erreichter Knoten (= `Hero.waypoint`),
  `gAllDone[h]` Rundgang fertig, `gWatch[h]` Watchdog-Zähler.

## 3. Ablauf pro Tick (`HeroAI` → `HeroPatrol`)

1. Gegner in `hero_aggro_range` mit Sichtlinie? → kämpfen (Skills, Tränke, Rückzug), Patrouille ruht.
2. Sonst `HeroPatrol`:
   1. Ziel erreicht (Abstand < Schrittweite + 12)? → `NavArrive`: Knoten als erreicht markieren (neuer Knoten ⇒ **Watchdog zurücksetzen**), nächstes Ziel wählen.
   2. `NavValidate`: Ist das Ziel für die aktuelle Position noch sinnvoll? Sonst neu wählen (siehe 4).
   3. Zum Ziel laufen (`HeroStepTo`, mit abgewinkeltem Ausweichen an Fässern/Zäunen).

## 4. Zielwahl

**Am Knoten n angekommen** (`NavNext`):
1. Erstes Kind `c` von `n`, dessen Teilbaum noch nicht *erledigt* ist (`done`), Reihenfolge: Seitengassen, dann Hauptweg → dorthin.
2. Gibt es keines: **Backtracking** → Elternknoten `par[n]` (nächster Abzweig wird dort gewählt).
3. Ist alles erledigt (Wurzel erreicht): `gAllDone` → übrige Gegner direkt ansteuern; ist keiner mehr da, wird der Rundgang von vorn gestartet (alle Markierungen gelöscht, Watchdog läuft weiter).

`done[i]` = Knoten `i` erreicht **und** alle Kinder (Seitengassen nur bei `tour_branches = 1`) `done`. Wird bei Bedarf in O(Knoten) berechnet.

**Held steht irgendwo anders** (`NavValidate`), 3 Fälle:
* *Auf einem Wegstück (c, p)*: Ziel bleibt, wenn es c oder p ist, oder ein Nachbar eines Endpunktes in < 500 px Entfernung (Kreuzung).
  Sonst: **vorwärts vor zurück** – ist `c` noch nicht erledigt → c, sonst → p. (Kein Zurücklaufen zum vorigen Wegpunkt nach einem Kampf.)
* *Auf einem Platz*: Ziel bleibt bei Platzknoten oder dessen Baum-Nachbarn, sonst Platzmitte.
* *Abseits aller Wege* (Gedränge, weggeschubst): Ziel bleibt, solange Sichtlinie besteht; sonst nächster Knoten mit Sichtlinie, sonst nächster Knoten überhaupt.

Manuelle Steuerung setzt `gTgt = -1`; beim Zurückschalten wird neu gewählt (⇒ "starte von irgendwo" funktioniert).

## 5. Festhänge-Schutz (drei Stufen)

1. **Stuck-Erkennung** (alle 150 Ticks): < 30 px bewegt, kein Kampf, kein Gegner < 150 px → Ziel neu wählen. Passiert es innerhalb von 240 Ticks noch einmal → aktuellen Knoten **überspringen** (als erreicht markieren, weiter).
2. **Ausweichen** in `HeroStepTo`: bei Kollision Schritte in ±30/60/100° versuchen (Hindernisse am Wegrand).
3. **Watchdog** (`autopilot_watchdog_minutes`, Standard 10, 0 = aus): Hat der Held diese Zeit lang keinen **neuen** Knoten erreicht, wird er zum Startpunkt versetzt (Karte und Monster bleiben!) und alle Knoten gelten wieder als unentdeckt. Zurückgesetzt wird der Zähler bei jedem neuen Knoten und solange der Held manuell gesteuert wird.

## 6. Bekannte Grenzen / Brainstorming

* **Kein echtes Pathfinding**: Gegner hinter Wänden werden ignoriert (Sichtlinie). Ein Held, der im Kampf weit abseits landet, findet über "nächster Knoten mit Sichtlinie" zurück – hinter einer Hecke ohne Sichtlinie zu irgendeinem Knoten bleibt er auf "nächster Knoten überhaupt" angewiesen (→ Stuck/Watchdog).
  *Idee:* Auf dem Wegfeld (`PathField`, Signed Distance) bergab laufen (Gradient) statt geradeaus, wenn keine Sichtlinie besteht. Kostet nichts an Speicher.
* **Watchdog-Wirkung**: Beim Teleport sind schon besiegte Monster weg (gut), Kisten liegen noch (werden mitgenommen). Soll er auch bei *Tod/Neustart der Instanz* die Markierungen löschen? (Aktuell ja: `PlaceHeroAtStart` ruft `NavReset`.)
* **Zwei Helden** auf einer Karte haben getrennte Markierungen und laufen identisch; Idee: Partner starten in gegenläufiger Reihenfolge der Seitengassen.
* **Reihenfolge der Seitengassen**: aktuell nach Knotenindex. Alternative: nächstgelegene zuerst (kürzere Wege), Zwischenbosse zuletzt.
* **Boss tot, aber Runde läuft**: nicht relevant – Ende der Karte kommt mit dem Boss-Tod.
* **Offline-Fortschritt** nutzt dieselbe Logik (synchrone Chunks); der Watchdog zählt Spielzeit, nicht Echtzeit.
* **Fortschrittsanzeige**: `Hero.waypoint` = Anzahl erreichter Knoten; eine Anzeige "x / n Knoten" in der UI wäre billig.

## Option "Nur Hauptweg"

Je Held (`Hero.mainOnly`, Reiter Helden bzw. Editor): bei 1 werden Seitengassen übersprungen, der Autopilot folgt nur dem Hauptweg bis zum Boss.

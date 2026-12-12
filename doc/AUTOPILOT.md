# Autopilot und KI – wie Helden und Monster „denken“

Quelle: `sim.c` (Abschnitte „Monster-KI“, `HeroAI`, `HeroAIPotions`, `HeroAISkills`, `HeroPatrol`, `HeroStepTo`,
„Autopilot: Wegpunkte mit Backtracking“). Der Wegbaum kommt aus `mapgen.c` (siehe [MAPGEN.md](MAPGEN.md)).
Alle Werte, die hier mit `cfg.` oder als Konfigurationsschlüssel genannt sind, stehen in
[CONFIG.md](CONFIG.md). Die Simulation läuft mit festen **60 Ticks pro Sekunde** (`FPS`), unabhängig von der Bildrate.

Es gibt keine Lernverfahren und kein echtes Pathfinding: Alles sind kleine, feste Regeln.

---

## Teil A – Helden

### A.1 Ziele des Autopiloten

Ein Held soll ohne Zutun
1. vom Start Richtung Boss laufen (mit `tour_branches = 1` zusätzlich alle Seitengassen abarbeiten),
2. Gegner in Reichweite bekämpfen, ohne den Weg zu verlieren,
3. **von jeder beliebigen Position** (nach Kampf, manueller Steuerung, Gedränge) wieder einen sinnvollen nächsten Punkt finden,
4. sich nie dauerhaft festfahren.

Der Autopilot ist je Held ein Schalter (Taste `a`, Symbol oben rechts, Button im Reiter Helden). **Manuelle Steuerung hat
Vorrang:** Ein Klick auf die Karte setzt einen Zeitgeber (`manualTimer`: Laufen 120 Ticks, Angriff auf ein Monster 240,
Grundangriff per Rechtsklick 60; Maus halten verlängert), und solange er läuft, ist der Autopilot pausiert. Danach wählt er
sein Ziel neu. `view_click_cooldown_ms` verhindert, dass der Klick, der eine Ansicht öffnet, den Autopiloten unterbricht.
Zusätzlich: **Auto-Weiter** (`n`) startet nach dem Sieg die nächste Karte; nach dem Tod der Gruppe wird es ausgeschaltet.

### A.2 Entscheidungen pro Tick (`HeroAI`)

Reihenfolge:

1. **Ziel wählen.** Ein vorhandenes Fokus-Ziel (Klick auf ein Monster) bleibt, sonst das nächste Monster innerhalb von
   `hero_aggro_range` (Standard 720 px). Ziele **hinter Wänden werden ignoriert** (`HasLineOfSight`) und kurz nach dem
   Festhängen ebenfalls (`ignoreT`).
2. **Rückzug.** Fällt das Leben unter `hero_retreat_hp` (Anteil, Standard 0,22), gibt es keinen Heiltrank mehr und sind
   Gegner in der Nähe (450 px), flieht der Held (`retreat`), bis das Leben über `hero_retreat_resume_hp` (0,6) steigt oder
   kein Gegner mehr da ist.
3. **Tränke** (`HeroAIPotions`), 4. **Skills** (`HeroAISkills`) – siehe unten.
5. **Bewegung und Angriff:**
   * Kein Ziel → `HeroPatrol` (Wegpunkte, A.4).
   * Auf der Flucht → 100 px vom Gegner weglaufen.
   * **Fernkämpfer** (Bogenschütze, Magier, Schamane, Priester – `ClassIsRanged`) halten Abstand: Ist der Gegner näher als 30 %
     der Reichweite, weichen sie zurück („kiten“). Haltedistanz 0,7 × Reichweite (Nahkämpfer 0,8 ×).
   * Ist der Gegner weiter weg als die Haltedistanz, läuft der Held hin.
   * Innerhalb der Reichweite: Grundangriff (`HeroBasicAttack`).
   * **Freier Schuss:** Ein Fernkämpfer ohne Schusslinie (`HasClearShot`, z. B. Ecke im Weg) schießt nicht, sondern weicht
     seitlich aus (70/130/190 px, Seite wechselt alle 90 Ticks), bis die Linie frei ist.

### A.3 Tränke und Skills

**Tränke** (3 Slots; ein Schluck kostet Ladung, siehe [MANUAL.md](MANUAL.md)):

| Trank | wird getrunken, wenn … |
|---|---|
| Heiltrank | Leben < 50 % |
| Manatrank | Mana < 25 % |
| Rüstung, Angriffstempo | ≥ 3 Gegner im Umkreis (450 px) **oder** ein Boss/Zwischenboss/Einzigartiger näher als 700 px |
| Laufgeschwindigkeit | auf dem Marsch (kein Gegner, Held läuft), oder im Kampf bei Leben < 70 %, oder auf der Flucht |

**Skills** (4 belegbare Slots, Reihenfolge Slot 1–4, einer pro Tick; `HeroAISkills`). Skills werden nicht benutzt, solange der
Held angreift oder einen Skill wirkt. Ein Skill braucht Mana für seine Kosten **plus Reserve von 8 % des Maximums** (Heilung
ignoriert die Reserve). Regeln je Skill-Art (Tabelle `SkillDefs` in `data.c`):

| Art | Einsatzbedingung |
|---|---|
| Heilung (`SKT_HEAL`) | Leben < 55 % |
| Buff (`SKT_BUFF`) | Buff nicht aktiv, ≥ 3 Gegner im Radius oder ein Boss als Ziel, Ziel näher als 500 px |
| Nova, Kegel, Gift (`SKT_NOVA/CONE/POISON`) | ≥ 2 Gegner im Radius oder Boss innerhalb des Radius |
| Sprung/Dash (`SKT_DASH`) | Ziel zwischen 180 px und 90 % des Radius, Leben > 40 % |
| Kette (`SKT_CHAIN`) | Ziel innerhalb von 90 % des Radius |
| Regen (`SKT_RAIN`) | Ziel im Radius und (≥ 3 Gegner oder Boss) |
| Kreis (`SKT_CIRCLE`) | ≥ 3 Gegner im Umkreis von 500 px |
| sonstige (Fächer, Kanal) | Ziel näher als 600 px |

### A.4 Wegpunkte (`HeroPatrol`)

**Datenmodell.** Das Wegnetz ist ein **Baum**: Knoten 0 = Start, jeder Knoten `i > 0` hat einen Elternknoten `par[i] < i`.
`kind[i] = 0` Hauptweg (Start → Boss), `1` Seitengasse. Ein *Wegstück* (Segment) ist die Strecke Knoten `i` – `par[i]`;
*Plätze* sind runde Flächen um einen Knoten. **Wegpunkte = Knoten.** Kinderlisten: Seitengassen zuerst, Hauptweg zuletzt.
Zustand je Held (nur Laufzeit, **nicht** im Spielstand): `gVis[h][knoten]` erreicht?, `gTgt[h]` aktuelles Ziel (−1 = keines),
`gVisCnt[h]` Anzahl erreichter Knoten (= `Hero.waypoint`), `gAllDone[h]` Rundgang fertig, `gWatch[h]` Watchdog-Zähler.

**Ablauf.**
1. Ziel erreicht (Abstand < Schrittweite + 12)? → `NavArrive`: Knoten als erreicht markieren (neuer Knoten ⇒ Watchdog zurücksetzen), nächstes Ziel wählen.
2. `NavValidate`: Ist das Ziel für die aktuelle Position noch sinnvoll? Sonst neu wählen.
3. Zum Ziel laufen (`HeroStepTo`).

**Zielwahl am Knoten `n`** (`NavNext`):
1. Erstes Kind von `n`, dessen Teilbaum noch nicht *erledigt* (`done`) ist – Seitengassen vor Hauptweg → dorthin.
2. Gibt es keines: **Backtracking** zum Elternknoten.
3. Ist alles erledigt (Wurzel erreicht): `gAllDone` → übrige Gegner direkt ansteuern; ist keiner mehr da, beginnt der Rundgang von vorn.

`done[i]` = Knoten `i` erreicht **und** alle Kinder erledigt (Seitengassen nur bei `tour_branches = 1`). Wird bei Bedarf in O(Knoten) berechnet.

**Held steht irgendwo anders** (`NavValidate`):
* *Auf einem Wegstück (c, p)*: Ziel bleibt, wenn es c oder p ist, oder ein Nachbar eines Endpunktes in < 500 px (Kreuzung).
  Sonst **vorwärts vor zurück**: ist c noch nicht erledigt → c, sonst p. (Kein Zurücklaufen nach einem Kampf.)
* *Auf einem Platz*: Ziel bleibt bei Platzknoten oder dessen Nachbarn, sonst Platzmitte.
* *Abseits aller Wege* (Gedränge, weggeschubst): Ziel bleibt, solange Sichtlinie besteht; sonst nächster Knoten mit Sichtlinie,
  sonst nächster Knoten überhaupt.

**„Nur Hauptweg“** (`Hero.mainOnly`, Reiter Helden, auch im Editor): Bei 1 werden Seitengassen übersprungen; der Held folgt nur
dem Hauptweg bis zum Boss. Das Ende der Karte kommt mit dem Tod des Bosses am Ende des Hauptwegs.

**Vorausschau für den Kartengenerator:** `HeroFuturePos` liefert die voraussichtliche Position (nächstes Ziel entlang des
Baums); der Kartengenerator erzeugt dort zuerst Chunks (`mapgen_lookahead`).

### A.5 Ausweichen und Festhänge-Schutz (drei Stufen)

1. **Ausweichen** (`HeroStepTo`): Jeder Schritt wird in Teilschritte à ≤ 8 px zerlegt. Ist der Weg blockiert (Zaun, Fass,
   Kiste), werden Schritte in **±30°, ±60°, ±100°** zur Zielrichtung versucht.
2. **Stuck-Erkennung** (alle 150 Ticks): < 30 px bewegt, kein Kampf, kein Gegner < 150 px → Ziel neu wählen und Monster 240 Ticks
   lang ignorieren (`ignoreT`). Passiert es innerhalb dieser Zeit noch einmal, wird der aktuelle Knoten **übersprungen** (als erreicht markiert).
3. **Watchdog** (`autopilot_watchdog_minutes`, Standard 10 Spielminuten, 0 = aus): Hat ein Held diese Zeit lang keinen **neuen**
   Knoten erreicht, wird er zum Startpunkt versetzt (Karte und besiegte Monster bleiben) und alle Knoten gelten wieder als unentdeckt.
   Der Zähler läuft nur bei aktivem Autopiloten und zählt Spielzeit (auch beim Offline-Fortschritt).

### A.6 Bekannte Grenzen

* **Kein echtes Pathfinding.** Hinter einer Hecke ohne Sichtlinie bleibt dem Held nur „nächster Knoten überhaupt“ (→ Stuck/Watchdog).
  *Idee:* auf dem Wegfeld (`PathField`) bergab laufen, wenn keine Sichtlinie besteht.
* Zwei Helden auf einer Karte haben getrennte Markierungen und laufen identisch (Idee: gegenläufige Reihenfolge der Seitengassen).
* Reihenfolge der Seitengassen: nach Knotenindex (Alternative: nächstgelegene zuerst).

---

## Teil B – Monster (`MonsterUpdate`)

Nur **aktive** Monster rechnen: Monster innerhalb von `monster_active_range` (Standard 1400 px) zu einem Helden der Instanz
(`BuildActive`); alle anderen stehen still. Jeden Tick: Abklingzeiten herunterzählen, Gift wirken lassen, **nächsten Helden** suchen.

* **Außerhalb der Aggro-Reichweite** (`monster_aggro` 900 px, Boss/Zwischenboss `boss_aggro` 1200 px): ruhig umherstehen.
  Alle 60–180 Ticks neue Zufallsrichtung, nur im ersten Teil der Zeit mit 30 % Tempo bewegen.
* **Innerhalb:** zum Helden drehen und je nach Typ handeln (Typen und Werte in `data/monsters.dat`):

| Typ | Verhalten |
|---|---|
| Dämon, Schleim (Standard) | läuft zum Helden; bei Kontakt (Radius + Heldenradius + 6) Schlag, Abklingzeit 40 Ticks |
| Unhold (`BRUTE`) | wie oben, aber Abklingzeit 70 Ticks (schlägt hart) |
| Fledermaus | Zickzack-Anflug (± 55° Sinus-Schwenk), Abklingzeit 28 Ticks, schnell |
| Spucker | hält **300–460 px Abstand** (weicht mit 80 % Tempo zurück), schießt unter 700 px alle 100 Ticks ein Projektil |
| Zwischenboss / Boss | zusätzlich alle 420 bzw. 300 Ticks (bei Entfernung < 900 px) ein **Projektilring** (10 bzw. 16 Projektile, zufälliger Startwinkel) |

* **Bewegung** (`MonsterMove`): Kollision wird gegen die Karte geprüft (Radius 12), bei Blockade gleitet das Monster entlang der
  Achse. Monster haben keinen Pfadfinder; sie laufen geradeaus auf den Helden zu.
* **Schaden** an Helden: `HeroTakeDamage(roh, Monster-Level)` – siehe Schadensformel in [MANUAL.md](MANUAL.md).
* **Auseinanderschieben** (`SeparateMonsters`): Monster stapeln sich nicht, sondern schieben sich gegenseitig weg.
* **Rollen:** normal, Zwischenboss (Stufe `miniboss_tier` = Selten, Größe ×1,3) und Boss (Stufe `boss_tier` = Boss, Größe ×1,7,
  Tempo × `boss_speed_mul`). Normale Monster erscheinen je nach Stufe mit `monster_spawn_percent` (`data/tiers.dat`).
* Der Tod eines Bosses beendet die Karte; Kisten fallen bei jedem Tod (`monster_chest_rolls` je Stufe).

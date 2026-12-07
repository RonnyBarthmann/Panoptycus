#ifndef GAME_H
#define GAME_H

/* Enthält die komplette Spiellogik inkl. Hauptschleife.
 * Kehrt zurück, sobald das Spiel beendet werden soll. */
void GameMain(void);

/* Lädt panoptycus.conf und data/{strength,tiers,monsters,maps}.dat. Rückgabe: Anzahl Fehler. */
int GameLoadConfigs(void);
/* Fenstergröße aus panoptycus.conf (gültig nach GameLoadConfigs) */
void GameWindowSize(int *w, int *h);

/* 1 = Savegame-Editor statt Spiel starten (Kommandozeile: --editor) */
void GameSetEditor(int on);
void GameSetEditorTouch(int on);   /* Editor: markieren + set/get statt Links-/Rechtsklick */

#endif /* GAME_H */

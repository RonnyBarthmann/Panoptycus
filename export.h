/* Karten als PNG in Originalgröße ausgeben (Werkzeuge --livemap / --dumpmaps). Nur Desktop. */
#ifndef EXPORT_H
#define EXPORT_H

enum { EXP_MAP = 0, EXP_OVERLAY, EXP_COLL, EXP_MAPOVL, EXP_MARK, EXP_MAPMARK, EXP_MODES };
extern const char *ExportModeNames[EXP_MODES];
extern void (*ExportProgressCb)(int permille);   /* optional: wird nach jedem Streifen gerufen (nur für einen einzelnen Export gedacht) */
int ExportHasAlpha(int mode);          /* 1 = PNG mit Transparenz (Overlay, Marker) */

/* Rendert Layout layoutIdx (bei mapgen registriert) in Variante variant (0-9) und schreibt das PNG. 0 = Erfolg.
 * progress (optional): Promille, wird laufend aktualisiert; cancel (optional): 1 = abbrechen. nThreads <= 0: automatisch. */
int ExportMap(int layoutIdx, int variant, int mode, const char *path, int nThreads, volatile int *progress, volatile int *cancel);

#endif

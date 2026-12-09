/* PNG-Ausgabe in Streifen (für riesige Bilder; benötigt zlib). Nur Desktop (Werkzeuge --livemap/--dumpmaps). */
#ifndef PNGOUT_H
#define PNGOUT_H

typedef struct PngW PngW;
/* channels: 1 = Graustufen, 3 = RGB, 4 = RGBA (je 8 Bit). NULL bei Fehler. */
PngW *PngOpen(const char *path, int w, int h, int channels);
/* n Zeilen, dicht gepackt (w * channels Bytes je Zeile) */
int   PngRows(PngW *p, const unsigned char *rows, int n);
/* schließt die Datei; 0 = alles in Ordnung */
int   PngClose(PngW *p);

#endif

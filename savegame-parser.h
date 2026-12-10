#ifndef SAVEGAME_PARSER_H
#define SAVEGAME_PARSER_H
#include <stdio.h>
/* Schreibt ein Byte-für-Byte-Listing des Spielstands nach out. all = auch unbenutzte Plätze ausführlich. Rückgabe 0 = ok. */
int SaveParse(const char *path, FILE *out, int all);
#endif

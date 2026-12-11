#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifdef __ANDROID__
#include <SDL.h>   /* definiert main() zu SDL_main() um (Einstiegspunkt der Android-App) */
#endif

#include "sdl_wrapper.h"
#include "game.h"
#include "config.h"
#include "savegame-parser.h"

#define WINDOW_WIDTH  1280
#define WINDOW_HEIGHT 720
#define WINDOW_TITLE  "Idle Heroes Manager"

int main(int argc, char **argv)
{
    int software = 0, editor = 0, local = 0, touch = 0, livemap = 0, dumpmaps = 0, showsave = 0, showAll = 0; const char *dumpDir = "";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--editor")) editor = 1;
        else if (!strcmp(argv[i], "--touch")) touch = 1;
        else if (!strcmp(argv[i], "--software")) software = 1;
        else if (!strcmp(argv[i], "--livemap") || !strcmp(argv[i], "--mapview")) livemap = 1;
        else if (!strcmp(argv[i], "--dumpmaps")) { dumpmaps = 1; if (i + 1 < argc && argv[i + 1][0] != '-') dumpDir = argv[++i]; }
        else if (!strcmp(argv[i], "--showsave")) showsave = 1;
        else if (!strcmp(argv[i], "--all")) showAll = 1;
        else if (!strcmp(argv[i], "--debug")) gDebugFlag = 1;
        else if (!strcmp(argv[i], "--local") || !strcmp(argv[i], "--portable")) local = 1;
    }
    PathsInit(local);

    int cfgErrors = GameLoadConfigs();
    if (cfgErrors > 0) {
        fprintf(stderr, "\n%d Fehler in den Konfigurationsdateien - Spiel wird nicht gestartet.\n", cfgErrors);
        return 1;
    }
    if (showsave) return SaveParse(PathSave(), stdout, showAll);   /* Listing des Spielstands, kein Fenster */
    if (dumpmaps) return GameDumpMaps(dumpDir);       /* kein Fenster: Fortschritt im Terminal */
    int winW, winH;
    GameWindowSize(&winW, &winH);
    if (winW < 320) winW = 320;
    if (winH < 200) winH = 200;

    const char *envSw = getenv("PANOPTYCUS_SOFTWARE_RENDERING");
    if ((envSw && !strcmp(envSw, "1")) || cfg.force_software == 1) software = 1;
    SDL_Wrapper_SetSoftwareThreads(cfg.sw_threads);
    if (SDL_Wrapper_Init(winW, winH, editor ? "Panoptycus - Savegame-Editor" : WINDOW_TITLE, software) != 0) {
        fprintf(stderr, "Fehler: SDL konnte nicht initialisiert werden.\n");
        return 1;
    }

    if (livemap) { GameLivemap(); SDL_Wrapper_Quit(); return 0; }
    GameSetEditor(editor);
    GameSetEditorTouch(touch);
    GameMain();

    SDL_Wrapper_Quit();

    return 0;
}

/* Generierte Karten: Layouts (Wegenetze), Chunk-Erzeugung und Chunk-Verwaltung mit Threads.
 *
 * Alle Karten liegen in einem virtuellen Koordinatensystem: Karte (Layout L, Variante V) beginnt bei
 * (L * MAP_GRID, V * MAP_GRID). Die Welt wird in quadratische Chunks (Zweierpotenz, Standard 512 px)
 * zerlegt, die rein aus Weltkoordinaten berechnet werden - dadurch passen sie nahtlos aneinander. */
#ifndef MAPGEN_H
#define MAPGEN_H

#include <stdatomic.h>

#define MAP_GRID          102400   /* ~100k, Vielfaches aller Chunkgrößen bis 4096 */
#define MAPGEN_MAX_LAYOUTS 32
#define MAPGEN_MAX_WAY     6000
#define MAPGEN_MAX_SPAWN   4000
#define MAPGEN_VARIANTS    10

enum { MAPSTYLE_FIELD = 0, MAPSTYLE_TEMPLE = 1, MAPSTYLE_RUINS = 2 };
enum { SPAWN_NORMAL = 0, SPAWN_MINIBOSS = 1, SPAWN_BOSS = 2 };

/* Parameter eines Layouts (aus data/maps.dat, Abschnitt [layout]) */
typedef struct {
    char     name[40];
    int      style;                 /* MAPSTYLE_* */
    int      width, height;         /* Pixel */
    unsigned seed;
    int      spacing;               /* Abstand der Wegknoten (Pixel) */
    int      spineNodes;            /* Länge des Hauptwegs (Knoten) */
    int      branches, branchMin, branchMax;   /* Seitengassen: Anzahl, Länge in Knoten */
    double   density;               /* Monster je 1000 Pixel Weg */
    int      tourBranches;          /* 1 = Autopilot läuft auch alle Seitengassen ab */
    int      plazas;                /* zusätzliche Plätze */
} LayoutConf;

typedef struct { double x, y; int role; } MgSpawn;

typedef struct MapLayout MapLayout;

/* ---- Layouts (Hauptthread, beim Start) ---- */
MapLayout *MapgenBuildLayout(const LayoutConf *conf);               /* erzeugt das Wegenetz; NULL bei Fehler */
void       MapgenFreeLayout(MapLayout *l);
void       MapgenLayoutInfo(const MapLayout *l, double *startX, double *startY, double *startDirX, double *startDirY,
                            const double **wayXY, int *nWay, const MgSpawn **spawns, int *nSpawn, double *pathLen);

/* Wegbaum: Knoten (Wegpunkte) mit Elternknoten; kind 0 = Hauptweg, 1 = Seitengasse; Knoten 0 = Start, Eltern < Kind */
void MapgenLayoutTree(const MapLayout *l, int *nNode, const double **x, const double **y, const int **parent, const int **kind, int *tourBranches);

/* ---- Chunk-Verwaltung ---- */
typedef struct {
    int    chunkSize;               /* 256 .. 2048, Zweierpotenz */
    int    workers;                 /* Anzahl Worker-Threads (0 = alles im Hauptthread/synchron) */
    double memoryMB;                /* Obergrenze für Chunk-Speicher (CPU + Grafikspeicher) */
    double timeoutSec;              /* ungenutzte Chunks werden nach dieser Zeit verworfen */
} MapgenSettings;

/* Ein Chunk. Felder mit "Hauptthread" werden nur vom Spiel-Thread angefasst. */
typedef struct MapChunk {
    int cx, cy;                     /* Chunk-Index in der Welt */
    atomic_int state;               /* 0 = Dummy (alles blockiert), 1 = Kollision fertig, 2 = Grafik fertig */
    const unsigned char *coll;      /* chunkSize^2 Bytes: 1 = blockiert (Dummy: gemeinsamer "alles blockiert"-Puffer) */
    unsigned int *ground, *overlay; /* RGBA-Pixel, bis zum Hochladen (danach NULL) */
    int    hasOverlay;
    int    texGround, texOverlay;   /* Hauptthread: Textur-IDs (0 = keine) */
    int    uploaded;                /* Hauptthread */
    double lastUse;                 /* Hauptthread */
    atomic_int useStamp;            /* letzte Nutzung in ms (für Worker: veraltete Aufträge überspringen) */
    atomic_int jobs;                /* offene Aufträge (Anfrageliste/Warteschlangen/laufend) */
    atomic_int claim;               /* wer die Kollision erzeugt */
    int    layout, variant, valid;  /* valid = 0: liegt außerhalb jeder Karte (bleibt Dummy) */
    int    wantGfx, wantColl, inReq;
    unsigned char *collBuf;
    long   bytes;
    atomic_int inUpl;               /* 1 = steht in der Liste "fertig, wartet auf Hochladen" (dann nicht freigeben) */
    struct MapChunk *hnext, *qnext, *rnext, *gnext, *dnext;   /* Hash / Kollisions-Warteschlange / Anfrageliste / Grafik-Warteschlange / Fertigliste */
} MapChunk;

typedef struct {
    void (*upload)(MapChunk *c);    /* Hauptthread: Pixel in Texturen laden (ground/overlay danach freigeben) */
    void (*release)(MapChunk *c);   /* Hauptthread: Texturen freigeben */
    double (*now)(void);            /* Zeit in Sekunden */
} MapgenHooks;

void MapgenStart(const MapgenSettings *s, const MapgenHooks *hooks);   /* nach dem Aufbau aller Layouts */
void MapgenStop(void);
void MapgenRegister(int layoutIdx, MapLayout *l, int style, int variantCount);
void MapgenInterestAdd(double wx, double wy);                          /* Hauptthread, je Bild und Ansicht: Weltposition der Bildmitte (Priorität der Chunks) */
void MapgenFrame(void);                                                 /* Hauptthread, je Bild */

int  MapgenChunkSize(void);
/* Chunk-Zugriff (Hauptthread). create=0: nur nachsehen (NULL wenn unbekannt); 1: Grafik anfordern; 2: nur Kollision anfordern. */
MapChunk *MapgenGetChunk(int cx, int cy, int create);
/* 1 = blockiert. Solange der Chunk nicht fertig ist: blockiert. Hauptthread. */
int  MapgenCollision(int wx, int wy);
/* Kollision sicher erzeugen (wartet/erzeugt selbst); für Start einer Karte und Offline-Berechnung */
void MapgenEnsureCollision(int wx, int wy);
void MapgenSetSync(int on);        /* 1 = MapgenCollision erzeugt fehlende Chunks sofort (Offline-Fortschritt) */
long MapgenMemoryUsed(void);
int  MapgenPending(void);          /* noch offene Aufträge (für Anzeige/Tests) */
void MapgenStats(int *chunks, int *full);

/* Wird auch von Werkzeugen genutzt: Chunk direkt berechnen (kein Thread, keine Verwaltung) */
void MapgenRenderChunk(int layoutIdx, int variant, int cx, int cy, int chunkSize,
                       unsigned char *coll, unsigned int *ground, unsigned int *overlay, int *hasOverlay);

double MapgenPathValue(double wx, double wy);   /* <0: auf dem Weg (ohne Chunks berechnet) */
int MapgenSegmentAt(double wx, double wy, double *ax, double *ay, double *bx, double *by);   /* Wegstück unter der Position (Endpunkte lokal) */
int MapgenSegmentNodes(double wx, double wy, int *child, int *parent);   /* Knoten des Wegstücks unter der Position (Platz: beide gleich); 0 = nicht auf einem Weg */
int MapgenTargetOnSegment(double wx, double wy, double tx, double ty);
const LayoutConf *MapgenLayoutConfOf(int idx);   /* Parameter eines registrierten Layouts (NULL = keines) */
void MapgenRenderMarkers(int layoutIdx, int variant, int cx, int cy, int S, unsigned *rgba);   /* Marker-Ebene eines Chunks (RGBA, transparent) */
double MapgenFreeRamMB(void);                    /* freier Arbeitsspeicher (0 = unbekannt) */
void MapgenOverview(int layoutIdx, int step, unsigned char *out, int w, int h);

#endif

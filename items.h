#ifndef ITEMS_H
#define ITEMS_H

/* ------------------------------------------------------------------
 * Items, Tiers, Balancing  (reine Logik, keine SDL-Abhängigkeit)
 *
 * Alle Zahlen der Waffenstärken stammen aus doc/Strength.ods (Tabelle
 * Y3:AU27, siehe items_table.inc). Alle anderen Werte (Rüstung,
 * andere Klassen, Monster, Erfahrung) wachsen mit derselben
 * logarithmischen Kurve (siehe PowerCurve()).
 * ------------------------------------------------------------------ */

/* ---- Tiers ---- */
#define TIER_COUNT 6
enum { TIER_NORMAL = 0, TIER_MAGIC, TIER_RARE, TIER_UNIQUE, TIER_BOSS, TIER_LEGENDARY };

/* ---- Heldenklassen (die ersten drei Werte entsprechen dem alten Code) ---- */
#define CLASS_COUNT 7
enum { CLASS_Knight = 0, CLASS_Mage = 1, CLASS_Archer = 2,
       CLASS_Warrior = 3, CLASS_Assassin = 4, CLASS_Shaman = 5, CLASS_Priest = 6 };

/* ---- Kategorien / Slots ---- */
enum {
    CAT_NONE = 0,
    CAT_WEAPON,    /* klassenspezifisch, 24 pro Klasse            */
    CAT_OFFHAND,   /* Sekundärwaffe, klassenspezifisch, 6 Tiers    */
    CAT_HELM,      /* 24 Stück: Crit-Chance                        */
    CAT_CHEST,     /* 24 Stück: Kistenkapazität                    */
    CAT_GLOVES,    /* 24 Stück: Angriffsgeschwindigkeit            */
    CAT_BOOTS,     /* 24 Stück: Bewegungsgeschwindigkeit           */
    CAT_BAG,       /* Tragetasche: Kistenkapazität, 6 Tiers        */
    CAT_NECKLACE,  /* Halskette = doppelt so stark wie ein Ring    */
    CAT_RING,
    CAT_POTION,
    CAT_WINGS,
    CAT_MATERIAL,
    CAT_STONE,     /* Verstärkungsstein (kind = STONE_*, tier)     */
    CAT_SCROLL,    /* Schriftrolle (kind = SCR_*, tier immer 0)    */
    CAT_COUNT
};

enum { JEW_WARRIOR = 0, JEW_ASSASSIN, JEW_ELEMENTAL, JEW_LIFE, JEW_COUNT };
enum { POT_HEALTH = 0, POT_MANA, POT_SPEED, POT_ARMOR, POT_ATKSPEED, POT_COUNT };
enum { MAT_IRON = 0, MAT_STEEL, MAT_PLATINUM, MAT_MITHRIL, MAT_COUNT };   /* Baumaterial; Stufe = Art (Normal .. Einzigartig) */
enum { STONE_WEAPON = 0, STONE_ARMOR, STONE_JEWELRY, STONE_COUNT };      /* Waffe (inkl. Sekundärwaffe), Rüstung, Schmuck */
enum { SCR_EXPLORE = 0, SCR_XP, SCR_LUCK, SCR_GOLD, SCR_COUNT };         /* Erkundung, Erfahrung, Glück, Überfluss */
#define STACK_MAX             9999 /* Höchstgröße eines Stapels (Material, Steine, Schriftrollen) */
#define POTION_FULL           65535 /* Füllmenge eines vollen Tranks (16-Bit-Wert) */

#define ITEM_MAX_LEVEL        21   /* 21 nur durch den "Level-Sprung" von 19 aus */
#define ITEM_NORMAL_MAX_LEVEL 20
#define LEVEL_SKIP_CHANCE     20   /* Prozent, siehe ItemLevelUp()               */
#define SLOTS_PER_CLASS       24

/* ---- Werte aus tiers.conf / strength.conf (zur Laufzeit geladen) ---- */
#define MAX_TIER_SLOTS 16
#define MAX_SLOT_TOTAL 64

typedef struct {
    char name[24];
    unsigned int color, colorDark;
    long   chestDen;                          /* Kiste dieser Stufe: 1 von x Kills            */
    int    slotCount, slotFirst;              /* Anzahl Waffen/Rüstungen dieser Stufe, erster globaler Slot */
    int    slotLevel[MAX_TIER_SLOTS];         /* Mindest-Level je Waffe/Rüstung               */
    double effectPct, wingsPct, bagCap, chestArmorCap;
    double potEffect[5];                      /* je Trankart                                  */
    int    potSeconds, potCost, potRefill;
    double monHp, monAtk, monXp, monGold, monSize, monSpawnPct;
    int    monChestRolls;
} TierConf;

typedef struct { double hpMul, manaMul, atkMul, moveSpeed, range; int atkInterval, ranged; } ClassConf;

typedef struct {
    int    rows;
    double table[MAX_SLOT_TOTAL][22];         /* Ritter-Referenz je Slot und Item-Level       */
    double armorWeight[4], offhandStrength, itemLevelBonus;
    double helmCritMax, glovesAtkSpeedMax, bootsMoveMax;
    double offKnightBlock, offKnightBlockMax, offWarriorAtk, offMageMana, offArcherAs,
           offAssassinCrit, offShamanRegen, offPriestHeal;
    double jewWarriorCrit, jewAssassinCrit, jewAssassinAs, jewElementalMana, jewElementalRegen,
           jewLifeHp, jewLifeRegen, necklaceFactor;
} StrengthConf;

extern TierConf     Tiers[TIER_COUNT];
extern ClassConf    ClassCfg[CLASS_COUNT];
extern StrengthConf Str;

/* Lädt strength.conf und tiers.conf aus dem Verzeichnis dir. Rückgabe: Anzahl Fehler. */
int LoadItemConfigs(const char *dir);

/* Ein Item im Speicher und im Spielstand: ein Item-String (bis zu 32 Zeichen, mit Nullbytes aufgefüllt, ohne
 * Pflicht-Terminator) und ein 16-Bit-Wert. Leerer Slot: alles 0.
 *   Ausrüstung (Waffe, Rüstung, Schmuck, Beutel, Flügel ...): value = Item-Level 0..21
 *   Tränke:                                                    value = Füllmenge 0..65535 (65535 = 100 %)
 *   Material, Steine, Schriftrollen:                           value = Stapelgröße
 * Aufbau der Strings: <typ>_<tier>[_<mindestlevel>], z. B. "sword_normal_15", "helm_rare_60", "bag_unique",
 * "ring_assassin_boss", "healthpotion_rare", "wings_magic", "wood_rare", "stone_weapon_rare", "scroll_luck". */
typedef struct {
    char           id[32];
    unsigned short value;
} Item;

/* Aufgelöste Bedeutung eines Item-Strings (Nachschlagetabelle, beim Laden der Konfiguration aufgebaut). */
typedef struct {
    char          id[33];
    unsigned char cat;
    unsigned char tier;
    unsigned char kind;    /* Waffe/Sekundärwaffe: Klasse; Schmuck/Trank/Material/Stein/Schriftrolle: Art */
    unsigned char idx;     /* Waffe/Rüstung: Nummer innerhalb des Tiers */
    int           minLevel;/* Mindest-Helden-Level (nur Waffe/Rüstung) */
} ItemDef;

const ItemDef *ItemDefOf(const Item *it);        /* nie NULL; leer oder unbekannt: cat == CAT_NONE */
const ItemDef *ItemDefFind(const char *id);      /* NULL, wenn unbekannt */
int            ItemDefCount(void);
const ItemDef *ItemDefAt(int i);
#define ICAT(p)  (ItemDefOf(p)->cat)
#define ITIER(p) (ItemDefOf(p)->tier)
#define IKIND(p) (ItemDefOf(p)->kind)
#define IIDX(p)  (ItemDefOf(p)->idx)

/* Zusammengerechnete Werte aller angelegten Items eines Helden. */
typedef struct {
    double attack;         /* flach (Waffe)              */
    double defense;        /* flach (Rüstung)            */
    double attackPct;      /* +% Angriff                 */
    double critChance;     /* Prozentpunkte              */
    double attackSpeedPct; /* +% Angriffsgeschwindigkeit */
    double moveSpeedPct;   /* +% Laufgeschwindigkeit     */
    double maxManaPct;
    double manaRegenPct;
    double maxHpPct;
    double hpRegenPct;     /* % der Max-Leben pro Sekunde */
    double capacity;       /* zusätzliche Kistenkapazität */
    double blockPct;       /* zusätzliche Schadensreduktion */
    double healPowerPct;
} ItemStats;

/* Rezept (aus craft.dat): Gruppe = Reiter/Liste im Herstellen-Fenster */
enum { CG_WEAPON = 0, CG_OFFHAND, CG_ARMOR, CG_MATERIAL, CG_STONE, CG_JSTONE, CG_COUNT };
typedef struct {
    int    group, tier, level;      /* weapon/offhand/armor: Stufe und Mindest-Level des Slots */
    char   out[32];                 /* material/stone/jewelstone: Ergebnis-Item-ID */
    char   in[32];                  /* benötigtes Item (Stapel) */
    int    inAmount;
    double gold;
} CraftRecipe;
#define MAX_CRAFT_RECIPES 256
extern CraftRecipe CraftRecipes[MAX_CRAFT_RECIPES];
extern int CraftRecipeCount;
Item CraftOutput(const CraftRecipe *c, int sub);   /* sub: Klasse bzw. Rüstungsteil 0..3 */

/* Ergebnis des Zerlegens */
typedef struct { int matKind, matAmount; double gold; int stoneKind, stoneTier, stones; } DisassemblyResult;
int ItemDisassemble(const Item *it, DisassemblyResult *r);   /* 0 = nicht zerlegbar */
int MaterialForTier(int tier);

/* Rezept: Material/Steine + Gold (für Prüfung und Bezahlung) */
typedef struct {
    Item   mats[3];
    int    matCount;
    double gold;
} Recipe;

/* ---- Tiers ---- */
const char  *TierName(int tier);
unsigned int TierColor(int tier);      /* 0xRRGGBB */
unsigned int TierColorDark(int tier);
long         TierChestDenominator(int tier); /* 10, 100, 1000 ... */
int          TierSlotCount(int tier);        /* 7,5,5,5,1,1       */
int          TierFirstSlot(int tier);        /* 0,7,12,17,22,23   */
int          TierMinMapLevel(int tier);

/* ---- Klassen ---- */
const char *ClassName(int cls);
const char *ClassDescription(int cls);
const char *CategoryName(int cat);
const char *MaterialName(int kind);
const char *PotionName(int kind);
const char *JewelryName(int kind, int necklace);

/* ---- Items ---- */
int    ItemIsEmpty(const Item *it);
int    ItemSame(const Item *a, const Item *b);       /* stapelbar / gleich */
int    ItemRequiredLevel(const Item *it);            /* Helden-Level       */
int    ItemCanLevel(const Item *it);
int    ItemIsStackable(const Item *it);
int    ItemIsUnknown(const Item *it);                /* nicht leer, aber String unbekannt */
int    ItemLevelOf(const Item *it);                  /* Item-Level (0 bei Items ohne Level) */
void   ItemIdCopy(const Item *it, char out[33]);
void   ItemSetId(Item *it, const char *id);
double PotionCharge(const Item *it);                 /* 0..100 % */
void   PotionSetCharge(Item *it, double pct);
Item   ItemMakeStack(int cat, int tier, int kind, int count); /* Material, Stein, Schriftrolle */
int    ItemStoneKind(const Item *it);                /* passender Stein (STONE_*) oder -1 */
Item   ItemMake(int cat, int tier, int kind, int idx);
Item   ItemMakeMaterial(int kind, int count);
const char *TierToken(int tier);                     /* "normal", "magic", ... */
void   ItemName(const Item *it, char *buf, int n);
int    ItemDescribe(const Item *it, char lines[][72], int maxLines);
void   ItemAddStats(ItemStats *s, const Item *it);
double TableStrength(int slot, int level);           /* Ritter-Referenz    */
double ItemPower(const Item *it);                    /* Angriff/Verteidigung des Items */
void   CraftRecipeToRecipe(const CraftRecipe *c, Recipe *r);
/* Verstärken: kostet genau einen Verstärkungsstein des Typs ItemStoneKind() und desselben Tiers.
 * Erfolgschance abhängig vom bisherigen Item-Level (config upgrade_chance, in Prozent). */
double ItemUpgradeChance(const Item *it);             /* 0 = nicht verstärkbar */
/* Level +1 (bei Level 19 mit LEVEL_SKIP_CHANCE % direkt auf 21).
 * rnd = Zufallszahl 0..99. Rückgabe: neues Level. */
int    ItemLevelUp(Item *it, int rnd);

/* Zufälliger Item-Drop aus einer Kiste. Berücksichtigt das Map-Level
 * (Item darf erst ab seinem Mindestlevel gefunden werden).
 * Rückgabe 0, falls ein Material statt eines Items gewürfelt wurde. */
int    ItemRollFromChest(int tier, int mapLevel, Item *out);
/* Würfelt Kisten-Inhalt (Material oder Item). Immer gültiges Item. */
Item   ChestLoot(int tier, int mapLevel);
Item   ItemRandomJewelry(int necklace);              /* Zufallsbox: Tier nach Kistenchance gewichtet */
const char *StoneName(int kind);
const char *ScrollName(int kind);

/* Potions */
double PotionEffectPct(int kind, int tier);
int    PotionDurationFrames(int tier);   /* 60 Frames = 1 s */
int    PotionUseCost(int tier);          /* Ladung pro Benutzung (von 100) */
int    PotionKillRefill(int tier);

/* Flügel */
double WingsSpeedPct(int tier);

/* ---- Balancing (logarithmische Kurve) ---- */
double PowerCurve(double level);                 /* 5 .. 2.5 Mio für Level 0..100 */
double MonsterBaseHP(int mapLevel);
double MonsterBaseAttack(int mapLevel);
double MonsterArmorK(int mapLevel);              /* Konstante der Schadensformel */
double GoldPerKill(int mapLevel);
double XpNeeded(int level);                      /* Held, Level -> Level+1 */
double XpForKill(int mapLevel);
double PlayerXpNeeded(int level);
int    HeroSlotsForPlayerLevel(int playerLevel); /* 1 .. 16, aus hero_unlock_levels */
double HeroBaseHP(int cls, int level);
double HeroBaseMana(int cls, int level);
double HeroBaseAttack(int cls, int level);
double ClassBaseMoveSpeed(int cls);              /* Pixel pro Frame */
int    ClassAttackInterval(int cls);             /* Frames */
double ClassAttackRange(int cls);                /* Pixel */
int    ClassIsRanged(int cls);

/* ---- Formatierung ---- */
void FormatNumber(double v, char *buf, int n);   /* 1.2K, 3.4M, 5.6B */

#endif /* ITEMS_H */

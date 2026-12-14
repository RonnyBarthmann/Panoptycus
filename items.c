#include "items.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

TierConf     Tiers[TIER_COUNT];
ClassConf    ClassCfg[CLASS_COUNT];
StrengthConf Str;

/* ================================================================== */
/* Tiers                                                              */
/* ================================================================== */

const char  *TierName(int t)  { return (t >= 0 && t < TIER_COUNT) ? Tiers[t].name : "?"; }
unsigned int TierColor(int t) { return (t >= 0 && t < TIER_COUNT) ? Tiers[t].color : 0x808080; }
unsigned int TierColorDark(int t) { return (t >= 0 && t < TIER_COUNT) ? Tiers[t].colorDark : 0x404040; }
long TierChestDenominator(int t) { return (t >= 0 && t < TIER_COUNT) ? Tiers[t].chestDen : 10; }
int  TierSlotCount(int t) { return (t >= 0 && t < TIER_COUNT) ? Tiers[t].slotCount : 0; }
int  TierFirstSlot(int t) { return (t >= 0 && t < TIER_COUNT) ? Tiers[t].slotFirst : 0; }
int  TierMinMapLevel(int t) { return (t >= 0 && t < TIER_COUNT) ? Tiers[t].slotLevel[0] : 0; }

/* ================================================================== */
/* Namen                                                              */
/* ================================================================== */

typedef struct { const char *name, *desc; } ClassInfo;

static const ClassInfo CLASSES[CLASS_COUNT] = {
    { "Ritter",       "Schwer gepanzerter Frontkämpfer. Hält viel aus und schützt sich mit dem Schild." },
    { "Magier",       "Fernkämpfer mit mächtigen Arkanzaubern. Viel Mana, wenig Leben." },
    { "Bogenschütze", "Schneller Fernkämpfer. Viele Pfeile, hohe Beweglichkeit." },
    { "Krieger",      "Wuchtige Flächenschläge mit schweren Waffen. Langsam, aber verheerend." },
    { "Assassine",    "Blitzschneller Nahkämpfer mit hohen kritischen Treffern und Gift." },
    { "Schamane",     "Beschwört Blitze und Totems. Schwächt Gegner mit Gift und heilt über Zeit." },
    { "Priester",     "Heiler und Lichtmagier. Heilt sich und schützt mit Segen." },
};

const char *ClassName(int c)        { return (c >= 0 && c < CLASS_COUNT) ? CLASSES[c].name : "?"; }
const char *ClassDescription(int c) { return (c >= 0 && c < CLASS_COUNT) ? CLASSES[c].desc : ""; }

static const char *CAT_NAMES[CAT_COUNT] = {
    "-", "Waffe", "Sekundärwaffe", "Helm", "Brustpanzer", "Handschuhe", "Stiefel",
    "Beutel", "Halskette", "Ring", "Trank", "Flügel", "Material", "Verstärkungsstein", "Schriftrolle"
};
const char *CategoryName(int c) { return (c >= 0 && c < CAT_COUNT) ? CAT_NAMES[c] : "?"; }

static const char *MAT_NAMES[MAT_COUNT] = { "Erz", "Holz", "Leder", "Essenz" };
static const char *STONE_NAMES[STONE_COUNT] = { "Waffen-Verstärkungsstein", "Rüstungs-Verstärkungsstein", "Schmuck-Verstärkungsstein" };
static const char *SCROLL_NAMES[SCR_COUNT] = { "Schriftrolle der Erkundung", "Schriftrolle der Erfahrung", "Schriftrolle des Glücks", "Schriftrolle des Überflusses" };
const char *StoneName(int k)  { return (k >= 0 && k < STONE_COUNT) ? STONE_NAMES[k] : "?"; }
const char *ScrollName(int k) { return (k >= 0 && k < SCR_COUNT) ? SCROLL_NAMES[k] : "?"; }
const char *MaterialName(int k) { return (k >= 0 && k < MAT_COUNT) ? MAT_NAMES[k] : "?"; }

static const char *POT_NAMES[POT_COUNT] = {
    "Heiltrank", "Manatrank", "Laufgeschwindigkeits-Trank", "Rüstungstrank", "Angriffstempo-Trank"
};
const char *PotionName(int k) { return (k >= 0 && k < POT_COUNT) ? POT_NAMES[k] : "?"; }

static const char *RING_NAMES[JEW_COUNT]  = { "Kriegerring", "Assassinenring", "Elementarring", "Ring des Lebens" };
static const char *NECK_NAMES[JEW_COUNT]  = { "Kriegerkette", "Assassinenkette", "Elementarkette", "Halskette des Lebens" };
const char *JewelryName(int k, int neck) {
    if (k < 0 || k >= JEW_COUNT) return "?";
    return neck ? NECK_NAMES[k] : RING_NAMES[k];
}

static const char *WEAPON_NAMES[CLASS_COUNT][SLOTS_PER_CLASS] = {
    /* Ritter: Schwerter */
    { "Rostiges Schwert","Kurzschwert","Langschwert","Breitschwert","Stahlschwert","Ritterschwert","Gardeschwert",
      "Runenklinge","Sturmklinge","Mondklinge","Frostklinge","Flammenklinge",
      "Dämmerklinge","Gerechtigkeit","Wolfsfang","Königsschwert","Himmelsspalter",
      "Drachentöter","Sonnenklinge","Phantomklinge","Seelenschneider","Weltenbrecher",
      "Klinge des Abgrunds","Schwert der Ewigkeit" },
    /* Magier: Stäbe */
    { "Knorriger Stab","Holzstab","Kristallstab","Zauberstab","Eichenstab","Magierstab","Runenstab",
      "Feuerstab","Eisstab","Blitzstab","Arkanstab","Sternenstab",
      "Erzmagier-Stab","Seelenstab","Äonenstab","Mondstab","Sonnenstab",
      "Stab der Weisheit","Stab des Chaos","Stab der Leere","Stab der Elemente","Stab der Unendlichkeit",
      "Stab des Abgrunds","Weltenstab" },
    /* Bogenschütze: Bögen */
    { "Kurzbogen","Jagdbogen","Langbogen","Eibenbogen","Kompositbogen","Reiterbogen","Waldbogen",
      "Windbogen","Falkenbogen","Sturmbogen","Mondbogen","Elfenbogen",
      "Schattenbogen","Adlerauge","Drachenbogen","Sonnenbogen","Frostbogen",
      "Sternenbogen","Phönixbogen","Donnerbogen","Geisterbogen","Himmelsbogen",
      "Bogen des Verderbens","Bogen der Ewigkeit" },
    /* Krieger: Äxte und Hämmer */
    { "Holzfälleraxt","Handaxt","Kriegsbeil","Streitaxt","Doppelaxt","Schlachtbeil","Kriegshammer",
      "Eisenzahn","Blutbeil","Donnerhammer","Schädelspalter","Berserkeraxt",
      "Orkbrecher","Titanenhammer","Gletscheraxt","Henkersbeil","Lavahammer",
      "Gigantenbrecher","Ragnarök","Blutdurst","Zorn der Berge","Urgewalt",
      "Axt des Verderbens","Hammer der Ewigkeit" },
    /* Assassine: Dolche */
    { "Rostdolch","Küchenmesser","Dolch","Stilett","Kampfmesser","Parierdolch","Klauendolch",
      "Giftdolch","Nachtdorn","Mondsichel","Skorpionstachel","Schattenfang",
      "Schlangenzahn","Seelendolch","Geisterklinge","Blutnadel","Kehlenschneider",
      "Phantomdolch","Todesbote","Schweigen","Nebelfang","Schattenmeister",
      "Dolch des Verrats","Klinge der Stille" },
    /* Schamane: Totemstäbe und Rasseln */
    { "Knochenstab","Holzrassel","Federstab","Totemstab","Krallenstab","Geisterrassel","Ahnenstab",
      "Wolfstotem","Bärentotem","Adlertotem","Schlangentotem","Donnertotem",
      "Geistertotem","Ahnentotem","Sturmrassel","Nebelstab","Seelenrassel",
      "Stab der Urahnen","Totem des Windes","Totem der Erde","Totem des Feuers","Totem des Sturms",
      "Totem des Abgrunds","Weltentotem" },
    /* Priester: Zepter und Kolben */
    { "Holzkeule","Pilgerstock","Messingkolben","Weihrauchkolben","Betzepter","Klerikerkolben","Lichtkolben",
      "Segenszepter","Gnadenzepter","Heiliger Kolben","Engelszepter","Sonnenzepter",
      "Hohepriester-Zepter","Lichtbringer","Himmelszepter","Seraphim-Stab","Heiliger Hammer",
      "Zepter der Reinheit","Zepter des Glaubens","Zepter der Gnade","Zepter des Urteils","Zepter der Erlösung",
      "Zepter des Falls","Zepter der Ewigkeit" },
};

static const char *ARMOR_SETS[SLOTS_PER_CLASS] = {
    "Lumpen","Leder","Kupfer","Bronze","Eisen","Stahl","Ritter",
    "Silber","Ketten","Mithril","Runen","Sturm",
    "Schuppen","Platten","Obsidian","Drachen","Frost",
    "Titan","Phönix","Äther","Sonnen","Mond",
    "Abgrund","Ewigkeits"
};
static const char *ARMOR_PARTS[4] = { "helm", "panzer", "handschuhe", "stiefel" };
static const char *OFFHAND_NAMES[CLASS_COUNT] = {
    "Schild", "Kristallkugel", "Köcher", "Wurfbeil", "Wurfdolch", "Rassel", "Gebetbuch"
};

/* ================================================================== */
/* Hilfsfunktionen                                                    */
/* ================================================================== */

static int Clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

double TableStrength(int slot, int level) {
    slot  = Clampi(slot, 0, Str.rows > 0 ? Str.rows - 1 : 0);
    level = Clampi(level, 0, ITEM_MAX_LEVEL);
    return Str.table[slot][level];
}

/* 0..1: wo liegt ein Wert logarithmisch zwischen kleinstem und größtem Tabellenwert */
static double LogNorm(double v) {
    double lo = Str.table[0][0];
    double hi = Str.table[Str.rows > 0 ? Str.rows - 1 : 0][ITEM_MAX_LEVEL];
    if (v <= lo) return 0.0;
    if (v >= hi) return 1.0;
    return log(v / lo) / log(hi / lo);
}

static double LevelMul(int level) { return 1.0 + Str.itemLevelBonus * level; }


/* ================================================================== */
/* Item-Strings und Nachschlagetabelle                                */
/* ================================================================== */

static const char *TIER_TOKENS[TIER_COUNT] = { "normal", "magic", "rare", "unique", "boss", "legendary" };
static const char *WEAPON_WORDS[CLASS_COUNT]  = { "sword", "staff", "bow", "axe", "knife", "totem", "scepter" };
static const char *OFFHAND_WORDS[CLASS_COUNT] = { "shield", "ball", "quiver", "hatchet", "dagger", "dreamcatcher", "book" };
static const char *ARMOR_WORDS[4]  = { "helm", "chest", "gloves", "boots" };
static const char *JEW_WORDS[JEW_COUNT] = { "warrior", "assassin", "elemental", "life" };
static const char *POT_WORDS[POT_COUNT] = { "healthpotion", "manapotion", "speedpotion", "armorpotion", "atkspeedpotion" };
static const char *MAT_WORDS[MAT_COUNT] = { "ore", "wood", "leather", "essence" };
static const char *STONE_WORDS[STONE_COUNT] = { "weapon", "armor", "jewelry" };
static const char *SCROLL_WORDS[SCR_COUNT] = { "exploration", "experience", "luck", "abundance" };

const char *TierToken(int t) { return TIER_TOKENS[Clampi(t, 0, TIER_COUNT - 1)]; }

#define MAX_DEFS 1024
#define DEF_HASH 4096
static ItemDef defs[MAX_DEFS];
static int     nDefs;
static short   defTab[DEF_HASH];     /* Index + 1, 0 = frei */
static const ItemDef kNoDef;         /* alles 0: cat == CAT_NONE */

static unsigned HashId(const char *s, int n) {
    unsigned h = 2166136261u;
    for (int i = 0; i < n; i++) { h ^= (unsigned char)s[i]; h *= 16777619u; }
    return h;
}
static int IdLen(const char *id) { int n = 0; while (n < 32 && id[n]) n++; return n; }

static void DefAdd(const char *id, int cat, int tier, int kind, int idx, int minLevel) {
    if (nDefs >= MAX_DEFS) return;
    ItemDef *d = &defs[nDefs];
    memset(d, 0, sizeof *d);
    snprintf(d->id, sizeof d->id, "%s", id);
    d->cat = (unsigned char)cat; d->tier = (unsigned char)tier; d->kind = (unsigned char)kind; d->idx = (unsigned char)idx;
    d->minLevel = minLevel;
    unsigned h = HashId(d->id, (int)strlen(d->id)) & (DEF_HASH - 1);
    while (defTab[h]) {
        if (!strcmp(defs[defTab[h] - 1].id, d->id)) { fprintf(stderr, "Item-String doppelt: %s\n", d->id); return; }
        h = (h + 1) & (DEF_HASH - 1);
    }
    defTab[h] = (short)(++nDefs);
}

/* baut den Item-String; 0 = ungültige Kombination */
static int BuildId(char *out, int n, int cat, int tier, int kind, int idx) {
    tier = Clampi(tier, 0, TIER_COUNT - 1);
    const char *t = TIER_TOKENS[tier];
    int sc = TierSlotCount(tier);
    switch (cat) {
    case CAT_WEAPON:  snprintf(out, n, "%s_%s_%d", WEAPON_WORDS[Clampi(kind, 0, CLASS_COUNT - 1)], t, Tiers[tier].slotLevel[Clampi(idx, 0, sc - 1)]); return 1;
    case CAT_HELM: case CAT_CHEST: case CAT_GLOVES: case CAT_BOOTS:
        snprintf(out, n, "%s_%s_%d", ARMOR_WORDS[cat - CAT_HELM], t, Tiers[tier].slotLevel[Clampi(idx, 0, sc - 1)]); return 1;
    case CAT_OFFHAND: snprintf(out, n, "%s_%s", OFFHAND_WORDS[Clampi(kind, 0, CLASS_COUNT - 1)], t); return 1;
    case CAT_BAG:     snprintf(out, n, "bag_%s", t); return 1;
    case CAT_RING:    snprintf(out, n, "ring_%s_%s", JEW_WORDS[Clampi(kind, 0, JEW_COUNT - 1)], t); return 1;
    case CAT_NECKLACE:snprintf(out, n, "necklace_%s_%s", JEW_WORDS[Clampi(kind, 0, JEW_COUNT - 1)], t); return 1;
    case CAT_POTION:  snprintf(out, n, "%s_%s", POT_WORDS[Clampi(kind, 0, POT_COUNT - 1)], t); return 1;
    case CAT_WINGS:   snprintf(out, n, "wings_%s", t); return 1;
    case CAT_MATERIAL:snprintf(out, n, "%s_%s", MAT_WORDS[Clampi(kind, 0, MAT_COUNT - 1)], t); return 1;
    case CAT_STONE:   snprintf(out, n, "stone_%s_%s", STONE_WORDS[Clampi(kind, 0, STONE_COUNT - 1)], t); return 1;
    case CAT_SCROLL:  snprintf(out, n, "scroll_%s", SCROLL_WORDS[Clampi(kind, 0, SCR_COUNT - 1)]); return 1;
    }
    return 0;
}

static void RegistryBuild(void) {
    memset(defTab, 0, sizeof defTab); nDefs = 0;
    char id[48];
    for (int t = 0; t < TIER_COUNT; t++) {
        int sc = TierSlotCount(t);
        for (int i = 0; i < sc; i++) {
            int lv = Tiers[t].slotLevel[i];
            for (int c = 0; c < CLASS_COUNT; c++) { BuildId(id, sizeof id, CAT_WEAPON, t, c, i); DefAdd(id, CAT_WEAPON, t, c, i, lv); }
            for (int a = 0; a < 4; a++) { BuildId(id, sizeof id, CAT_HELM + a, t, 0, i); DefAdd(id, CAT_HELM + a, t, 0, i, lv); }
        }
        for (int c = 0; c < CLASS_COUNT; c++) { BuildId(id, sizeof id, CAT_OFFHAND, t, c, 0); DefAdd(id, CAT_OFFHAND, t, c, 0, TierMinMapLevel(t)); }
        BuildId(id, sizeof id, CAT_BAG, t, 0, 0);   DefAdd(id, CAT_BAG, t, 0, 0, 0);
        BuildId(id, sizeof id, CAT_WINGS, t, 0, 0); DefAdd(id, CAT_WINGS, t, 0, 0, 0);
        for (int k = 0; k < JEW_COUNT; k++) {
            BuildId(id, sizeof id, CAT_RING, t, k, 0);     DefAdd(id, CAT_RING, t, k, 0, 0);
            BuildId(id, sizeof id, CAT_NECKLACE, t, k, 0); DefAdd(id, CAT_NECKLACE, t, k, 0, 0);
        }
        for (int k = 0; k < POT_COUNT; k++) { BuildId(id, sizeof id, CAT_POTION, t, k, 0); DefAdd(id, CAT_POTION, t, k, 0, 0); }
        for (int k = 0; k < MAT_COUNT; k++) { BuildId(id, sizeof id, CAT_MATERIAL, t, k, 0); DefAdd(id, CAT_MATERIAL, t, k, 0, 0); }
        for (int k = 0; k < STONE_COUNT; k++) { BuildId(id, sizeof id, CAT_STONE, t, k, 0); DefAdd(id, CAT_STONE, t, k, 0, 0); }
    }
    for (int k = 0; k < SCR_COUNT; k++) { BuildId(id, sizeof id, CAT_SCROLL, 0, k, 0); DefAdd(id, CAT_SCROLL, 0, k, 0, 0); }
}

const ItemDef *ItemDefFind(const char *id) {
    int n = IdLen(id);
    if (n == 0) return NULL;
    unsigned h = HashId(id, n) & (DEF_HASH - 1);
    while (defTab[h]) {
        const ItemDef *d = &defs[defTab[h] - 1];
        if ((int)strlen(d->id) == n && !memcmp(d->id, id, (size_t)n)) return d;
        h = (h + 1) & (DEF_HASH - 1);
    }
    return NULL;
}
const ItemDef *ItemDefOf(const Item *it) {
    if (!it->id[0]) return &kNoDef;
    const ItemDef *d = ItemDefFind(it->id);
    return d ? d : &kNoDef;
}
int ItemDefCount(void) { return nDefs; }
const ItemDef *ItemDefAt(int i) { return (i >= 0 && i < nDefs) ? &defs[i] : &kNoDef; }
void ItemIdCopy(const Item *it, char out[33]) { memcpy(out, it->id, 32); out[32] = 0; }
void ItemSetId(Item *it, const char *id) { memset(it->id, 0, sizeof it->id); memcpy(it->id, id, (size_t)IdLen(id)); }

static int SlotOf(const Item *it) {
    return TierFirstSlot(ITIER(it)) + Clampi(IIDX(it), 0, TierSlotCount(ITIER(it)) - 1);
}

int ItemIsEmpty(const Item *it) { return it->id[0] == 0; }
int ItemIsUnknown(const Item *it) { return it->id[0] != 0 && ItemDefOf(it)->cat == CAT_NONE; }
int ItemIsStackable(const Item *it) { int c = ICAT(it); return c == CAT_MATERIAL || c == CAT_STONE || c == CAT_SCROLL; }
int ItemSame(const Item *a, const Item *b) {
    return a->id[0] && !memcmp(a->id, b->id, sizeof a->id);
}
int ItemLevelOf(const Item *it) {
    switch (ICAT(it)) {
    case CAT_NONE: case CAT_POTION: case CAT_MATERIAL: case CAT_STONE: case CAT_SCROLL: return 0;
    }
    return it->value;
}
double PotionCharge(const Item *it) { return it->value * 100.0 / POTION_FULL; }
void PotionSetCharge(Item *it, double pct) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    it->value = (unsigned short)(pct * POTION_FULL / 100.0 + 0.5);
}

Item ItemMake(int cat, int tier, int kind, int idx) {
    Item it; memset(&it, 0, sizeof it);
    char id[48];
    if (!BuildId(id, sizeof id, cat, tier, kind, idx)) return it;
    ItemSetId(&it, id);
    it.value = (cat == CAT_POTION) ? POTION_FULL : (cat == CAT_MATERIAL || cat == CAT_STONE || cat == CAT_SCROLL) ? 1 : 0;
    return it;
}
Item ItemMakeStack(int cat, int tier, int kind, int count) {
    Item it = ItemMake(cat, tier, kind, 0);
    it.value = (unsigned short)(count < 0 ? 0 : count > 65535 ? 65535 : count);
    return it;
}
Item ItemMakeMaterial(int tier, int kind, int count) { return ItemMakeStack(CAT_MATERIAL, tier, kind, count); }

int ItemRequiredLevel(const Item *it) {
    switch (ICAT(it)) {
    case CAT_WEAPON: case CAT_HELM: case CAT_CHEST: case CAT_GLOVES: case CAT_BOOTS:
        return ItemDefOf(it)->minLevel;
    case CAT_OFFHAND:
        return TierMinMapLevel(ITIER(it));
    case CAT_NONE:
        return 0;
    default:               /* Schmuck, Tränke, Flügel, Beutel: immer ab Level 1 */
        return 1;
    }
}

int ItemCanLevel(const Item *it) {
    return ItemStoneKind(it) >= 0 && it->value < ITEM_NORMAL_MAX_LEVEL;
}

/* welcher Verstärkungsstein passt? (-1: Item hat kein Item-Level) */
int ItemStoneKind(const Item *it) {
    switch (ICAT(it)) {
    case CAT_WEAPON: case CAT_OFFHAND: return STONE_WEAPON;
    case CAT_HELM: case CAT_CHEST: case CAT_GLOVES: case CAT_BOOTS: return STONE_ARMOR;
    case CAT_RING: case CAT_NECKLACE: return STONE_JEWELRY;
    }
    return -1;
}

double ItemUpgradeChance(const Item *it) {
    if (!ItemCanLevel(it)) return 0.0;
    int l = it->value; if (l < 0) l = 0; if (l >= UPGRADE_LEVELS) l = UPGRADE_LEVELS - 1;
    return cfgUpChance[l];
}

int ItemIsCraftable(const Item *it) {
    switch (ICAT(it)) {
    case CAT_WEAPON: case CAT_OFFHAND: case CAT_HELM: case CAT_CHEST:
    case CAT_GLOVES: case CAT_BOOTS: case CAT_BAG: case CAT_POTION:
        return 1;
    }
    return 0;   /* Schmuck und Flügel gibt es nur in Kisten */
}

int ItemLevelUp(Item *it, int rnd) {
    if (!ItemCanLevel(it)) return it->value;
    if (it->value == ITEM_NORMAL_MAX_LEVEL - 1 && rnd < (int)cfg.level_skip_chance) it->value = ITEM_MAX_LEVEL;
    else it->value++;
    return it->value;
}

/* ================================================================== */
/* Werte                                                              */
/* ================================================================== */

double ItemPower(const Item *it) {
    switch (ICAT(it)) {
    case CAT_WEAPON:  return TableStrength(SlotOf(it), ItemLevelOf(it)) * ClassCfg[IKIND(it) % CLASS_COUNT].atkMul;
    case CAT_HELM: case CAT_CHEST: case CAT_GLOVES: case CAT_BOOTS:
        return TableStrength(SlotOf(it), ItemLevelOf(it));
    case CAT_OFFHAND: return TableStrength(TierFirstSlot(ITIER(it)), ItemLevelOf(it)) * Str.offhandStrength;
    }
    return 0.0;
}

double WingsSpeedPct(int tier) { return Tiers[Clampi(tier, 0, TIER_COUNT - 1)].wingsPct; }

void ItemAddStats(ItemStats *s, const Item *it) {
    double pct = Tiers[Clampi(ITIER(it), 0, TIER_COUNT - 1)].effectPct * LevelMul(ItemLevelOf(it));
    switch (ICAT(it)) {
    case CAT_WEAPON:
        s->attack += ItemPower(it);
        break;
    case CAT_OFFHAND:
        s->defense += ItemPower(it);
        switch (IKIND(it)) {
        case CLASS_Knight:   s->blockPct       += pct * Str.offKnightBlock > Str.offKnightBlockMax ? Str.offKnightBlockMax : pct * Str.offKnightBlock; break;
        case CLASS_Warrior:  s->attackPct      += pct * Str.offWarriorAtk; break;
        case CLASS_Mage:     s->maxManaPct     += pct * Str.offMageMana; break;
        case CLASS_Archer:   s->attackSpeedPct += pct * Str.offArcherAs; break;
        case CLASS_Assassin: s->critChance     += pct * Str.offAssassinCrit; break;
        case CLASS_Shaman:   s->manaRegenPct   += pct * Str.offShamanRegen; break;
        case CLASS_Priest:   s->healPowerPct   += pct * Str.offPriestHeal; break;
        }
        break;
    case CAT_HELM: case CAT_CHEST: case CAT_GLOVES: case CAT_BOOTS: {
        double str = ItemPower(it);
        double n = LogNorm(str);
        s->defense += str * Str.armorWeight[ICAT(it) - CAT_HELM];
        if (ICAT(it) == CAT_HELM)   s->critChance     += Str.helmCritMax * n;
        if (ICAT(it) == CAT_CHEST)  s->capacity       += Tiers[Clampi(ITIER(it), 0, TIER_COUNT - 1)].chestArmorCap;
        if (ICAT(it) == CAT_GLOVES) s->attackSpeedPct += Str.glovesAtkSpeedMax * n;
        if (ICAT(it) == CAT_BOOTS)  s->moveSpeedPct   += Str.bootsMoveMax * n;
        break;
    }
    case CAT_BAG:
        s->capacity += Tiers[Clampi(ITIER(it), 0, TIER_COUNT - 1)].bagCap;
        break;
    case CAT_RING: case CAT_NECKLACE: {
        double p = pct * (ICAT(it) == CAT_NECKLACE ? Str.necklaceFactor : 1.0);   /* Halskette = zwei Ringe */
        switch (IKIND(it)) {
        case JEW_WARRIOR:   s->attackPct += p; s->critChance += p * Str.jewWarriorCrit; break;
        case JEW_ASSASSIN:  s->critChance += p * Str.jewAssassinCrit; s->attackSpeedPct += p * Str.jewAssassinAs; break;
        case JEW_ELEMENTAL: s->maxManaPct += p * Str.jewElementalMana; s->manaRegenPct += p * Str.jewElementalRegen; break;
        case JEW_LIFE:      s->maxHpPct += p * Str.jewLifeHp; s->hpRegenPct += p * Str.jewLifeRegen; break;
        }
        break;
    }
    case CAT_WINGS:
        s->moveSpeedPct += WingsSpeedPct(ITIER(it));
        break;
    }
}

/* ---- Tränke ---- */
double PotionEffectPct(int kind, int tier) {
    tier = Clampi(tier, 0, TIER_COUNT - 1);
    return (kind >= 0 && kind < POT_COUNT) ? Tiers[tier].potEffect[kind] : 0;
}
int PotionDurationFrames(int tier) { return Tiers[Clampi(tier, 0, TIER_COUNT - 1)].potSeconds * 60; }
int PotionUseCost(int tier)        { return Tiers[Clampi(tier, 0, TIER_COUNT - 1)].potCost; }
int PotionKillRefill(int tier)     { return Tiers[Clampi(tier, 0, TIER_COUNT - 1)].potRefill; }

/* ================================================================== */
/* Namen / Beschreibung                                               */
/* ================================================================== */

void ItemName(const Item *it, char *buf, int n) {
    switch (ICAT(it)) {
    case CAT_WEAPON:
        { int sl = SlotOf(it); if (sl < SLOTS_PER_CLASS) snprintf(buf, n, "%s", WEAPON_NAMES[IKIND(it) % CLASS_COUNT][sl]); else snprintf(buf, n, "%s %d", ClassName(IKIND(it)), sl + 1); }
        break;
    case CAT_HELM: case CAT_CHEST: case CAT_GLOVES: case CAT_BOOTS:
        { int sl = SlotOf(it); if (sl < SLOTS_PER_CLASS) snprintf(buf, n, "%s%s", ARMOR_SETS[sl], ARMOR_PARTS[ICAT(it) - CAT_HELM]); else snprintf(buf, n, "Set %d %s", sl + 1, ARMOR_PARTS[ICAT(it) - CAT_HELM]); }
        break;
    case CAT_OFFHAND:
        snprintf(buf, n, "%s [%s]", OFFHAND_NAMES[IKIND(it) % CLASS_COUNT], TierName(ITIER(it)));
        break;
    case CAT_BAG:
        snprintf(buf, n, "Beutel [%s]", TierName(ITIER(it)));
        break;
    case CAT_RING: case CAT_NECKLACE:
        snprintf(buf, n, "%s [%s]", JewelryName(IKIND(it), ICAT(it) == CAT_NECKLACE), TierName(ITIER(it)));
        break;
    case CAT_POTION:
        snprintf(buf, n, "%s [%s]", PotionName(IKIND(it)), TierName(ITIER(it)));
        break;
    case CAT_WINGS:
        snprintf(buf, n, "Flügel [%s]", TierName(ITIER(it)));
        break;
    case CAT_MATERIAL:
        snprintf(buf, n, "%s [%s]", MaterialName(IKIND(it)), TierName(ITIER(it)));
        break;
    case CAT_STONE:
        snprintf(buf, n, "%s [%s]", StoneName(IKIND(it)), TierName(ITIER(it)));
        break;
    case CAT_SCROLL:
        snprintf(buf, n, "%s", ScrollName(IKIND(it)));
        break;
    default:
        if (it->id[0]) { char id[33]; ItemIdCopy(it, id); snprintf(buf, n, "? %s", id); } else snprintf(buf, n, "-");
    }
}

int ItemDescribe(const Item *it, char lines[][72], int max) {
    int c = 0;
    char a[32], b[32];
#define LINE(...) do { if (c < max) snprintf(lines[c++], 72, __VA_ARGS__); } while (0)
    if (ICAT(it) == CAT_NONE) return 0;
    LINE("%s - %s", CategoryName(ICAT(it)), TierName(ITIER(it)));
    if (ICAT(it) == CAT_WEAPON || ICAT(it) == CAT_OFFHAND) LINE("Klasse: %s", ClassName(IKIND(it)));
    if (ItemRequiredLevel(it) > 0 && ICAT(it) != CAT_MATERIAL) LINE("Benötigtes Helden-Level: %d", ItemRequiredLevel(it));
    if (ItemStoneKind(it) >= 0) LINE("Item-Level: %d / %d", it->value, ITEM_NORMAL_MAX_LEVEL);
    ItemStats s; memset(&s, 0, sizeof s);
    if (ICAT(it) != CAT_MATERIAL && ICAT(it) != CAT_POTION && ICAT(it) != CAT_STONE && ICAT(it) != CAT_SCROLL) ItemAddStats(&s, it);
    if (s.attack > 0)         { FormatNumber(s.attack, a, sizeof a);  LINE("Angriff: %s", a); }
    if (s.defense > 0)        { FormatNumber(s.defense, a, sizeof a); LINE("Rüstung: %s", a); }
    if (s.attackPct > 0)      LINE("Angriff: +%.1f%%", s.attackPct);
    if (s.critChance > 0)     LINE("Krit. Trefferchance: +%.1f%%", s.critChance);
    if (s.attackSpeedPct > 0) LINE("Angriffsgeschwindigkeit: +%.1f%%", s.attackSpeedPct);
    if (s.moveSpeedPct > 0)   LINE("Laufgeschwindigkeit: +%.1f%%", s.moveSpeedPct);
    if (s.maxManaPct > 0)     LINE("Max. Mana: +%.1f%%", s.maxManaPct);
    if (s.manaRegenPct > 0)   LINE("Manaregeneration: +%.1f%%", s.manaRegenPct);
    if (s.maxHpPct > 0)       LINE("Max. Leben: +%.1f%%", s.maxHpPct);
    if (s.hpRegenPct > 0)     LINE("Lebensregeneration: %.2f%%/s", s.hpRegenPct);
    if (s.capacity > 0)       LINE("Kistenkapazität: +%.0f", s.capacity);
    if (s.blockPct > 0)       LINE("Schadensreduktion: +%.1f%%", s.blockPct);
    if (s.healPowerPct > 0)   LINE("Heilkraft: +%.1f%%", s.healPowerPct);
    if (ICAT(it) == CAT_POTION) {
        double e = PotionEffectPct(IKIND(it), ITIER(it));
        switch (IKIND(it)) {
        case POT_HEALTH:   LINE("Stellt sofort %.0f%% Leben wieder her", e); break;
        case POT_MANA:     LINE("Stellt sofort %.0f%% Mana wieder her", e); break;
        case POT_SPEED:    LINE("+%.0f%% Laufgeschwindigkeit für %ds", e, PotionDurationFrames(ITIER(it)) / 60); break;
        case POT_ARMOR:    LINE("+%.0f%% Rüstung für %ds", e, PotionDurationFrames(ITIER(it)) / 60); break;
        case POT_ATKSPEED: LINE("+%.0f%% Angriffstempo für %ds", e, PotionDurationFrames(ITIER(it)) / 60); break;
        }
        LINE("%d Benutzungen pro Ladung, füllt sich bei Kills auf", 100 / PotionUseCost(ITIER(it)));
    }
    if (ICAT(it) == CAT_MATERIAL) LINE("Baumaterial (Tier: %s)", TierName(ITIER(it)));
    if (ICAT(it) == CAT_STONE) {
        const char *w[STONE_COUNT] = { "Waffen und Sekundärwaffen", "Helme, Brustpanzer, Handschuhe und Stiefel", "Ringe und Halsketten" };
        LINE("Verstärkt %s", w[IKIND(it) % STONE_COUNT]);
        LINE("nur Items des Tiers %s; bei Fehlschlag geht nur der Stein verloren", TierName(ITIER(it)));
    }
    if (ICAT(it) == CAT_SCROLL) {
        const char *w[SCR_COUNT] = { "Kistenchance x2", "Erfahrung x2", "Kistenchance (Tier-abhängig) x2 bis x64", "Gold x2" };
        LINE("Wirkung: %s", w[IKIND(it) % SCR_COUNT]);
        LINE("Dauer: %.0f Std. Echtzeit (addiert sich)", cfg.scroll_hours);
    }
    if (ICAT(it) == CAT_RING || ICAT(it) == CAT_NECKLACE || ICAT(it) == CAT_WINGS) LINE("Nicht herstellbar (Kisten, Zufallsbox, Premium-Shop)");
    if (ICAT(it) != CAT_MATERIAL && ICAT(it) != CAT_STONE && ICAT(it) != CAT_SCROLL) { FormatNumber(ItemSellValue(it), b, sizeof b); LINE("Verkaufswert: %s Gold", b); }
#undef LINE
    return c;
}

/* ================================================================== */
/* Wert, Rezepte                                                      */
/* ================================================================== */

static double BaseValue(const Item *it) {
    const TierConf *T = &Tiers[Clampi(ITIER(it), 0, TIER_COUNT - 1)];
    double t = T->valueMul, b = Str.valueBase * t;
    switch (ICAT(it)) {
    case CAT_WEAPON: case CAT_HELM: case CAT_CHEST: case CAT_GLOVES: case CAT_BOOTS:
        return b * (1.0 + Str.valueIdxStep * IIDX(it));
    case CAT_OFFHAND: return b * Str.valueOffhand;
    case CAT_BAG:     return b * Str.valueBag;
    case CAT_RING:    return b * Str.valueRing;
    case CAT_NECKLACE:return b * Str.valueNeck;
    case CAT_WINGS:   return b * Str.valueWings;
    case CAT_POTION:  return b * Str.valuePotion;
    case CAT_MATERIAL:return T->materialValue;
    case CAT_STONE:   return T->materialValue * 4.0;
    case CAT_SCROLL:  return 100.0;
    }
    return 0.0;
}

double ItemSellValue(const Item *it) {
    if (ICAT(it) == CAT_NONE) return 0.0;
    double v = BaseValue(it) * (1.0 + Str.valueLevel * ItemLevelOf(it)) * cfg.sell_factor;
    if (ItemIsStackable(it)) v = BaseValue(it) * cfg.sell_factor * (it->value ? it->value : 1);
    return floor(v < 1.0 ? 1.0 : v);
}

static int TierCount(int tier, int idx) { const TierConf *T = &Tiers[Clampi(tier, 0, TIER_COUNT - 1)]; return T->craftBase + T->craftStep * idx; }
#define SIMPLE_COUNT(t)  (Tiers[Clampi((t), 0, TIER_COUNT - 1)].craftSimple)
#define POTION_COUNT_(t) (Tiers[Clampi((t), 0, TIER_COUNT - 1)].craftPotion)

static const int CLASS_MATS[CLASS_COUNT][2] = {
    /* Knight  */ { MAT_ORE,     MAT_LEATHER },
    /* Mage    */ { MAT_WOOD,    MAT_ESSENCE },
    /* Archer  */ { MAT_WOOD,    MAT_LEATHER },
    /* Warrior */ { MAT_ORE,     MAT_WOOD    },
    /* Assassin*/ { MAT_LEATHER, MAT_ORE     },
    /* Shaman  */ { MAT_ESSENCE, MAT_LEATHER },
    /* Priest  */ { MAT_ORE,     MAT_ESSENCE },
};

static void AddMat(Recipe *r, int tier, int kind, int count) {
    if (count < 1) count = 1;
    r->mats[r->matCount++] = ItemMakeMaterial(tier, kind, count);
}

int ItemRecipe(const Item *t, Recipe *r) {
    memset(r, 0, sizeof *r);
    if (!ItemIsCraftable(t)) return 0;
    int tier = ITIER(t);
    int n;
    int a, b;
    Item base = *t; base.value = 0;
    switch (ICAT(t)) {
    case CAT_WEAPON:
        n = TierCount(tier, IIDX(t));
        a = CLASS_MATS[IKIND(t) % CLASS_COUNT][0]; b = CLASS_MATS[IKIND(t) % CLASS_COUNT][1];
        AddMat(r, tier, a, n); AddMat(r, tier, b, (n + 1) / 2);
        break;
    case CAT_OFFHAND:
        n = SIMPLE_COUNT(tier);
        a = CLASS_MATS[IKIND(t) % CLASS_COUNT][0]; b = CLASS_MATS[IKIND(t) % CLASS_COUNT][1];
        AddMat(r, tier, a, n); AddMat(r, tier, b, (n + 1) / 2);
        break;
    case CAT_HELM:   n = TierCount(tier, IIDX(t)); AddMat(r, tier, MAT_ORE, n);     AddMat(r, tier, MAT_LEATHER, (n + 1) / 2); break;
    case CAT_CHEST:  n = TierCount(tier, IIDX(t)); AddMat(r, tier, MAT_LEATHER, n); AddMat(r, tier, MAT_ORE, (n + 1) / 2);     break;
    case CAT_GLOVES: n = TierCount(tier, IIDX(t)); AddMat(r, tier, MAT_LEATHER, n); AddMat(r, tier, MAT_WOOD, (n + 1) / 2);    break;
    case CAT_BOOTS:  n = TierCount(tier, IIDX(t)); AddMat(r, tier, MAT_WOOD, n);    AddMat(r, tier, MAT_LEATHER, (n + 1) / 2); break;
    case CAT_BAG:
        n = SIMPLE_COUNT(tier);
        AddMat(r, tier, MAT_LEATHER, n); AddMat(r, tier, MAT_WOOD, (n + 1) / 2);
        break;
    case CAT_POTION: {
        static const int second[POT_COUNT] = { MAT_WOOD, MAT_ORE, MAT_LEATHER, MAT_ORE, MAT_WOOD };
        n = POTION_COUNT_(tier);
        AddMat(r, tier, MAT_ESSENCE, n); AddMat(r, tier, second[IKIND(t) % POT_COUNT], (n + 1) / 2);
        break;
    }
    }
    r->gold = floor(BaseValue(&base) * cfg.craft_gold_factor);
    return 1;
}

/* ================================================================== */
/* Kisten-Loot                                                        */
/* ================================================================== */

#define W_WEAPON   cfg.loot_w_weapon
#define W_OFFHAND  cfg.loot_w_offhand
#define W_HELM     cfg.loot_w_helm
#define W_CHEST    cfg.loot_w_chest
#define W_GLOVES   cfg.loot_w_gloves
#define W_BOOTS    cfg.loot_w_boots
#define W_BAG      cfg.loot_w_bag
#define W_POTION   cfg.loot_w_potion
#define W_RING     cfg.loot_w_ring
#define W_NECKLACE cfg.loot_w_necklace
#define W_TOTAL (W_WEAPON+W_OFFHAND+W_HELM+W_CHEST+W_GLOVES+W_BOOTS+W_BAG+W_POTION+W_RING+W_NECKLACE)

static int EligibleSlots(int tier, int mapLevel, int *out) {
    int c = 0;
    for (int i = 0; i < TierSlotCount(tier); i++)
        if (Tiers[tier].slotLevel[i] <= mapLevel) out[c++] = i;
    return c;
}

int ItemRollFromChest(int tier, int mapLevel, Item *out) {
    if (rand() % (int)cfg.chest_wings_den == 0) { *out = ItemMake(CAT_WINGS, tier, 0, 0); return 1; }
    if (rand() % 100 >= (int)cfg.chest_item_percent) return 0;
    for (int tries = 0; tries < 8; tries++) {
        double r = (rand() / (RAND_MAX + 1.0)) * (W_TOTAL); int cat;
        if      ((r -= W_WEAPON)   < 0) cat = CAT_WEAPON;
        else if ((r -= W_OFFHAND)  < 0) cat = CAT_OFFHAND;
        else if ((r -= W_HELM)     < 0) cat = CAT_HELM;
        else if ((r -= W_CHEST)    < 0) cat = CAT_CHEST;
        else if ((r -= W_GLOVES)   < 0) cat = CAT_GLOVES;
        else if ((r -= W_BOOTS)    < 0) cat = CAT_BOOTS;
        else if ((r -= W_BAG)      < 0) cat = CAT_BAG;
        else if ((r -= W_POTION)   < 0) cat = CAT_POTION;
        else if ((r -= W_RING)     < 0) cat = CAT_RING;
        else                            cat = CAT_NECKLACE;
        int slots[MAX_TIER_SLOTS], n;
        switch (cat) {
        case CAT_WEAPON:
            n = EligibleSlots(tier, mapLevel, slots);
            if (n == 0) continue;
            *out = ItemMake(CAT_WEAPON, tier, rand() % CLASS_COUNT, slots[rand() % n]);
            return 1;
        case CAT_HELM: case CAT_CHEST: case CAT_GLOVES: case CAT_BOOTS:
            n = EligibleSlots(tier, mapLevel, slots);
            if (n == 0) continue;
            *out = ItemMake(cat, tier, 0, slots[rand() % n]);
            return 1;
        case CAT_OFFHAND:
            if (TierMinMapLevel(tier) > mapLevel) continue;
            *out = ItemMake(cat, tier, rand() % CLASS_COUNT, 0);
            return 1;
        case CAT_BAG:
            *out = ItemMake(cat, tier, 0, 0);
            return 1;
        case CAT_POTION:
            *out = ItemMake(cat, tier, rand() % POT_COUNT, 0);
            return 1;
        default:   /* Ring / Halskette */
            *out = ItemMake(cat, tier, rand() % JEW_COUNT, 0);
            return 1;
        }
    }
    return 0;
}

/* Zufälliger Ring (necklace = 0) bzw. Halskette (1): Tier nach Kistenchance gewichtet (1/chestDen), Art gleichverteilt */
Item ItemRandomJewelry(int necklace) {
    double w[TIER_COUNT], tot = 0;
    for (int t = 0; t < TIER_COUNT; t++) { w[t] = 1.0 / (double)Tiers[t].chestDen; tot += w[t]; }
    double r = (rand() / (RAND_MAX + 1.0)) * tot; int tier = TIER_COUNT - 1;
    for (int t = 0; t < TIER_COUNT; t++) { if ((r -= w[t]) < 0) { tier = t; break; } }
    return ItemMake(necklace ? CAT_NECKLACE : CAT_RING, tier, rand() % JEW_COUNT, 0);
}

Item ChestLoot(int tier, int mapLevel) {
    Item it;
    if (ItemRollFromChest(tier, mapLevel, &it)) return it;
    int count = 1 + rand() % (tier >= TIER_BOSS ? 1 : 3);
    return ItemMakeMaterial(tier, rand() % MAT_COUNT, count);
}

/* ================================================================== */
/* Balancing                                                          */
/* ================================================================== */

double PowerCurve(double level) {
    if (level < 0) level = 0;
    return cfg.power_base * pow(10.0, cfg.power_exp * level / 100.0);
}
double MonsterBaseHP(int l)     { return cfg.monster_hp_factor * PowerCurve(l); }
double MonsterBaseAttack(int l) { return cfg.monster_atk_factor * PowerCurve(l); }
double MonsterArmorK(int l)     { return cfg.monster_armor_factor * PowerCurve(l); }
double GoldPerKill(int l)       { return cfg.gold_per_kill_factor * PowerCurve(l); }
double XpNeeded(int l)          { double q = l / 100.0; return cfg.hero_xp_base * pow(10.0, cfg.hero_xp_growth * l + cfg.hero_xp_curve * q * q); }
double XpForKill(int l)         { return cfg.kill_xp_base * pow(10.0, cfg.kill_xp_growth * l); }
double PlayerXpNeeded(int l)    { return cfg.player_xp_base * pow(10.0, cfg.player_xp_growth * l); }

int HeroSlotsForPlayerLevel(int pl) {
    int n = 1;                                   /* der erste Held ist immer verfügbar */
    for (int i = 0; i < cfgHeroUnlockN && n < 16; i++) if (pl >= cfgHeroUnlock[i]) n++;
    return n;
}
double HeroBaseHP(int c, int l)     { return cfg.hero_hp_base * ClassCfg[c % CLASS_COUNT].hpMul * pow(10.0, cfg.hero_hp_growth * l / 100.0); }
double HeroBaseMana(int c, int l)   { return cfg.hero_mana_base * ClassCfg[c % CLASS_COUNT].manaMul * pow(10.0, cfg.hero_mana_growth * l / 100.0); }
double HeroBaseAttack(int c, int l) { return cfg.hero_atk_base * ClassCfg[c % CLASS_COUNT].atkMul * pow(10.0, cfg.hero_atk_growth * l / 100.0); }
double ClassBaseMoveSpeed(int c)    { return ClassCfg[c % CLASS_COUNT].moveSpeed; }
int    ClassAttackInterval(int c)   { return ClassCfg[c % CLASS_COUNT].atkInterval; }
double ClassAttackRange(int c)      { return ClassCfg[c % CLASS_COUNT].range; }
int    ClassIsRanged(int c)         { return ClassCfg[c % CLASS_COUNT].ranged; }

void FormatNumber(double v, char *buf, int n) {
    if (v < 0) v = 0;
    if (v < 1000.0)            snprintf(buf, n, "%.0f", v);
    else if (v < 1e6)          snprintf(buf, n, "%.1fK", v / 1e3);
    else if (v < 1e9)          snprintf(buf, n, "%.2fM", v / 1e6);
    else if (v < 1e12)         snprintf(buf, n, "%.2fB", v / 1e9);
    else                       snprintf(buf, n, "%.2fT", v / 1e12);
}

/* ================================================================== */
/* strength.dat / tiers.dat laden                                   */
/* ================================================================== */

static unsigned int ParseColor(ConfDoc *d, int sec, const char *key) {
    const char *v = ConfStr(d, sec, key, 1);
    return v ? (unsigned int)strtoul(v, NULL, 16) : 0;
}

static void LoadStrength(ConfDoc *d) {
    double a[8];
    memset(&Str, 0, sizeof Str);
    if (ConfNums(d, 0, "armor_weight", a, 4, 1) == 4) for (int i = 0; i < 4; i++) Str.armorWeight[i] = a[i];
    else ConfError(d, 0, "armor_weight braucht 4 Werte (Helm Brust Handschuhe Stiefel)");
#define N(field, key) Str.field = ConfNum(d, 0, key);
    N(offhandStrength, "offhand_strength") N(itemLevelBonus, "item_level_bonus")
    N(helmCritMax, "helm_crit_max") N(glovesAtkSpeedMax, "gloves_attack_speed_max") N(bootsMoveMax, "boots_move_speed_max")
    N(offKnightBlock, "offhand_knight_block") N(offKnightBlockMax, "offhand_knight_block_max") N(offWarriorAtk, "offhand_warrior_attack")
    N(offMageMana, "offhand_mage_mana") N(offArcherAs, "offhand_archer_attack_speed") N(offAssassinCrit, "offhand_assassin_crit")
    N(offShamanRegen, "offhand_shaman_mana_regen") N(offPriestHeal, "offhand_priest_heal")
    N(jewWarriorCrit, "jewelry_warrior_crit") N(jewAssassinCrit, "jewelry_assassin_crit") N(jewAssassinAs, "jewelry_assassin_attack_speed")
    N(jewElementalMana, "jewelry_elemental_mana") N(jewElementalRegen, "jewelry_elemental_regen")
    N(jewLifeHp, "jewelry_life_hp") N(jewLifeRegen, "jewelry_life_regen") N(necklaceFactor, "necklace_factor")
    N(valueBase, "value_base") N(valueIdxStep, "value_index_step") N(valueOffhand, "value_offhand") N(valueBag, "value_bag")
    N(valueRing, "value_ring") N(valueNeck, "value_necklace") N(valueWings, "value_wings") N(valuePotion, "value_potion") N(valueLevel, "value_level")
#undef N
    int nc = ConfSectionCount(d, "class");
    if (nc != CLASS_COUNT) ConfError(d, 0, "es müssen genau %d [class]-Abschnitte vorhanden sein (gefunden: %d)", CLASS_COUNT, nc);
    for (int c = 0; c < CLASS_COUNT && c < nc; c++) {
        int s = ConfSection(d, "class", c);
        ClassConf *k = &ClassCfg[c];
        k->hpMul = ConfNum(d, s, "hp"); k->manaMul = ConfNum(d, s, "mana"); k->atkMul = ConfNum(d, s, "attack");
        k->moveSpeed = ConfNum(d, s, "move_speed"); k->range = ConfNum(d, s, "range");
        k->atkInterval = (int)ConfNum(d, s, "attack_interval"); k->ranged = (int)ConfNum(d, s, "ranged");
    }
    int ts = ConfSection(d, "table", 0);
    if (ts < 0) { ConfError(d, 0, "Abschnitt [table] fehlt"); return; }
    int it = 0; const char *v;
    while (ConfNext(d, ts, "row", &it, &v, NULL)) {
        if (Str.rows >= MAX_SLOT_TOTAL) { ConfError(d, 0, "zu viele Tabellenzeilen (max. %d)", MAX_SLOT_TOTAL); break; }
        double r[22];
        int n = ConfParseNums(v, r, 22);
        if (n != ITEM_MAX_LEVEL + 1) { ConfError(d, 0, "Tabellenzeile %d hat %d statt %d Werten", Str.rows + 1, n, ITEM_MAX_LEVEL + 1); continue; }
        memcpy(Str.table[Str.rows++], r, sizeof r);
    }
}

static void LoadTiers(ConfDoc *d) {
    int n = ConfSectionCount(d, "tier");
    if (n != TIER_COUNT) { ConfError(d, 0, "es müssen genau %d [tier]-Abschnitte vorhanden sein (gefunden: %d)", TIER_COUNT, n); return; }
    int first = 0;
    for (int t = 0; t < TIER_COUNT; t++) {
        int s = ConfSection(d, "tier", t);
        TierConf *T = &Tiers[t];
        memset(T, 0, sizeof *T);
        const char *nm = ConfStr(d, s, "name", 1);
        snprintf(T->name, sizeof T->name, "%s", nm ? nm : "?");
        T->color = ParseColor(d, s, "color"); T->colorDark = ParseColor(d, s, "color_dark");
        T->chestDen = (long)ConfNum(d, s, "chest_denominator");
        if (T->chestDen < 1) T->chestDen = 1;
        double lv[MAX_TIER_SLOTS];
        int cnt = ConfNums(d, s, "slot_levels", lv, MAX_TIER_SLOTS, 1);
        if (cnt < 1) { ConfError(d, 0, "tier %d: slot_levels braucht mindestens einen Wert", t + 1); cnt = 1; lv[0] = 0; }
        T->slotCount = cnt; T->slotFirst = first; first += cnt;
        for (int i = 0; i < cnt; i++) T->slotLevel[i] = (int)lv[i];
        T->effectPct = ConfNum(d, s, "effect_pct"); T->wingsPct = ConfNum(d, s, "wings_speed_pct");
        T->bagCap = ConfNum(d, s, "bag_capacity"); T->chestArmorCap = ConfNum(d, s, "chest_armor_capacity");
        double pe[POT_COUNT];
        if (ConfNums(d, s, "potion_effect", pe, POT_COUNT, 1) == POT_COUNT) for (int i = 0; i < POT_COUNT; i++) T->potEffect[i] = pe[i];
        else ConfError(d, 0, "tier %d: potion_effect braucht %d Werte (Heil Mana Tempo Rüstung Angriffstempo)", t + 1, POT_COUNT);
        T->potSeconds = (int)ConfNum(d, s, "potion_seconds"); T->potCost = (int)ConfNum(d, s, "potion_cost"); T->potRefill = (int)ConfNum(d, s, "potion_refill");
        T->craftBase = (int)ConfNum(d, s, "craft_base"); T->craftStep = (int)ConfNum(d, s, "craft_step");
        T->craftSimple = (int)ConfNum(d, s, "craft_simple"); T->craftPotion = (int)ConfNum(d, s, "craft_potion");
        T->valueMul = ConfNum(d, s, "value_mul"); T->materialValue = ConfNum(d, s, "material_value");
        T->monHp = ConfNum(d, s, "monster_hp"); T->monAtk = ConfNum(d, s, "monster_attack"); T->monXp = ConfNum(d, s, "monster_xp");
        T->monGold = ConfNum(d, s, "monster_gold"); T->monSize = ConfNum(d, s, "monster_size");
        T->monSpawnPct = ConfNum(d, s, "monster_spawn_percent"); T->monChestRolls = (int)ConfNum(d, s, "monster_chest_rolls");
        T->shopUnlock = (int)ConfNum(d, s, "shop_unlock_level"); T->shopStockBase = (int)ConfNum(d, s, "shop_stock_base");
        T->shopStockVar = (int)ConfNum(d, s, "shop_stock_random"); T->shopStockMax = (int)ConfNum(d, s, "shop_stock_max");
    }
}

int LoadItemConfigs(const char *dir) {
    int before = confErrors;
    char path[256];
    ConfDoc d;
    snprintf(path, sizeof path, "%s%sstrength.dat", dir, *dir ? "/" : "");
    if (!ConfLoad(&d, path)) { fprintf(stderr, "Fehler: %s nicht gefunden\n", path); return confErrors++ - before + 1; }
    LoadStrength(&d);
    ConfFree(&d);
    snprintf(path, sizeof path, "%s%stiers.dat", dir, *dir ? "/" : "");
    if (!ConfLoad(&d, path)) { fprintf(stderr, "Fehler: %s nicht gefunden\n", path); return confErrors++ - before + 1; }
    LoadTiers(&d);
    int total = 0; for (int t = 0; t < TIER_COUNT; t++) total += Tiers[t].slotCount;
    if (Str.rows != total) ConfError(&d, 0, "strength.dat hat %d Tabellenzeilen, tiers.dat definiert aber %d Waffen-/Rüstungs-Slots", Str.rows, total);
    ConfFree(&d);
    RegistryBuild();
    return confErrors - before;
}

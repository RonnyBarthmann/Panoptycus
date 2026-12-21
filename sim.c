/* Simulation: Helden, Inventar, Karten-Instanzen, Monster-KI, Kampf, Skills.
 * (wird von game.c eingebunden; alle Zustände sind globale Arrays) */

#define M_PIMALDAUMEN 3.14159265358979323846
#define BIGFLOAT 9999999999999999.9

static Hero       heroes[MAX_HEROES];
static Instance   instances[MAX_HEROES];
static Projectile projectiles[MAX_PROJECTILES];
static Player     player;
static FloatText  floatTexts[MAX_FLOATTEXT];
static int        engineStep;

/* Visuelle Effekte (Blitze, Ringe, Kegel) */
enum { FX_BOLT = 0, FX_RING, FX_CONE, FX_FLASH, FX_CIRCLE, FX_CLOUD, FX_STRIKE, FX_HEAL, FX_AURA, FX_STREAK };
typedef struct { int used, inst, kind, life, maxLife; double x, y, x2, y2, r; unsigned int color; } Effect;
#define MAX_FX 256
static Effect fxs[MAX_FX];

#define HERO_RADIUS      26

/* ================================================================== */
/* Mathe                                                              */
/* ================================================================== */

static double Dist(double x1, double y1, double x2, double y2) {
    double dx = x2 - x1, dy = y2 - y1;
    return sqrt(dx * dx + dy * dy);
}
/* 0 = oben, im Uhrzeigersinn (wie bisher) */
static double LookAt(double x, double y, double tx, double ty) {
    double a = atan2(ty - y, tx - x) * (180.0 / M_PIMALDAUMEN) + 90.0;
    if (a < 0.0) a += 360.0;
    return a;
}
static double AngleDiff(double a, double b) {
    double d = fmod(a - b, 360.0);
    if (d > 180.0) d -= 360.0;
    if (d < -180.0) d += 360.0;
    return d;
}
static void Dir(double angle, double *dx, double *dy) {
    double r = angle / (180.0 / M_PIMALDAUMEN);
    *dx = sin(r); *dy = -cos(r);
}
static int Rnd(int n) { return n > 0 ? rand() % n : 0; }
static double Rnd01(void) { return rand() / (RAND_MAX + 1.0); }

/* ---- Schriftrollen: aktiv <=> Endzeit liegt nach der "Spielzeit". Im Normalbetrieb ist das die Echtzeit; beim Nachholen
 * von Offline-Zeit (Schritt für Schritt) wird gSimNow weit in die Zukunft gesetzt, damit keine Rolle wirkt. ---- */
static long long gSimNow = 0;      /* 0 = Echtzeit */
static int ScrollActive(int k) {
    if (k < 0 || k >= SCR_COUNT || player.scrollUntil[k] <= 0) return 0;
    return player.scrollUntil[k] > (gSimNow > 0 ? gSimNow : (long long)time(NULL));
}
static double ScrollXpMul(void)   { return ScrollActive(SCR_XP) ? 2.0 : 1.0; }
static double ScrollGoldMul(void) { return ScrollActive(SCR_GOLD) ? 2.0 : 1.0; }
/* Kistenchance der Stufe t: 1/chestDen, mit Erkundung (x2) und Glück (x2..x64 je Stufe), höchstens 100 % */
static double ChestChance(int t) {
    double p = 1.0 / (double)TierChestDenominator(t);
    if (ScrollActive(SCR_EXPLORE)) p *= 2.0;
    if (ScrollActive(SCR_LUCK)) p *= (double)(1 << (t + 1));
    return p > 1.0 ? 1.0 : p;
}

static void rotate_point(double *x, double *y, double a) {
    a = fmod(a, 360.0);
    if (a < 0.0) a += 360.0;
    double rad = a * (M_PIMALDAUMEN / 180.0);
    double nx = (*x) * cos(rad) - (*y) * sin(rad);
    double ny = (*x) * sin(rad) + (*y) * cos(rad);
    *x = nx; *y = ny;
}

/* ================================================================== */
/* Popups / Effekte                                                   */
/* ================================================================== */

static void AddFloat(int inst, double x, double y, double value, unsigned int color, int kind) {
    for (int i = 0; i < MAX_FLOATTEXT; i++) {
        if (floatTexts[i].life <= 0) {
            floatTexts[i].inst = inst; floatTexts[i].x = x; floatTexts[i].y = y;
            floatTexts[i].life = 45; floatTexts[i].value = value;
            floatTexts[i].color = (int)color; floatTexts[i].kind = kind;
            return;
        }
    }
}
static void AddFx(int inst, int kind, double x, double y, double x2, double y2, double r, int life, unsigned int color) {
    for (int i = 0; i < MAX_FX; i++) {
        if (!fxs[i].used) {
            fxs[i].used = 1; fxs[i].inst = inst; fxs[i].kind = kind;
            fxs[i].x = x; fxs[i].y = y; fxs[i].x2 = x2; fxs[i].y2 = y2; fxs[i].r = r;
            fxs[i].life = fxs[i].maxLife = life; fxs[i].color = color;
            return;
        }
    }
}

/* ================================================================== */
/* Inventar                                                           */
/* ================================================================== */


static int InvAdd(const Item *it) {
    if (ItemIsEmpty(it)) return 1;
    if (ItemIsStackable(it)) {
        for (int i = 0; i < MAX_INV; i++) {
            Item *s = &player.inv[i];
            if (ItemSame(s, it) && s->value < STACK_MAX) {
                int space = STACK_MAX - s->value, add = it->value < space ? it->value : space;
                s->value += add;
                if (add == it->value) return 1;
                Item rest = *it; rest.value -= add;
                return InvAdd(&rest);
            }
        }
    }
    for (int i = 0; i < MAX_INV; i++) {
        if (ItemIsEmpty(&player.inv[i])) { player.inv[i] = *it; return 1; }
    }
    return 0;
}
static int InvFreeSlots(void) {
    int n = 0;
    for (int i = 0; i < MAX_INV; i++) if (ItemIsEmpty(&player.inv[i])) n++;
    return n;
}
/* Anzahl eines Stapel-Items (Material, Steine ...) im Inventar */
static int InvCountItem(const Item *proto) {
    int n = 0;
    for (int i = 0; i < MAX_INV; i++) if (ItemSame(&player.inv[i], proto)) n += player.inv[i].value;
    return n;
}
static void InvTakeItem(const Item *proto, int n) {
    for (int i = 0; i < MAX_INV && n > 0; i++) {
        Item *s = &player.inv[i];
        if (!ItemSame(s, proto)) continue;
        int t = s->value < n ? s->value : n;
        s->value -= t; n -= t;
        if (s->value == 0) memset(s, 0, sizeof *s);
    }
}
static int RecipeAffordable(const Recipe *r) {
    if (player.gold < r->gold) return 0;
    for (int i = 0; i < r->matCount; i++) if (InvCountItem(&r->mats[i]) < r->mats[i].value) return 0;
    return 1;
}
static void RecipePay(const Recipe *r) {
    player.gold -= r->gold;
    for (int i = 0; i < r->matCount; i++) InvTakeItem(&r->mats[i], r->mats[i].value);
}
static int InvCompare(const void *a, const void *b) {
    const Item *x = a, *y = b;
    if (ItemIsEmpty(x) != ItemIsEmpty(y)) return ItemIsEmpty(x) - ItemIsEmpty(y);
    if (ICAT(x) != ICAT(y)) return ICAT(x) - ICAT(y);
    if (ITIER(x) != ITIER(y)) return ITIER(y) - ITIER(x);
    if (IKIND(x) != IKIND(y)) return IKIND(x) - IKIND(y);
    if (IIDX(x) != IIDX(y)) return IIDX(y) - IIDX(x);
    return y->value - x->value;
}
static void InvSort(void) { qsort(player.inv, MAX_INV, sizeof(Item), InvCompare); }

/* ================================================================== */
/* Helden: Werte, Ausrüstung, Level                                   */
/* ================================================================== */

static int  HeroCount(void) { int n = 0; for (int i = 0; i < MAX_HEROES; i++) if (heroes[i].isHero) n++; return n; }
static int  HeroSlots(void) { return HeroSlotsForPlayerLevel(player.level); }

static void RecalcHero(int h) {
    Hero *H = &heroes[h];
    ItemStats s; memset(&s, 0, sizeof s);
    for (int i = 0; i < EQ_COUNT; i++) {
        if (i >= EQ_POT1 && i <= EQ_POT3) continue;
        if (!ItemIsEmpty(&H->equip[i])) ItemAddStats(&s, &H->equip[i]);
    }
    double hpRatio = H->hpMax > 0 ? H->hp / H->hpMax : 1.0;
    double mpRatio = H->manaMax > 0 ? H->mana / H->manaMax : 1.0;
    H->hpMax   = HeroBaseHP(H->class, H->level) * (1.0 + s.maxHpPct / 100.0);
    H->manaMax = HeroBaseMana(H->class, H->level) * (1.0 + s.maxManaPct / 100.0);
    H->hp = H->hpMax * hpRatio; H->mana = H->manaMax * mpRatio;
    H->atk = (HeroBaseAttack(H->class, H->level) + s.attack) * (1.0 + s.attackPct / 100.0);
    H->def = s.defense;
    H->crit = 5.0 + s.critChance; if (H->crit > 80.0) H->crit = 80.0;
    H->critMul = (H->class == CLASS_Assassin) ? 2.5 : 2.0;
    H->atkSpeed = 1.0 + s.attackSpeedPct / 100.0;
    H->moveSpeed = ClassBaseMoveSpeed(H->class) * (1.0 + s.moveSpeedPct / 100.0);
    H->manaRegen = H->manaMax * 0.015 * (1.0 + s.manaRegenPct / 100.0);
    H->hpRegen = H->hpMax * (0.002 + s.hpRegenPct / 100.0);
    H->healPower = s.healPowerPct;
    H->block = s.blockPct > 60.0 ? 60.0 : s.blockPct;
    H->capacity = (int)cfg.chest_base_capacity + (int)(s.capacity + 0.5);
}

static int SkillUnlocked(int h, int skill) {
    return skill >= 0 && skill < SKILL_COUNT && SkillDefs[skill].cls == heroes[h].class && heroes[h].level >= SkillDefs[skill].unlock;
}

static void HeroAutoAssignSkills(int h) {
    Hero *H = &heroes[h];
    for (int s = 0; s < 4; s++)
        if (H->skillSlots[s] >= 0 && !SkillUnlocked(h, H->skillSlots[s])) H->skillSlots[s] = -1;
    for (int s = 0; s < 4; s++) {
        if (H->skillSlots[s] >= 0) continue;
        for (int i = 0; i < SKILLS_PER_CLASS; i++) {
            int id = SKILL_ID(H->class, i), used = 0;
            for (int k = 0; k < 4; k++) if (H->skillSlots[k] == id) used = 1;
            if (!used && SkillUnlocked(h, id)) { H->skillSlots[s] = id; break; }
        }
    }
}

static int EquipSlotFor(const Item *it, int preferred) {
    switch (ICAT(it)) {
    case CAT_WEAPON:   return EQ_WEAPON;
    case CAT_OFFHAND:  return EQ_OFFHAND;
    case CAT_HELM:     return EQ_HELM;
    case CAT_CHEST:    return EQ_CHEST;
    case CAT_GLOVES:   return EQ_GLOVES;
    case CAT_BOOTS:    return EQ_BOOTS;
    case CAT_BAG:      return EQ_BAG;
    case CAT_NECKLACE: return EQ_NECK;
    case CAT_WINGS:    return EQ_WINGS;
    case CAT_RING:
        if (preferred == EQ_RING1 || preferred == EQ_RING2) return preferred;
        return EQ_RING1;      /* wird in HeroEquip auf freien Ring-Slot umgelenkt */
    case CAT_POTION:
        if (preferred >= EQ_POT1 && preferred <= EQ_POT3) return preferred;
        return EQ_POT1;
    }
    return -1;
}

/* 0 = ok, sonst Grund (für die UI) */
static const char *HeroEquipProblem(int h, const Item *it) {
    if (ItemIsEmpty(it) || EquipSlotFor(it, -1) < 0) return "Nicht ausrüstbar";
    if ((ICAT(it) == CAT_WEAPON || ICAT(it) == CAT_OFFHAND) && IKIND(it) != heroes[h].class) return "Falsche Klasse";
    if (ItemRequiredLevel(it) > heroes[h].level) return "Held-Level zu niedrig";
    return NULL;
}

/* Legt inv[invIdx] an. Das bisherige Item landet im Inventar. */
static int HeroEquip(int h, int invIdx, int preferredSlot) {
    Item it = player.inv[invIdx];
    if (HeroEquipProblem(h, &it)) return 0;
    int slot = EquipSlotFor(&it, preferredSlot);
    if (ICAT(&it) == CAT_RING && preferredSlot != EQ_RING1 && preferredSlot != EQ_RING2)
        slot = ItemIsEmpty(&heroes[h].equip[EQ_RING1]) ? EQ_RING1 : (ItemIsEmpty(&heroes[h].equip[EQ_RING2]) ? EQ_RING2 : EQ_RING1);
    if (ICAT(&it) == CAT_POTION && (preferredSlot < EQ_POT1 || preferredSlot > EQ_POT3)) {
        slot = EQ_POT1;
        for (int s = EQ_POT1; s <= EQ_POT3; s++) if (ItemIsEmpty(&heroes[h].equip[s])) { slot = s; break; }
    }
    Item old = heroes[h].equip[slot];
    heroes[h].equip[slot] = it;
    memset(&player.inv[invIdx], 0, sizeof(Item));
    if (!ItemIsEmpty(&old)) InvAdd(&old);
    RecalcHero(h);
    return 1;
}
static int HeroUnequip(int h, int slot) {
    if (ItemIsEmpty(&heroes[h].equip[slot])) return 0;
    if (!InvAdd(&heroes[h].equip[slot])) return 0;
    memset(&heroes[h].equip[slot], 0, sizeof(Item));
    RecalcHero(h);
    return 1;
}

/* Statistik für den Offline-Fortschritt (Zusammenfassung) */
static double gStatHeroXp = 0, gStatPlayerXp = 0;
static long long gStatChests[TIER_COUNT];

static void HeroGainXp(int h, double xp) {
    Hero *H = &heroes[h];
    if (H->level >= HERO_MAX_LEVEL) return;
    gStatHeroXp += xp;
    H->xp += xp;
    while (H->level < HERO_MAX_LEVEL && H->xp >= XpNeeded(H->level)) {
        H->xp -= XpNeeded(H->level);
        H->level++;
        RecalcHero(h);
        H->hp = H->hpMax; H->mana = H->manaMax;
        HeroAutoAssignSkills(h);
    }
    if (H->level >= HERO_MAX_LEVEL) H->xp = 0;
}
static void PlayerGainXp(double xp) {
    if (player.level >= PLAYER_MAX_LEVEL) return;
    gStatPlayerXp += xp;
    player.xp += xp;
    while (player.level < PLAYER_MAX_LEVEL && player.xp >= PlayerXpNeeded(player.level)) {
        player.xp -= PlayerXpNeeded(player.level);
        player.level++;
    }
}

static void ClearHero(int h) {
    memset(&heroes[h], 0, sizeof heroes[h]);
    heroes[h].stage = -1; heroes[h].inst = -1; heroes[h].focus = -1; heroes[h].partner = -1;
    for (int i = 0; i < 4; i++) heroes[h].skillSlots[i] = -1;
    heroes[h].hpMax = heroes[h].manaMax = 1; heroes[h].hp = heroes[h].mana = 1;
    heroes[h].autoNext = 1;
}

/* legt einen neuen Helden der Klasse an; -1 falls kein Platz */
static int CreateHero(int cls) {
    if (HeroCount() >= HeroSlots()) return -1;
    int h = -1;
    for (int i = 0; i < MAX_HEROES; i++) if (!heroes[i].isHero) { h = i; break; }
    if (h < 0) return -1;
    ClearHero(h);
    Hero *H = &heroes[h];
    H->isHero = 1; H->class = cls; H->level = 1;
    H->chestMask = (1u << TIER_COUNT) - 1;
    H->autopilotEnabled = 1;
    int n = 1;
    for (int i = 0; i < MAX_HEROES; i++) if (i != h && heroes[i].isHero && heroes[i].class == cls) n++;
    snprintf(H->name, sizeof H->name, "%s %d", ClassName(cls), n);
    H->equip[EQ_WEAPON] = ItemMake(CAT_WEAPON, TIER_NORMAL, cls, 0);
    H->equip[EQ_POT1] = ItemMake(CAT_POTION, TIER_NORMAL, POT_HEALTH, 0);
    H->equip[EQ_POT2] = ItemMake(CAT_POTION, TIER_NORMAL, POT_MANA, 0);
    HeroAutoAssignSkills(h);
    RecalcHero(h);
    H->hp = H->hpMax; H->mana = H->manaMax;
    return h;
}

/* ================================================================== */
/* Kisten                                                             */
/* ================================================================== */

static int HeroChestTotal(int h) { int n = 0; for (int t = 0; t < TIER_COUNT; t++) n += heroes[h].chests[t]; return n; }

static int gChestNoLimit = 0;     /* 1 = Kisten ohne Rucksack-Limit (Nachholen von Offline-Zeit) */
static void AddChest(int h, int tier, int mapLevel) {
    Hero *H = &heroes[h];
    if (!(H->chestMask & (1u << tier))) return;         /* Stufe abgewählt: Kiste wird nicht aufgehoben */
    if (!gChestNoLimit && HeroChestTotal(h) >= H->capacity) return;      /* Rucksack voll: Kiste verfällt (nicht beim Nachholen von Offline-Zeit) */
    H->chests[tier]++; gStatChests[tier]++;
    if (mapLevel > H->chestLevel[tier]) H->chestLevel[tier] = mapLevel;
}

static int gAutoDisCount = 0;      /* beim Kistenöffnen automatisch zerlegte Gegenstände (Zähler für die Meldung) */
/* öffnet alle Kisten eines Helden ins Spieler-Inventar. Rückgabe: Anzahl geöffnet */
static int CollectChests(int h, int *outItems) {
    Hero *H = &heroes[h];
    int opened = 0, items = 0;
    for (int t = TIER_COUNT - 1; t >= 0; t--) {
        while (H->chests[t] > 0) {
            Item it = ChestLoot(t, H->chestLevel[t] > 0 ? H->chestLevel[t] : 1);
            DisassemblyResult dr;
            int cat = ICAT(&it), isGear = cat != CAT_MATERIAL && cat != CAT_STONE && cat != CAT_SCROLL;
            if (isGear && (player.autoDisMask >> ITIER(&it) & 1) && ItemDisassemble(&it, &dr)) {   /* automatisch zerlegen */
                Item m = ItemMakeMaterial(dr.matKind, dr.matAmount);
                if (!InvAdd(&m)) return opened;
                if (dr.stones > 0) { Item st = ItemMakeStack(CAT_STONE, dr.stoneTier, dr.stoneKind, dr.stones); InvAdd(&st); }
                player.gold += dr.gold; gAutoDisCount++;
                H->chests[t]--; opened++;
                continue;
            }
            if (!InvAdd(&it)) return opened;           /* Inventar voll */
            if (cat != CAT_MATERIAL) items++;
            H->chests[t]--; opened++;
        }
        H->chestLevel[t] = 0;
    }
    if (outItems) *outItems = items;
    return opened;
}

/* ================================================================== */
/* Potions                                                            */
/* ================================================================== */

static void HeroFillPotions(int h, int refill) {
    for (int s = EQ_POT1; s <= EQ_POT3; s++) {
        Item *p = &heroes[h].equip[s];
        if (ICAT(p) != CAT_POTION) continue;
        double add = refill < 0 ? 100 : PotionKillRefill(ITIER(p));
        PotionSetCharge(p, PotionCharge(p) + add);
    }
}

static int HeroBuffActive(int h, int b) { return heroes[h].buffF[b] > 0; }
static double HeroBuffPct(int h, int b) { return heroes[h].buffF[b] > 0 ? heroes[h].buffPct[b] : 0.0; }
static void HeroSetBuff(int h, int b, double pct, int frames) {
    if (heroes[h].buffF[b] <= 0 || pct >= heroes[h].buffPct[b] || frames > heroes[h].buffF[b]) {
        heroes[h].buffPct[b] = pct; heroes[h].buffF[b] = frames;
    }
}

static int HeroUsePotion(int h, int slot) {
    Hero *H = &heroes[h];
    Item *p = &H->equip[EQ_POT1 + slot];
    if (H->hp <= 0 || ICAT(p) != CAT_POTION) return 0;
    int cost = PotionUseCost(ITIER(p));
    if (PotionCharge(p) + 1e-6 < cost) return 0;
    double e = PotionEffectPct(IKIND(p), ITIER(p));
    switch (IKIND(p)) {
    case POT_HEALTH:
        if (H->hp >= H->hpMax) return 0;
        H->hp += H->hpMax * e / 100.0 * (1.0 + H->healPower / 100.0); if (H->hp > H->hpMax) H->hp = H->hpMax;
        AddFloat(H->inst, H->x, H->y - 40, H->hpMax * e / 100.0, 0x40D060, 1);
        break;
    case POT_MANA:
        if (H->mana >= H->manaMax) return 0;
        H->mana += H->manaMax * e / 100.0; if (H->mana > H->manaMax) H->mana = H->manaMax;
        break;
    case POT_SPEED:    if (HeroBuffActive(h, BUFF_SPEED))    return 0; HeroSetBuff(h, BUFF_SPEED, e, PotionDurationFrames(ITIER(p))); break;
    case POT_ARMOR:    if (HeroBuffActive(h, BUFF_ARMOR))    return 0; HeroSetBuff(h, BUFF_ARMOR, e, PotionDurationFrames(ITIER(p))); break;
    case POT_ATKSPEED: if (HeroBuffActive(h, BUFF_ATKSPEED)) return 0; HeroSetBuff(h, BUFF_ATKSPEED, e, PotionDurationFrames(ITIER(p))); break;
    }
    PotionSetCharge(p, PotionCharge(p) - cost);
    AddFx(H->inst, IKIND(p) == POT_HEALTH ? FX_HEAL : FX_AURA, H->x, H->y, 0, 0, 50, 28, IKIND(p) == POT_MANA ? 0x4080FF : IKIND(p) == POT_HEALTH ? 0x40E060 : IKIND(p) == POT_SPEED ? 0x60E060 : IKIND(p) == POT_ARMOR ? 0x80C0FF : 0xFFE040);
    return 1;
}

/* ================================================================== */
/* Karten-Instanzen                                                   */
/* ================================================================== */

static int StageUnlocked(int s) {
    if (s < 0 || s >= StageCount) return 0;
    return Stages[s].req < 0 || player.cleared[Stages[s].req];
}

static void KillInstanceObjects(int in) {
    for (int i = 0; i < MAX_PROJECTILES; i++) if (projectiles[i].valid && projectiles[i].inst == in) projectiles[i].valid = 0;
    for (int i = 0; i < MAX_FX; i++) if (fxs[i].used && fxs[i].inst == in) fxs[i].used = 0;
    for (int i = 0; i < MAX_FLOATTEXT; i++) if (floatTexts[i].life > 0 && floatTexts[i].inst == in) floatTexts[i].life = 0;
}

static void LeaveInstance(int h) {
    Hero *H = &heroes[h];
    if (H->inst >= 0) {
        Instance *I = &instances[H->inst];
        int n = 0;
        for (int k = 0; k < I->nHeroes; k++) if (I->heroId[k] != h) I->heroId[n++] = I->heroId[k];
        I->nHeroes = n;
        if (n == 0) { KillInstanceObjects(H->inst); I->used = 0; }
        else heroes[I->heroId[0]].partner = -1;
    }
    H->inst = -1; H->stage = -1; H->partner = -1; H->walking = 0; H->focus = -1;
}

static int PickMonsterType(int level, int role) {
    if (role != ROLE_NORMAL) return MONSTER_BRUTE;
    int r = Rnd(100);
    if (level < 6)  return r < 70 ? MONSTER_HUMAN : MONSTER_SLIME;
    if (level < 18) return r < 45 ? MONSTER_HUMAN : (r < 70 ? MONSTER_SLIME : MONSTER_BAT);
    if (level < 35) return r < 30 ? MONSTER_HUMAN : (r < 50 ? MONSTER_SLIME : (r < 75 ? MONSTER_BAT : MONSTER_SPITTER));
    return r < 20 ? MONSTER_HUMAN : (r < 35 ? MONSTER_SLIME : (r < 55 ? MONSTER_BAT : (r < 80 ? MONSTER_SPITTER : MONSTER_BRUTE)));
}

static void InitMonster(Monster *m, const StageDef *S, int type, int role, double x, double y) {
    int tier = TIER_NORMAL;
    if (role == ROLE_BOSS) tier = (int)cfg.boss_tier;
    else if (role == ROLE_MINIBOSS) tier = (int)cfg.miniboss_tier;
    else {
        double r = Rnd01() * 100.0, acc = 0;               /* von der höchsten Stufe abwärts */
        for (int t = TIER_COUNT - 1; t > TIER_NORMAL; t--) { acc += Tiers[t].monSpawnPct; if (r < acc) { tier = t; break; } }
    }
    const MonsterInfo *mi = &MonsterInfos[type];
    memset(m, 0, sizeof *m);
    m->exist = m->alive = 1; m->type = type; m->tier = tier; m->role = role; m->level = S->level;
    m->x = x; m->y = y;
    m->hpMax = m->hp = MonsterBaseHP(S->level) * S->hpMul * mi->hp * Tiers[tier].monHp;
    m->atk = MonsterBaseAttack(S->level) * S->atkMul * mi->atk * Tiers[tier].monAtk;
    m->speed = mi->speed * (role == ROLE_BOSS ? cfg.boss_speed_mul : 1.0);
    m->radius = mi->radius * Tiers[tier].monSize * (role == ROLE_BOSS ? cfg.boss_size : (role == ROLE_MINIBOSS ? cfg.miniboss_size : 1.0));
    m->aggro = (int)((role == ROLE_NORMAL) ? cfg.monster_aggro : cfg.boss_aggro);
    m->lastHero = -1;
    m->attackCd = 20 + Rnd(30); m->shootCd = 60 + Rnd(60); m->specialCd = 240 + Rnd(120);
}

/* Monster in Heldennähe bestimmen: nur diese bewegen sich, kämpfen und werden gezeichnet/getroffen */
static void BuildActive(int in) {
    Instance *I = &instances[in];
    double r = cfg.monster_active_range, r2 = r * r;
    int n = 0;
    for (int i = 0; i < I->nMon; i++) {
        Monster *m = &I->mon[i];
        if (!m->alive) continue;
        for (int k = 0; k < I->nHeroes; k++) {
            const Hero *H = &heroes[I->heroId[k]];
            double dx = m->x - H->x, dy = m->y - H->y;
            if (dx * dx + dy * dy <= r2) { I->act[n++] = i; break; }
        }
    }
    I->nAct = n;
}

static void SpawnInstanceMonsters(int in) {
    Instance *I = &instances[in];
    const StageDef *S = &Stages[I->stage];
    const Template *T = &Templates[S->tmpl];
    double ox = StageOX(S), oy = StageOY(S);
    memset(I->mon, 0, sizeof(Monster) * (size_t)(I->nMon > 0 ? I->nMon : 0));
    int n = 0;
    for (int i = 0; i < T->nSpawn && n < MAX_MONSTERS; i++) {
        double x = ox + T->spawn[i].x, y = oy + T->spawn[i].y;
        int role = T->spawn[i].role;
        /* Spawnpunkte liegen auf dem Weg (Prüfung ohne Kartenstücke) */
        if (MapgenPathValue(x, y) > -30) continue;
        InitMonster(&I->mon[n++], S, PickMonsterType(S->level, role), role, x, y);
        /* zusätzliche Monster je Map-Level (nur normale Gegner), leicht versetzt */
        if (role == ROLE_NORMAL) {
            double extra = cfg.monster_count_per_level * S->level;
            int cnt = (int)extra + (Rnd01() < extra - (int)extra ? 1 : 0);
            for (int k = 0; k < cnt && n < MAX_MONSTERS; k++) {
                double ex = x + Rnd(121) - 60, ey = y + Rnd(121) - 60;
                if (MapgenPathValue(ex, ey) > -40) { ex = x; ey = y; }
                InitMonster(&I->mon[n++], S, PickMonsterType(S->level, role), role, ex, ey);
            }
        }
    }
    I->nMon = n;
    BuildActive(in);
}

static void NavReset(int h, const Template *T);
static void PlaceHeroAtStart(int h, int slot, const StageDef *S, const Template *T) {
    Hero *H = &heroes[h];
    double sx = StageOX(S) + T->startX, sy = StageOY(S) + T->startY;
    EnsureMapAround(sx, sy, 200);
    H->x = sx + slot * 90; H->y = sy + (slot ? 60 : 0);
    if (getMapCollisionBoxCenter(H->x, H->y, HERO_RADIUS)) { H->x = sx; H->y = sy; }
    H->xTarget = H->x; H->yTarget = H->y;
    H->angle = T->angle;
    H->hp = H->hpMax; H->mana = H->manaMax;
    H->walking = H->attacking = H->skilling = 0; H->walkCycle = 0; H->attackCycle = 0;
    NavReset(h, T); H->retreat = 0; H->focus = -1; H->manualTimer = 0;
    for (int i = 0; i < 4; i++) { H->skillCd[i] = 0; H->buffF[i] = 0; }
    HeroFillPotions(h, -1);
}

static void RestartInstance(int in) {
    Instance *I = &instances[in];
    KillInstanceObjects(in);
    SpawnInstanceMonsters(in);
    const StageDef *S = &Stages[I->stage];
    const Template *T = &Templates[S->tmpl];
    for (int k = 0; k < I->nHeroes; k++) PlaceHeroAtStart(I->heroId[k], k, S, T);
    BuildActive(in);
    I->state = RUN_PLAYING; I->timer = 0; I->nextStage = -1;
}

/* Startet Karte "stage" für Held ha (und optional hb, falls die Karte Gruppen erlaubt). */
static int StartStage(int ha, int stage, int hb) {
    if (!StageUnlocked(stage) || !heroes[ha].isHero) return 0;
    if (hb >= 0 && (hb == ha || !heroes[hb].isHero || Stages[stage].partyMax < 2)) hb = -1;
    LeaveInstance(ha);
    if (hb >= 0) LeaveInstance(hb);
    int in = -1;
    for (int i = 0; i < MAX_HEROES; i++) if (!instances[i].used) { in = i; break; }
    if (in < 0) return 0;
    Instance *I = &instances[in];
    memset(I, 0, sizeof *I);
    I->used = 1; I->stage = stage; I->nextStage = -1;
    I->heroId[I->nHeroes++] = ha;
    if (hb >= 0) I->heroId[I->nHeroes++] = hb;
    for (int k = 0; k < I->nHeroes; k++) {
        Hero *H = &heroes[I->heroId[k]];
        H->inst = in; H->stage = stage;
        H->partner = (I->nHeroes == 2) ? I->heroId[1 - k] : -1;
    }
    RestartInstance(in);
    return 1;
}

static int InstanceAliveHeroes(int in) {
    int n = 0;
    for (int k = 0; k < instances[in].nHeroes; k++) if (heroes[instances[in].heroId[k]].hp > 0) n++;
    return n;
}

/* ================================================================== */
/* Schaden                                                            */
/* ================================================================== */

static void StageCleared(int in) {
    Instance *I = &instances[in];
    int first = !player.cleared[I->stage];
    player.cleared[I->stage] = 1;
    I->state = RUN_CLEARED; I->timer = 240;
    const StageDef *S = &Stages[I->stage];
    double bonus = GoldPerKill(S->level) * (first ? cfg.stage_bonus_first : cfg.stage_bonus_repeat);
    player.gold += bonus * ScrollGoldMul();
    for (int k = 0; k < I->nHeroes; k++) HeroGainXp(I->heroId[k], XpForKill(S->level) * (first ? 40 : 10) * S->xpMul);
    PlayerGainXp(XpForKill(S->level) * (first ? 40 : 10));
    /* automatisch zur nächsten Geschichts-Karte, wenn das erlaubt ist */
    int next = I->stage + 1;
    if (next < StageCount && Stages[next].kind == STAGE_STORY && StageUnlocked(next) && Stages[next].partyMax >= I->nHeroes) {
        int all = 1;
        for (int k = 0; k < I->nHeroes; k++) if (!heroes[I->heroId[k]].autoNext) all = 0;
        if (all) I->nextStage = next;
    }
}


static void MonsterDies(int in, int mi) {
    Instance *I = &instances[in];
    Monster *m = &I->mon[mi];
    if (!m->alive) return;
    m->alive = 0; m->hp = 0;
    const StageDef *S = &Stages[I->stage];
    double xp = XpForKill(m->level) * Tiers[m->tier].monXp * S->xpMul * ScrollXpMul();
    for (int k = 0; k < I->nHeroes; k++) {
        int h = I->heroId[k];
        if (heroes[h].hp <= 0) continue;
        HeroGainXp(h, xp);
        heroes[h].kills++;
        HeroFillPotions(h, 0);
    }
    PlayerGainXp(xp * cfg.player_xp_share);
    player.totalKills++;
    player.gold += GoldPerKill(m->level) * Tiers[m->tier].monGold * ScrollGoldMul();
    /* Kisten: der Held, der den Kill gemacht hat (sonst der erste lebende) */
    int owner = m->lastHero >= 0 ? m->lastHero : I->heroId[0];
    if (owner < 0 || heroes[owner].hp <= 0) owner = I->heroId[0];
    for (int r = 0; r < Tiers[m->tier].monChestRolls; r++)
        for (int t = 0; t < TIER_COUNT; t++)
            if (Rnd01() < ChestChance(t)) AddChest(owner, t, S->level);
    AddFx(in, FX_FLASH, m->x, m->y, 0, 0, m->radius * 1.6, 12, 0xFFFFFF);
    if (m->role == ROLE_BOSS && I->state == RUN_PLAYING) StageCleared(in);
}

static void DamageMonster(int in, int mi, double dmg, int owner, int crit) {
    Monster *m = &instances[in].mon[mi];
    if (!m->alive || dmg <= 0) return;
    m->hp -= dmg; m->hitFlash = 6;
    if (owner >= 0) m->lastHero = owner;
    AddFloat(in, m->x + Rnd(30) - 15, m->y - m->radius, dmg, crit ? 0xFFD020 : 0xFFFFFF, crit ? 2 : 0);
    if (m->hp <= 0) MonsterDies(in, mi);
}

static void HeroTakeDamage(int h, double raw, int level) {
    Hero *H = &heroes[h];
    if (H->hp <= 0 || raw <= 0) return;
    double def = H->def * (1.0 + HeroBuffPct(h, BUFF_ARMOR) / 100.0);
    double k = MonsterArmorK(level);
    double dmg = raw * k / (k + def) * (1.0 - H->block / 100.0);
    if (dmg < 1) dmg = 1;
    H->hp -= dmg;
    AddFloat(H->inst, H->x + Rnd(20) - 10, H->y - 50, dmg, 0xFF5050, 3);
    if (H->hp <= 0) { H->hp = 0; H->walking = 0; H->attacking = 0; H->skilling = 0; }
}

/* Schadenswurf des Helden: Zufall +-10 %, Buffs, Krit */
static double HeroRollDamage(int h, double mul, int *crit) {
    Hero *H = &heroes[h];
    double d = H->atk * mul * (1.0 + HeroBuffPct(h, BUFF_ATTACK) / 100.0) * (0.9 + 0.2 * Rnd01());
    *crit = (Rnd(1000) < (int)(H->crit * 10.0));
    if (*crit) d *= H->critMul;
    return d;
}

/* ================================================================== */
/* Projektile                                                         */
/* ================================================================== */

static void SpawnProjectile(int in, int faction, int owner, double x, double y, double angle, int visual,
                            double speed, double damage, int pierce, double radius, int life, int crit, double poison) {
    for (int i = 0; i < MAX_PROJECTILES; i++) {
        if (projectiles[i].valid == 0) {
            Projectile *p = &projectiles[i];
            memset(p, 0, sizeof *p);
            p->valid = 1; p->inst = in; p->faction = faction; p->owner = owner; p->visual = visual;
            p->x = x; p->y = y; p->angle = angle; p->speed = speed; p->damage = damage;
            p->pierce = pierce; p->radius = radius; p->life = life; p->crit = crit; p->poison = poison;
            return;
        }
    }
}

static void ProjectileUpdate(int pi) {
    Projectile *p = &projectiles[pi];
    if (!p->valid) return;
    Instance *I = &instances[p->inst];
    if (!I->used || --p->life <= 0) { p->valid = 0; return; }
    double dx, dy; Dir(p->angle, &dx, &dy);
    p->x += dx * p->speed; p->y += dy * p->speed;
    if (getMapCollision((int)p->x, (int)p->y)) { p->valid = 0; return; }
    if (p->faction == 0) {
        for (int _a = 0, m = 0; _a < I->nAct && p->valid && (m = I->act[_a], 1); _a++) {
            Monster *mo = &I->mon[m];
            if (!mo->alive) continue;
            if (Dist(p->x, p->y, mo->x, mo->y) > mo->radius + p->radius) continue;
            int seen = 0;
            for (int k = 0; k < p->nhit; k++) if (p->hit[k] == m) seen = 1;
            if (seen) continue;
            DamageMonster(p->inst, m, p->damage, p->owner, p->crit);
            if (p->poison > 0 && mo->alive) { mo->poisonDps = p->poison; mo->poisonFrames = 180; }
            if (p->nhit < 8) p->hit[p->nhit++] = m;
            if (p->pierce-- <= 0) p->valid = 0;
        }
    } else {
        for (int k = 0; k < I->nHeroes && p->valid; k++) {
            int h = I->heroId[k];
            if (heroes[h].hp > 0 && Dist(p->x, p->y, heroes[h].x, heroes[h].y) < HERO_RADIUS + p->radius) {
                HeroTakeDamage(h, p->damage, Stages[I->stage].level);
                p->valid = 0;
            }
        }
    }
}

/* ================================================================== */
/* Monster-KI                                                         */
/* ================================================================== */

static int MonsterNearestHero(int in, const Monster *m, double *outDist) {
    Instance *I = &instances[in];
    int best = -1; double bd = BIGFLOAT;
    for (int k = 0; k < I->nHeroes; k++) {
        int h = I->heroId[k];
        if (heroes[h].hp <= 0) continue;
        double d = Dist(m->x, m->y, heroes[h].x, heroes[h].y);
        if (d < bd) { bd = d; best = h; }
    }
    if (outDist) *outDist = bd;
    return best;
}

static void MonsterMove(Monster *m, double angle, double speed) {
    double dx, dy; Dir(angle, &dx, &dy);
    double nx = m->x + dx * speed, ny = m->y + dy * speed;
    if (!getMapCollisionBoxCenter(nx, ny, 12)) { m->x = nx; m->y = ny; }
    else if (!getMapCollisionBoxCenter(m->x, ny, 12)) m->y = ny;
    else if (!getMapCollisionBoxCenter(nx, m->y, 12)) m->x = nx;
}

static void MonsterUpdate(int in, int mi) {
    Instance *I = &instances[in];
    Monster *m = &I->mon[mi];
    const StageDef *S = &Stages[I->stage];
    if (!m->alive) return;
    if (m->attackCd > 0) m->attackCd--;
    if (m->shootCd > 0) m->shootCd--;
    if (m->specialCd > 0) m->specialCd--;
    if (m->hitFlash > 0) m->hitFlash--;
    if (m->poisonFrames > 0) {
        m->poisonFrames--;
        m->hp -= m->poisonDps / 60.0;
        if (m->hp <= 0) { MonsterDies(in, mi); return; }
    }
    double d;
    int h = MonsterNearestHero(in, m, &d);
    if (h < 0) return;
    if (d > m->aggro) {                           /* ruhig umherstehen */
        if (--m->wanderT <= 0) { m->wanderT = 60 + Rnd(120); m->wanderA = Rnd(360); }
        if (m->wanderT > 40) MonsterMove(m, m->wanderA, m->speed * 0.3);
        return;
    }
    m->angle = LookAt(m->x, m->y, heroes[h].x, heroes[h].y);
    double contact = m->radius + HERO_RADIUS + 6;

    switch (m->type) {
    case MONSTER_SPITTER:
        if (d > 460) MonsterMove(m, m->angle, m->speed);
        else if (d < 300) MonsterMove(m, m->angle + 180, m->speed * 0.8);
        if (d < 700 && m->shootCd <= 0) {
            SpawnProjectile(in, 1, -1, m->x, m->y, m->angle, PROJ_ENEMY, 9, m->atk, 0, 14, 110, 0, 0);
            m->shootCd = 100;
        }
        break;
    case MONSTER_BAT: {
        double a = m->angle + sin(engineStep * 0.09 + mi) * 55;
        if (d > contact * 0.9) MonsterMove(m, a, m->speed);
        if (d < contact && m->attackCd <= 0) { HeroTakeDamage(h, m->atk, S->level); m->attackCd = 28; }
        break; }
    default:
        if (d > contact * 0.9) MonsterMove(m, m->angle, m->speed);
        if (d < contact && m->attackCd <= 0) {
            HeroTakeDamage(h, m->atk, S->level);
            m->attackCd = (m->type == MONSTER_BRUTE) ? 70 : 40;
        }
        break;
    }
    /* Boss-Muster: Projektilring */
    if (m->role != ROLE_NORMAL && m->specialCd <= 0 && d < 900) {
        int n = (m->role == ROLE_BOSS) ? 16 : 10;
        double off = Rnd(360);
        for (int i = 0; i < n; i++)
            SpawnProjectile(in, 1, -1, m->x, m->y, off + i * 360.0 / n, PROJ_ENEMY, 6, m->atk * 0.5, 0, 16, 150, 0, 0);
        AddFx(in, FX_RING, m->x, m->y, 0, 0, m->radius * 2.2, 20, 0xFF3030);
        m->specialCd = (m->role == ROLE_BOSS) ? 300 : 420;
    }
}

/* Gegner schieben sich auseinander (kein Stapeln) */
static void SeparateMonsters(int in) {
    Instance *I = &instances[in];
    for (int _a = 0, i = 0; _a < I->nAct && (i = I->act[_a], 1); _a++) {
        Monster *a = &I->mon[i];
        if (!a->alive) continue;
        for (int _b = _a + 1, j = 0; _b < I->nAct && (j = I->act[_b], 1); _b++) {
            Monster *b = &I->mon[j];
            if (!b->alive) continue;
            double dx = b->x - a->x, dy = b->y - a->y;
            double d2 = dx * dx + dy * dy, r = (a->radius + b->radius) * 0.7;
            if (d2 >= r * r) continue;
            double d = sqrt(d2);
            if (d < 0.01) { dx = 1; dy = 0; d = 1; }
            double push = (r - d) * 0.25 > 2.5 ? 2.5 : (r - d) * 0.25;
            double ux = dx / d * push, uy = dy / d * push;
            if (!getMapCollisionBoxCenter(a->x - ux, a->y - uy, 10)) { a->x -= ux; a->y -= uy; }
            if (!getMapCollisionBoxCenter(b->x + ux, b->y + uy, 10)) { b->x += ux; b->y += uy; }
        }
    }
}

/* ================================================================== */
/* Helden-Kampf                                                       */
/* ================================================================== */

static int HeroAttackTotal(int h) {
    double s = heroes[h].atkSpeed * (1.0 + HeroBuffPct(h, BUFF_ATKSPEED) / 100.0);
    int t = (int)(ClassAttackInterval(heroes[h].class) / s);
    return t < 4 ? 4 : t;
}
static double HeroMoveSpeed(int h) { return heroes[h].moveSpeed * (1.0 + HeroBuffPct(h, BUFF_SPEED) / 100.0); }

/* freie Sichtlinie (keine Wand dazwischen)? */
static int HasLineOfSight(double x1, double y1, double x2, double y2) {
    double d = Dist(x1, y1, x2, y2);
    int n = (int)(d / 24.0);
    for (int i = 1; i < n; i++) {
        double t = (double)i / n;
        if (getMapCollision((int)(x1 + (x2 - x1) * t), (int)(y1 + (y2 - y1) * t))) return 0;
    }
    return 1;
}

/* freier Schuss: Sichtlinie auch für die Breite des Geschosses (Mittellinie + zwei seitliche Linien) */
static int HasClearShot(double x1, double y1, double x2, double y2, double halfW) {
    double d = Dist(x1, y1, x2, y2);
    if (d < 1) return 1;
    double nx = -(y2 - y1) / d * halfW, ny = (x2 - x1) / d * halfW;
    int n = (int)(d / 12.0);
    for (int i = 1; i < n; i++) {
        double t = (double)i / n, px = x1 + (x2 - x1) * t, py = y1 + (y2 - y1) * t;
        if (getMapCollision((int)px, (int)py) || getMapCollision((int)(px + nx), (int)(py + ny)) || getMapCollision((int)(px - nx), (int)(py - ny))) return 0;
    }
    return 1;
}

static int HeroNearestMonster(int h, double maxDist, double *outDist) {
    Hero *H = &heroes[h];
    if (H->inst < 0) return -1;
    Instance *I = &instances[H->inst];
    int best = -1; double bd = maxDist;
    for (int _a = 0, i = 0; _a < I->nAct && (i = I->act[_a], 1); _a++) {
        if (!I->mon[i].alive) continue;
        double d = Dist(H->x, H->y, I->mon[i].x, I->mon[i].y);
        if (d < bd) { bd = d; best = i; }
    }
    if (outDist) *outDist = bd;
    return best;
}

static int CountMonstersNear(int h, double radius) {
    Hero *H = &heroes[h]; Instance *I = &instances[H->inst]; int n = 0;
    for (int _a = 0, i = 0; _a < I->nAct && (i = I->act[_a], 1); _a++)
        if (I->mon[i].alive && Dist(H->x, H->y, I->mon[i].x, I->mon[i].y) - I->mon[i].radius < radius) n++;
    return n;
}

/* Nahkampf: trifft Monster in Reichweite und Winkel (arc >= 360: Vollkreis).
 * maxTargets == 1: nur das nächste Ziel, sonst alle. */
static int MeleeHit(int h, double cx, double cy, double angle, double range, double arc, int maxTargets, double mul) {
    Hero *H = &heroes[h]; Instance *I = &instances[H->inst];
    int hits = 0, best = -1; double bd = BIGFLOAT;
    for (int _a = 0, i = 0; _a < I->nAct && (i = I->act[_a], 1); _a++) {
        Monster *m = &I->mon[i];
        if (!m->alive) continue;
        double d = Dist(cx, cy, m->x, m->y) - m->radius;
        if (d > range) continue;
        /* Winkeltoleranz wächst für nahe/große Gegner */
        double tol = arc / 2.0 + (d < m->radius ? 90.0 : 0.0);
        if (arc < 360.0 && fabs(AngleDiff(LookAt(cx, cy, m->x, m->y), angle)) > tol) continue;
        if (maxTargets == 1) { if (d < bd) { bd = d; best = i; } continue; }
        int crit; double dmg = HeroRollDamage(h, mul, &crit);
        DamageMonster(H->inst, i, dmg, h, crit);
        hits++;
    }
    if (maxTargets == 1 && best >= 0) {
        int crit; double dmg = HeroRollDamage(h, mul, &crit);
        DamageMonster(H->inst, best, dmg, h, crit);
        hits = 1;
    }
    return hits;
}

/* Fläche: alle Monster innerhalb von radius (und optional Winkel) */
static int AreaHit(int h, double cx, double cy, double facing, double radius, double arc, double mul, double poisonDps, int poisonFrames) {
    Hero *H = &heroes[h]; Instance *I = &instances[H->inst];
    int hits = 0;
    for (int _a = 0, i = 0; _a < I->nAct && (i = I->act[_a], 1); _a++) {
        Monster *m = &I->mon[i];
        if (!m->alive) continue;
        double d = Dist(cx, cy, m->x, m->y) - m->radius * 0.6;
        if (d > radius) continue;
        if (arc < 360.0 && fabs(AngleDiff(LookAt(cx, cy, m->x, m->y), facing)) > arc / 2.0) continue;
        int crit; double dmg = HeroRollDamage(h, mul, &crit);
        if (poisonFrames > 0) { m->poisonDps = poisonDps; m->poisonFrames = poisonFrames; }
        DamageMonster(H->inst, i, dmg, h, crit);
        hits++;
    }
    return hits;
}

static void HeroHealSelfAndPartner(int h, double pctOfMax) {
    Hero *H = &heroes[h];
    int ids[2] = { h, H->partner };
    for (int k = 0; k < 2; k++) {
        if (ids[k] < 0 || heroes[ids[k]].hp <= 0) continue;
        Hero *T = &heroes[ids[k]];
        double heal = T->hpMax * pctOfMax / 100.0 * (1.0 + H->healPower / 100.0);
        T->hp += heal; if (T->hp > T->hpMax) T->hp = T->hpMax;
        AddFloat(T->inst, T->x, T->y - 40, heal, 0x40D060, 1);
        AddFx(T->inst, FX_HEAL, T->x, T->y, 0, 0, 60, 34, 0x40E070);
    }
}

static void StartHeroAttackAnim(int h) {
    heroes[h].attackTotal = HeroAttackTotal(h);
    heroes[h].attacking = 1; heroes[h].attackCycle = 0;
}

/* Basisangriff in Richtung angle (Ziel monster mi oder -1) */
static void HeroBasicAttack(int h, double angle, int mi) {
    Hero *H = &heroes[h];
    if (H->hp <= 0 || H->attacking || H->skilling || H->inst < 0) return;
    Instance *I = &instances[H->inst];
    H->angle = angle;
    double range = ClassAttackRange(H->class);
    int crit; double dmg;
    switch (H->class) {
    case CLASS_Knight:   MeleeHit(h, H->x, H->y, angle, range, 110, 99, 1.0); AddFx(H->inst, FX_CONE, H->x, H->y, angle, 110, range, 8, 0xFFFFFF); break;
    case CLASS_Warrior:  AreaHit(h, H->x, H->y, angle, range + 10, 360, 1.0, 0, 0); AddFx(H->inst, FX_RING, H->x, H->y, 0, 0, range + 10, 8, 0xFFD0A0); break;
    case CLASS_Assassin: MeleeHit(h, H->x, H->y, angle, range, 140, 1, 1.0); AddFx(H->inst, FX_CONE, H->x, H->y, angle, 60, range, 5, 0xC0C0FF); break;
    case CLASS_Archer:
        dmg = HeroRollDamage(h, 1.0, &crit);
        SpawnProjectile(H->inst, 0, h, H->x, H->y, angle, PROJ_ARROW, 20, dmg, 0, 14, 80, crit, 0); break;
    case CLASS_Mage:
        if (H->mana >= 1) { H->mana -= 1; dmg = HeroRollDamage(h, 1.0, &crit); }
        else dmg = HeroRollDamage(h, 0.4, &crit);
        SpawnProjectile(H->inst, 0, h, H->x, H->y, angle, PROJ_ARCANE, 11, dmg, 0, 22, 90, crit, 0); break;
    case CLASS_Priest:
        dmg = HeroRollDamage(h, 1.0, &crit);
        SpawnProjectile(H->inst, 0, h, H->x, H->y, angle, PROJ_HOLY, 13, dmg, 0, 20, 90, crit, 0);
        HeroHealSelfAndPartner(h, 0.8); break;
    case CLASS_Shaman: {
        int first = mi;
        if (first < 0 || !I->mon[first].alive) first = HeroNearestMonster(h, range, NULL);
        if (first < 0) break;
        int prev = -1; int hit[3] = { -1, -1, -1 };
        double px = H->x, py = H->y;
        for (int n = 0; n < 3; n++) {
            int t = (n == 0) ? first : -1;
            if (n > 0) {
                double bd = 230;
                for (int _a = 0, i = 0; _a < I->nAct && (i = I->act[_a], 1); _a++) {
                    if (!I->mon[i].alive || i == hit[0] || i == hit[1]) continue;
                    double d = Dist(px, py, I->mon[i].x, I->mon[i].y);
                    if (d < bd) { bd = d; t = i; }
                }
            }
            if (t < 0) break;
            hit[n] = t; prev = t;
            dmg = HeroRollDamage(h, n == 0 ? 1.0 : 0.6, &crit);
            AddFx(H->inst, FX_BOLT, px, py, I->mon[t].x, I->mon[t].y, 0, 8, 0xB0FF60);
            px = I->mon[t].x; py = I->mon[t].y;
            DamageMonster(H->inst, t, dmg, h, crit);
        }
        (void)prev;
        break; }
    }
    StartHeroAttackAnim(h);
}

/* ---- Skills ---- */

static int SkillManaCost(int h, const SkillDef *sk) {
    double c = heroes[h].manaMax * sk->manaPct / 100.0;
    return (int)(c < 1 ? 1 : c);
}

static void ChannelFire(int h, const SkillDef *sk) {
    Hero *H = &heroes[h];
    int crit; double dmg = HeroRollDamage(h, sk->mult, &crit);
    SpawnProjectile(H->inst, 0, h, H->x, H->y, H->angle + (Rnd01() - 0.5) * sk->angle, sk->visual, sk->speed, dmg, 0, 18, 80, crit, 0);
}

static int HeroUseSkill(int h, int slot) {
    Hero *H = &heroes[h];
    if (slot < 0 || slot > 3 || H->hp <= 0 || H->inst < 0 || H->skilling) return 0;
    int id = H->skillSlots[slot];
    if (!SkillUnlocked(h, id) || H->skillCd[slot] > 0) return 0;
    const SkillDef *sk = &SkillDefs[id];
    int cost = SkillManaCost(h, sk);
    if (H->mana < cost) return 0;
    Instance *I = &instances[H->inst];
    H->mana -= cost;
    H->skillCd[slot] = (int)(sk->cd / (1.0 + (H->atkSpeed - 1.0) * 0.5));
    int crit; double dmg;
    switch (sk->type) {
    case SKT_FAN: case SKT_CIRCLE: {
        int n = sk->n;
        for (int i = 0; i < n; i++) {
            double a;
            if (sk->type == SKT_CIRCLE) a = H->angle + i * 360.0 / n;
            else a = n == 1 ? H->angle : H->angle - sk->angle / 2 + sk->angle * i / (n - 1);
            dmg = HeroRollDamage(h, sk->mult, &crit);
            int pierce = (sk->visual == PROJ_DAGGER && n == 1) ? 5 : 0;
            double poison = sk->pct > 0 ? H->atk * sk->pct / 100.0 : 0;
            SpawnProjectile(H->inst, 0, h, H->x, H->y, a, sk->visual, sk->speed, dmg, pierce, 18, 90, crit, poison);
        }
        break; }
    case SKT_NOVA:
        AreaHit(h, H->x, H->y, H->angle, sk->radius, sk->angle, sk->mult, 0, 0);
        AddFx(H->inst, FX_CIRCLE, H->x, H->y, 0, 0, sk->radius, 26, sk->cls == CLASS_Priest ? 0xFFE890 : sk->cls == CLASS_Knight ? 0xC0D0FF : 0xFFC080);
        break;
    case SKT_CONE:
        AreaHit(h, H->x, H->y, H->angle, sk->radius, sk->angle, sk->mult, 0, 0);
        AddFx(H->inst, FX_CONE, H->x, H->y, H->angle, sk->angle, sk->radius, 12, 0xFFE0A0);
        break;
    case SKT_POISON:
        AreaHit(h, H->x, H->y, H->angle, sk->radius, 360, sk->mult * 0.3, H->atk * sk->mult, sk->dur);
        AddFx(H->inst, FX_CLOUD, H->x, H->y, 0, 0, sk->radius, 36, 0x60D040);
        break;
    case SKT_DASH: {
        double dx, dy; Dir(H->angle, &dx, &dy);
        double sx = H->x, sy = H->y, travelled = 0;
        while (travelled < sk->radius) {
            double nx = H->x + dx * 20, ny = H->y + dy * 20;
            if (getMapCollisionBoxCenter(nx, ny, HERO_RADIUS)) break;
            H->x = nx; H->y = ny; travelled += 20;
            for (int _a = 0, i = 0; _a < I->nAct && (i = I->act[_a], 1); _a++) {
                Monster *m = &I->mon[i];
                if (!m->alive || m->hp <= 0) continue;
                if (Dist(H->x, H->y, m->x, m->y) < m->radius + 50 && m->hitFlash != 5) {
                    dmg = HeroRollDamage(h, sk->mult, &crit);
                    DamageMonster(H->inst, i, dmg, h, crit);
                    if (m->alive) m->hitFlash = 5;
                }
            }
        }
        AddFx(H->inst, FX_STREAK, sx, sy, H->x, H->y, 0, 14, 0xC0A0FF);
        H->xTarget = H->x; H->yTarget = H->y;
        break; }
    case SKT_CHAIN: {
        int hit[8]; int nh = 0;
        double px = H->x, py = H->y;
        for (int n = 0; n < sk->n && n < 8; n++) {
            int t = -1; double bd = sk->radius;
            for (int _a = 0, i = 0; _a < I->nAct && (i = I->act[_a], 1); _a++) {
                if (!I->mon[i].alive) continue;
                int used = 0; for (int k = 0; k < nh; k++) if (hit[k] == i) used = 1;
                if (used) continue;
                double d = Dist(px, py, I->mon[i].x, I->mon[i].y);
                if (d < bd) { bd = d; t = i; }
            }
            if (t < 0) break;
            hit[nh++] = t;
            AddFx(H->inst, FX_BOLT, px, py, I->mon[t].x, I->mon[t].y, 0, 10, 0x80C0FF);
            px = I->mon[t].x; py = I->mon[t].y;
            dmg = HeroRollDamage(h, sk->mult, &crit);
            DamageMonster(H->inst, t, dmg, h, crit);
        }
        if (nh == 0) { H->mana += cost; H->skillCd[slot] = 0; return 0; }   /* kein Ziel: nichts verbraucht */
        break; }
    case SKT_HEAL:
        HeroHealSelfAndPartner(h, sk->pct);
        break;
    case SKT_BUFF:
        HeroSetBuff(h, sk->buff, sk->pct, sk->dur);
        { static const unsigned bc[4] = { 0x60E060, 0x80C0FF, 0xFF6040, 0xFFE040 }; AddFx(H->inst, FX_AURA, H->x, H->y, 0, 0, 70, 30, bc[sk->buff & 3]); }
        break;
    case SKT_RAIN:
        for (int n = 0; n < sk->n; n++) {
            double tx, ty;
            int t = -1, tries = 0;
            while (tries++ < 12) { int c = I->nAct > 0 ? I->act[Rnd(I->nAct)] : 0; if (I->nAct > 0 && I->mon[c].alive && Dist(H->x, H->y, I->mon[c].x, I->mon[c].y) < sk->radius) { t = c; break; } }
            if (t >= 0) { tx = I->mon[t].x; ty = I->mon[t].y; }
            else { double dx, dy; Dir(Rnd(360), &dx, &dy); double r = Rnd01() * sk->radius; tx = H->x + dx * r; ty = H->y + dy * r; }
            AddFx(H->inst, FX_STRIKE, tx, ty, 0, 0, 80, 22 + (n % 8), sk->cls == CLASS_Priest ? 0xFFF0A0 : sk->cls == CLASS_Shaman ? 0x90C0FF : sk->cls == CLASS_Archer ? 0xE0E0C0 : 0xFFB040);
            for (int _a = 0, i = 0; _a < I->nAct && (i = I->act[_a], 1); _a++) {
                Monster *m = &I->mon[i];
                if (!m->alive || Dist(tx, ty, m->x, m->y) > 90 + m->radius * 0.5) continue;
                dmg = HeroRollDamage(h, sk->mult, &crit);
                DamageMonster(H->inst, i, dmg, h, crit);
            }
        }
        break;
    case SKT_CHANNEL:
        H->skilling = 1; H->skillActive = id; H->skillCycle = 0;
        break;
    }
    if (sk->type != SKT_CHANNEL) StartHeroAttackAnim(h);
    return 1;
}

static void HeroChannelUpdate(int h) {
    Hero *H = &heroes[h];
    if (!H->skilling) return;
    const SkillDef *sk = &SkillDefs[H->skillActive];
    int every = sk->dur / (sk->n > 0 ? sk->n : 1); if (every < 1) every = 1;
    if (H->hp <= 0) { H->skilling = 0; return; }
    if (H->skillCycle % every == 0) ChannelFire(h, sk);
    if (++H->skillCycle >= sk->dur) { H->skilling = 0; H->skillCycle = 0; }
}

/* ================================================================== */
/* Helden-Bewegung + KI                                               */
/* ================================================================== */

/* bewegt den Helden Richtung (tx,ty); Rückgabe 1 falls bewegt */
static int HeroStepTo(int h, double tx, double ty) {
    Hero *H = &heroes[h];
    double dist = Dist(H->x, H->y, tx, ty);
    if (dist < 2.0) return 0;
    double speed = HeroMoveSpeed(h);
    double step = dist < speed ? dist : speed;
    double ang = LookAt(H->x, H->y, tx, ty);
    double dx, dy; Dir(ang, &dx, &dy);
    int sub = (int)(step / 8.0) + 1;
    int moved = 0;
    for (int i = 0; i < sub; i++) {
        double s = step / sub;
        double nx = H->x + dx * s, ny = H->y + dy * s;
        if (!getMapCollisionBoxCenter(nx, ny, HERO_RADIUS)) { H->x = nx; H->y = ny; moved = 1; }
        else {
            /* Hindernis (Zaun, Fass, Kiste ...): in leicht abgewinkelten Richtungen daran vorbeilaufen */
            static const double off[6] = { 30, -30, 60, -60, 100, -100 };
            int done = 0;
            for (int k = 0; k < 6 && !done; k++) {
                double ddx, ddy; Dir(ang + off[k], &ddx, &ddy);
                double ax = H->x + ddx * s, ay = H->y + ddy * s;
                if (!getMapCollisionBoxCenter(ax, ay, HERO_RADIUS)) { H->x = ax; H->y = ay; moved = 1; done = 1; }
            }
            if (!done) break;
        }
    }
    return moved;
}

static int HeroPotionSlotOfKind(int h, int kind) {
    for (int s = 0; s < 3; s++) {
        Item *p = &heroes[h].equip[EQ_POT1 + s];
        if (ICAT(p) == CAT_POTION && IKIND(p) == kind && PotionCharge(p) + 1e-6 >= PotionUseCost(ITIER(p))) return s;
    }
    return -1;
}

static void HeroAIPotions(int h, int nNear, int bossNear) {
    Hero *H = &heroes[h];
    int s;
    if (H->hp < H->hpMax * 0.5 && (s = HeroPotionSlotOfKind(h, POT_HEALTH)) >= 0) HeroUsePotion(h, s);
    if (H->mana < H->manaMax * 0.25 && (s = HeroPotionSlotOfKind(h, POT_MANA)) >= 0) HeroUsePotion(h, s);
    if (nNear >= 3 || bossNear) {
        if ((s = HeroPotionSlotOfKind(h, POT_ARMOR)) >= 0)    HeroUsePotion(h, s);
        if ((s = HeroPotionSlotOfKind(h, POT_ATKSPEED)) >= 0) HeroUsePotion(h, s);
    }
    /* Lauftrank: auf dem Marsch (kein Gegner in der Nähe) und auf der Flucht / bei wenig Leben im Kampf */
    if (((nNear == 0 && H->walking && !H->attacking) || (nNear >= 1 && H->hp < H->hpMax * 0.7) || H->retreat) && (s = HeroPotionSlotOfKind(h, POT_SPEED)) >= 0) HeroUsePotion(h, s);
}

static void HeroAISkills(int h, int tgt, double tgtDist) {
    Hero *H = &heroes[h];
    if (H->skilling || H->attacking) return;
    for (int slot = 0; slot < 4; slot++) {
        int id = H->skillSlots[slot];
        if (!SkillUnlocked(h, id) || H->skillCd[slot] > 0) continue;
        const SkillDef *sk = &SkillDefs[id];
        int cost = SkillManaCost(h, sk);
        int reserve = (int)(H->manaMax * 0.08);
        int use = 0;
        int nR = tgt >= 0 ? CountMonstersNear(h, sk->radius > 0 ? sk->radius * 0.9 : 300) : 0;
        int boss = 0;
        if (tgt >= 0) { Monster *m = &instances[H->inst].mon[tgt]; boss = m->role != ROLE_NORMAL || m->tier >= TIER_RARE; }
        switch (sk->type) {
        case SKT_HEAL:   use = H->hp < H->hpMax * 0.55 && H->mana >= cost; break;
        case SKT_BUFF:   use = tgt >= 0 && !HeroBuffActive(h, sk->buff) && (nR >= 3 || boss) && tgtDist < 500; break;
        case SKT_NOVA: case SKT_CONE: case SKT_POISON:
                         use = tgt >= 0 && (nR >= 2 || (boss && tgtDist < sk->radius)); break;
        case SKT_DASH:   use = tgt >= 0 && tgtDist > 180 && tgtDist < sk->radius * 0.9 && H->hp > H->hpMax * 0.4; break;
        case SKT_CHAIN:  use = tgt >= 0 && tgtDist < sk->radius * 0.9; break;
        case SKT_RAIN:   use = tgt >= 0 && tgtDist < sk->radius && (nR >= 3 || boss); break;
        case SKT_CIRCLE: use = tgt >= 0 && CountMonstersNear(h, 500) >= 3; break;
        default:         use = tgt >= 0 && tgtDist < 600; break;
        }
        if (use && (sk->type == SKT_HEAL || H->mana >= cost + reserve)) { if (HeroUseSkill(h, slot)) return; }
    }
}

/* ---- Autopilot: Wegpunkte (Knoten des Wegbaums) mit Backtracking ----
 * Jeder Held merkt sich, welche Knoten er schon erreicht hat (nicht gespeichert, nur zur Laufzeit). Ziel ist immer ein
 * Endpunkt des Wegstücks, auf dem er steht: bevorzugt der Knoten, hinter dem noch Unentdecktes liegt ("vorwärts"),
 * sonst der Elternknoten ("zurück"). An jedem Knoten wird der nächste noch nicht erledigte Zweig gewählt, sind alle
 * erledigt, geht es zum Elternknoten. Siehe doc/AUTOPILOT.md. */
static unsigned char *gVis[MAX_HEROES];
static int  gVisN[MAX_HEROES], gTgt[MAX_HEROES], gVisCnt[MAX_HEROES], gAllDone[MAX_HEROES];
static long gWatch[MAX_HEROES];

static void NavReset(int h, const Template *T) {
    free(gVis[h]);
    gVis[h] = (unsigned char *)calloc((size_t)(T->nNode > 0 ? T->nNode : 1), 1);
    gVisN[h] = T->nNode; gTgt[h] = -1; gVisCnt[h] = 0; gAllDone[h] = 0; gWatch[h] = 0;
    if (T->nNode > 0) { gVis[h][0] = 1; gVisCnt[h] = 1; }
    heroes[h].waypoint = gVisCnt[h];
}

/* done[i] = 1, wenn der Knoten i und alles dahinter schon erreicht wurde */
static void NavDoneMap(const Template *T, int tour, const unsigned char *vis, unsigned char *done) {
    for (int i = T->nNode - 1; i >= 0; i--) {
        int d = vis[i];
        for (int c = T->cFirst[i]; c >= 0 && d; c = T->cNext[c]) if ((T->kind[c] == 0 || tour) && !done[c]) d = 0;
        done[i] = (unsigned char)d;
    }
}

/* nächster Knoten nach dem Erreichen von n; -1 = alles erledigt */
static int NavNext(const Template *T, int tour, const unsigned char *vis, int n) {
    unsigned char *done = (unsigned char *)malloc((size_t)T->nNode);
    NavDoneMap(T, tour, vis, done);
    int r = -1;
    for (int c = T->cFirst[n]; c >= 0; c = T->cNext[c]) if ((T->kind[c] == 0 || tour) && !done[c]) { r = c; break; }
    if (r < 0 && n > 0 && !done[0]) r = T->par[n];            /* Sackgasse / fertiger Zweig: zurück zum Abzweig */
    free(done);
    return r;
}

static void NavArrive(int h, const Template *T, int n) {
    if (!gVis[h][n]) { gVis[h][n] = 1; gVisCnt[h]++; heroes[h].waypoint = gVisCnt[h]; gWatch[h] = 0; }
    int nx = NavNext(T, T->tour && !heroes[h].mainOnly, gVis[h], n);
    gTgt[h] = nx; gAllDone[h] = nx < 0;
}

/* Voraussichtliche Position des Helden in `sec` Sekunden (für das Vorladen der Karte).
 * Autopilot: entlang des Wegbaums (ohne den Zustand zu verändern); manuell: Richtung des Laufziels. */
static void HeroFuturePos(int h, double sec, double *ox_, double *oy_) {
    Hero *H = &heroes[h];
    double x = H->x, y = H->y, left = HeroMoveSpeed(h) * 60.0 * sec;
    *ox_ = x; *oy_ = y;
    if (sec <= 0 || left <= 0 || H->stage < 0 || H->inst < 0) return;
    if (!(H->autopilotEnabled && H->manualTimer <= 0)) {
        if (H->walking) { double d = Dist(x, y, H->xTarget, H->yTarget); if (d > 1) { double k = left < d ? left / d : 1; *ox_ = x + (H->xTarget - x) * k; *oy_ = y + (H->yTarget - y) * k; } }
        return;
    }
    const StageDef *S = &Stages[H->stage];
    const Template *T = &Templates[S->tmpl];
    if (T->nNode <= 0 || gVisN[h] != T->nNode || !gVis[h] || gTgt[h] < 0 || gAllDone[h]) return;
    unsigned char *vis = (unsigned char *)malloc((size_t)T->nNode);
    memcpy(vis, gVis[h], (size_t)T->nNode);
    int tour = T->tour && !H->mainOnly, tg = gTgt[h];
    for (int hop = 0; hop < 16 && tg >= 0 && left > 0; hop++) {
        double wx = StageOX(S) + T->nodeX[tg], wy = StageOY(S) + T->nodeY[tg], d = Dist(x, y, wx, wy);
        if (d >= left) { double k = left / d; x += (wx - x) * k; y += (wy - y) * k; left = 0; break; }
        x = wx; y = wy; left -= d; vis[tg] = 1;
        tg = NavNext(T, tour, vis, tg);
    }
    free(vis);
    *ox_ = x; *oy_ = y;
}

/* Ziel prüfen und ggf. neu wählen (nach Kampf, manueller Steuerung, Festhängen ...) */
static void NavValidate(int h, const Template *T, double ox, double oy) {
    Hero *H = &heroes[h];
    int tg = gTgt[h], c, p;
    if (MapgenSegmentNodes(H->x, H->y, &c, &p)) {
        if (tg >= 0) {
            if (c == p) { if (tg == c || T->par[tg] == c || (c > 0 && T->par[c] == tg)) return; }      /* auf einem Platz: Nachbarn gelten */
            else {
                if (tg == c || tg == p) return;
                const int ends[2] = { c, p };
                for (int k = 0; k < 2; k++) {                                                              /* kurz vor der Kreuzung: Nachbarzweig ok */
                    int s = ends[k];
                    if ((T->par[tg] == s || (s > 0 && T->par[s] == tg)) && Dist(H->x, H->y, ox + T->nodeX[s], oy + T->nodeY[s]) < 500) return;
                }
            }
        }
        if (c == p) tg = c;
        else {
            unsigned char *done = (unsigned char *)malloc((size_t)T->nNode);
            NavDoneMap(T, T->tour && !H->mainOnly, gVis[h], done);
            tg = done[c] ? p : c;                                    /* "vorwärts" (nächster Knoten) vor "zurück" */
            free(done);
        }
        gTgt[h] = tg; gAllDone[h] = 0;
        return;
    }
    /* abseits der Wege (Gedränge, Kampf): freien Knoten ansteuern */
    if (tg >= 0 && HasLineOfSight(H->x, H->y, ox + T->nodeX[tg], oy + T->nodeY[tg])) return;
    int best = -1, bestAny = -1; double bd = BIGFLOAT, bda = BIGFLOAT;
    for (int i = 0; i < T->nNode; i++) {
        double d = Dist(H->x, H->y, ox + T->nodeX[i], oy + T->nodeY[i]);
        if (d < bda) { bda = d; bestAny = i; }
        if (d < bd && HasLineOfSight(H->x, H->y, ox + T->nodeX[i], oy + T->nodeY[i])) { bd = d; best = i; }
    }
    gTgt[h] = best >= 0 ? best : bestAny; gAllDone[h] = 0;
}

static void HeroPatrol(int h) {
    Hero *H = &heroes[h];
    const StageDef *S = &Stages[H->stage];
    const Template *T = &Templates[S->tmpl];
    const double ox = StageOX(S), oy = StageOY(S);
    if (T->nNode <= 0) return;
    if (gVisN[h] != T->nNode || !gVis[h]) NavReset(h, T);
    if (gAllDone[h]) {
        /* Weg zu Ende: übrige Gegner direkt ansteuern (kein Pathfinding) */
        int m = HeroNearestMonster(h, BIGFLOAT, NULL);
        if (m >= 0) {
            Monster *mo = &instances[H->inst].mon[m];
            double tx = mo->x, ty = mo->y;
            if (!HasLineOfSight(H->x, H->y, mo->x, mo->y)) {  /* Wand dazwischen: über den Knoten gehen, der dem Gegner am nächsten und frei erreichbar ist */
                double bd = BIGFLOAT;
                for (int i = 0; i < T->nNode; i++) {
                    double wx = ox + T->nodeX[i], wy = oy + T->nodeY[i];
                    if (Dist(H->x, H->y, wx, wy) < 40 || !HasLineOfSight(H->x, H->y, wx, wy)) continue;
                    double d = Dist(wx, wy, mo->x, mo->y);
                    if (d < bd) { bd = d; tx = wx; ty = wy; }
                }
            }
            H->walking = HeroStepTo(h, tx, ty);
            if (H->walking) H->angle = LookAt(H->x, H->y, tx, ty);
        } else if (!H->attacking) {
            int keep = gVisCnt[h]; (void)keep;               /* weit und breit kein Gegner: Rundgang von vorn */
            memset(gVis[h], 0, (size_t)T->nNode); gVis[h][0] = 1; gVisCnt[h] = 1; gAllDone[h] = 0; gTgt[h] = -1;
        }
        return;
    }
    if (gTgt[h] >= 0 && Dist(H->x, H->y, ox + T->nodeX[gTgt[h]], oy + T->nodeY[gTgt[h]]) < HeroMoveSpeed(h) * 1.1 + 12) { NavArrive(h, T, gTgt[h]); return; }
    NavValidate(h, T, ox, oy);
    if (gTgt[h] < 0) return;
    double wx = ox + T->nodeX[gTgt[h]], wy = oy + T->nodeY[gTgt[h]];
    if (Dist(H->x, H->y, wx, wy) < HeroMoveSpeed(h) * 1.1 + 12) { NavArrive(h, T, gTgt[h]); return; }
    H->walking = HeroStepTo(h, wx, wy);
    if (H->walking) H->angle = LookAt(H->x, H->y, wx, wy);
}

static void HeroAI(int h) {
    Hero *H = &heroes[h];
    double range = ClassAttackRange(H->class);
    double tgtDist = BIGFLOAT;
    int tgt = (H->focus >= 0 && instances[H->inst].mon[H->focus].alive) ? H->focus : -1;
    if (tgt < 0) { H->focus = -1; tgt = HeroNearestMonster(h, cfg.hero_aggro_range, &tgtDist); }
    else tgtDist = Dist(H->x, H->y, instances[H->inst].mon[tgt].x, instances[H->inst].mon[tgt].y);
    /* Ziele hinter Wänden ignorieren (kein Pathfinding), ebenso kurz nach dem Festhängen */
    if (tgt >= 0 && tgtDist > 100) {
        Monster *tm = &instances[H->inst].mon[tgt];
        if (H->ignoreT > 0 || !HasLineOfSight(H->x, H->y, tm->x, tm->y)) { tgt = -1; H->focus = -1; tgtDist = BIGFLOAT; }
    }

    int nNear = CountMonstersNear(h, 450);
    int bossNear = 0;
    if (tgt >= 0) { Monster *m = &instances[H->inst].mon[tgt]; bossNear = (m->role != ROLE_NORMAL || m->tier >= TIER_UNIQUE) && tgtDist < 700; }

    /* Rückzug bei niedrigem Leben und ohne Heiltrank */
    if (H->hp < H->hpMax * cfg.hero_retreat_hp && HeroPotionSlotOfKind(h, POT_HEALTH) < 0 && nNear > 0) H->retreat = 1;
    if (H->hp > H->hpMax * cfg.hero_retreat_resume_hp || nNear == 0) H->retreat = 0;

    HeroAIPotions(h, nNear, bossNear);
    /* Fernkämpfer: ohne freien Schuss (Ecke im Weg) weder Skills noch Angriffe; stattdessen seitlich ausweichen bzw. näher ran */
    int blockedShot = 0;
    if (tgt >= 0 && ClassIsRanged(H->class)) {
        Monster *bm = &instances[H->inst].mon[tgt];
        blockedShot = !HasClearShot(H->x, H->y, bm->x, bm->y, 16);
    }
    HeroAISkills(h, blockedShot ? -1 : tgt, blockedShot ? BIGFLOAT : tgtDist);

    H->walking = 0;
    if (tgt < 0) { HeroPatrol(h); return; }

    Monster *m = &instances[H->inst].mon[tgt];
    if (blockedShot) {
        double face0 = LookAt(H->x, H->y, m->x, m->y), best = -1, bx = m->x, by = m->y;
        static const double offs[6] = { 70, -70, 130, -130, 190, -190 };
        double dx, dy; Dir(face0 + 90, &dx, &dy);
        int start = (H->ignoreT > 0 || (engineStep / 90) & 1) ? 1 : 0;               /* Seite wechseln, falls eine Seite nicht hilft */
        for (int k = 0; k < 6; k++) {
            double o = offs[(k + start) % 6];
            double cx = H->x + dx * o, cy = H->y + dy * o;
            if (getMapCollision((int)cx, (int)cy) || !HasClearShot(H->x, H->y, cx, cy, 14)) continue;
            if (HasClearShot(cx, cy, m->x, m->y, 16)) { best = k; bx = cx; by = cy; break; }
        }
        (void)best;
        H->walking = HeroStepTo(h, bx, by);
        H->angle = face0;
        return;
    }
    double face = LookAt(H->x, H->y, m->x, m->y);
    double surface = tgtDist - m->radius;
    int ranged = ClassIsRanged(H->class);
    double hold = ranged ? range * 0.7 : range * 0.8;

    if (H->retreat) {                                  /* weglaufen */
        double dx, dy; Dir(face + 180, &dx, &dy);
        H->walking = HeroStepTo(h, H->x + dx * 100, H->y + dy * 100);
        if (H->walking) H->angle = face;
    } else if (ranged && surface < range * 0.30) {     /* Abstand halten (kiten) */
        double dx, dy; Dir(face + 180, &dx, &dy);
        H->walking = HeroStepTo(h, H->x + dx * 100, H->y + dy * 100);
        if (!H->walking) H->walking = 0;
        H->angle = face;
    } else if (surface > hold) {                       /* näher ran */
        H->walking = HeroStepTo(h, m->x, m->y);
        H->angle = face;
    } else {
        H->angle = face;
    }
    if (surface <= range) HeroBasicAttack(h, face, tgt);
}

/* manuelle Steuerung: Ziel-Monster oder Laufziel */
static void HeroManual(int h) {
    Hero *H = &heroes[h];
    H->walking = 0;
    gTgt[h] = -1; gAllDone[h] = 0;                       /* beim Zurückschalten auf Autopilot Ziel neu wählen */
    if (H->focus >= 0 && instances[H->inst].mon[H->focus].alive) {
        Monster *m = &instances[H->inst].mon[H->focus];
        double range = ClassAttackRange(H->class);
        double d = Dist(H->x, H->y, m->x, m->y) - m->radius;
        double face = LookAt(H->x, H->y, m->x, m->y);
        if (d > range * 0.8) { H->walking = HeroStepTo(h, m->x, m->y); H->angle = face; }
        if (d <= range) HeroBasicAttack(h, face, H->focus);
        return;
    }
    H->focus = -1;
    if (Dist(H->x, H->y, H->xTarget, H->yTarget) > 6) {
        H->walking = HeroStepTo(h, H->xTarget, H->yTarget);
        if (H->walking) H->angle = LookAt(H->x, H->y, H->xTarget, H->yTarget);
    }
}

static void HeroUpdate(int h) {
    Hero *H = &heroes[h];
    if (!H->isHero || H->stage < 0 || H->inst < 0) return;
    for (int s = 0; s < 4; s++) { if (H->skillCd[s] > 0) H->skillCd[s]--; if (H->buffF[s] > 0) H->buffF[s]--; }
    if (H->hp <= 0) { H->walking = 0; return; }
    if (H->hp < H->hpMax) { H->hp += H->hpRegen / 60.0; if (H->hp > H->hpMax) H->hp = H->hpMax; }
    if (H->mana < H->manaMax) { H->mana += H->manaRegen / 60.0; if (H->mana > H->manaMax) H->mana = H->manaMax; }
    if (H->attacking && ++H->attackCycle >= H->attackTotal) { H->attacking = 0; H->attackCycle = 0; }
    HeroChannelUpdate(h);
    if (instances[H->inst].state != RUN_PLAYING) { H->walking = 0; return; }
    if (H->manualTimer > 0) H->manualTimer--;
    if (H->skilling) { H->walking = 0; return; }
    if (H->ignoreT > 0) H->ignoreT--;
    if (H->autopilotEnabled && H->manualTimer <= 0) HeroAI(h);
    else HeroManual(h);
    /* Festhänge-Erkennung (nur Autopilot): lange kaum bewegt, obwohl Laufen gewollt */
    if (H->autopilotEnabled && H->manualTimer <= 0) {
        if (++H->stuckT >= 150) {
            if (Dist(H->x, H->y, H->stuckX, H->stuckY) < 30 && !H->attacking && CountMonstersNear(h, 150) == 0) {
                if (H->ignoreT > 0 && gTgt[h] >= 0 && gVis[h]) {            /* zweites Mal: Knoten überspringen */
                    const Template *T = &Templates[Stages[H->stage].tmpl];
                    NavArrive(h, T, gTgt[h]);
                } else gTgt[h] = -1;                                         /* erst: Ziel neu wählen */
                H->ignoreT = 240; H->focus = -1;
            }
            H->stuckX = H->x; H->stuckY = H->y; H->stuckT = 0;
        }
        /* Watchdog: zu lange kein neuer Wegpunkt -> zurück zum Start, alles wieder unentdeckt */
        if (cfg.autopilot_watchdog_minutes > 0 && ++gWatch[h] > (long)(cfg.autopilot_watchdog_minutes * 3600)) {
            const StageDef *S = &Stages[H->stage]; const Template *T = &Templates[S->tmpl];
            double sx = StageOX(S) + T->startX, sy = StageOY(S) + T->startY;
            EnsureMapAround(sx, sy, 200);
            H->x = sx; H->y = sy;
            if (getMapCollisionBoxCenter(H->x, H->y, HERO_RADIUS)) { H->x = sx; H->y = sy; }
            H->xTarget = H->x; H->yTarget = H->y; H->focus = -1; H->angle = T->angle; H->ignoreT = 0;
            NavReset(h, T);
        }
    } else gWatch[h] = 0;
    if (H->walking) H->walkCycle++; else H->walkCycle = 0;
}

/* Restzeit der Todes-Wartezeit in Sekunden, -1 = Held ist nicht ausgeschaltet */
static int HeroDeathWait(int h) {
    Hero *H = &heroes[h];
    if (!H->isHero || H->inst < 0 || !instances[H->inst].used || instances[H->inst].state != RUN_LOST) return -1;
    return (instances[H->inst].timer + 59) / 60;
}
static void HeroSkipDeath(int h) {
    if (HeroDeathWait(h) >= 0) instances[heroes[h].inst].timer = 1;
}

static void InstanceUpdate(int in) {
    Instance *I = &instances[in];
    if (!I->used) return;
    if (I->state == RUN_PLAYING) {
        BuildActive(in);
        for (int _a = 0; _a < I->nAct; _a++) MonsterUpdate(in, I->act[_a]);
        SeparateMonsters(in);
        if (InstanceAliveHeroes(in) == 0) {
            I->state = RUN_LOST; I->timer = (int)(cfg.death_cooldown_seconds * 60) + 1;
            for (int k = 0; k < I->nHeroes; k++) heroes[I->heroId[k]].autoNext = 0;   /* nach dem Tod kein Auto-Weiter mehr */
        }
    } else {
        if (--I->timer <= 0) {
            if (I->state == RUN_CLEARED && I->nextStage >= 0) {
                int a = I->heroId[0], b = I->nHeroes > 1 ? I->heroId[1] : -1, ns = I->nextStage;
                StartStage(a, ns, b);
            } else RestartInstance(in);
        }
    }
}

/* sucht von (x,y) aus in wachsenden Ringen die nächste Stelle, an der ein Körper mit Radius r nirgends anstößt */
static int FindFreeSpot(double *x, double *y, int r) {
    if (!getMapCollisionBoxCenter(*x, *y, r)) return 1;
    for (int ring = 1; ring <= 120; ring++) {
        double d = ring * 24.0;
        int n = 8 + ring * 4;
        for (int k = 0; k < n; k++) {
            double a = 6.283185307179586 * k / n;
            double px = *x + cos(a) * d, py = *y + sin(a) * d;
            if (!getMapCollisionBoxCenter(px, py, r)) { *x = px; *y = py; return 1; }
        }
    }
    return 0;
}

/* Die Kollision wurde (wieder) eingeschaltet: Helden und aktive Monster, die durch Wände gelaufen sind und
 * jetzt darin stecken, kämen nie wieder heraus. Sie werden an die nächste freie Stelle gesetzt. */
static void CollisionResync(void) {
    for (int h = 0; h < MAX_HEROES; h++) {
        Hero *H = &heroes[h];
        if (!H->isHero || H->inst < 0 || H->hp <= 0) continue;
        if (FindFreeSpot(&H->x, &H->y, HERO_RADIUS)) { H->xTarget = H->x; H->yTarget = H->y; }
    }
    for (int in = 0; in < MAX_HEROES; in++) {
        Instance *I = &instances[in];
        if (!I->used) continue;
        for (int a = 0; a < I->nAct; a++) {
            Monster *m = &I->mon[I->act[a]];
            if (m->alive) FindFreeSpot(&m->x, &m->y, 12);
        }
    }
}

static void SimStep(void) {
    static int lastCollision = 1;
    if (CollisionOn() && !lastCollision) CollisionResync();
    lastCollision = CollisionOn() != 0;
    for (int i = 0; i < MAX_HEROES; i++) HeroUpdate(i);
    for (int i = 0; i < MAX_HEROES; i++) InstanceUpdate(i);
    for (int i = 0; i < MAX_PROJECTILES; i++) ProjectileUpdate(i);
    for (int i = 0; i < MAX_FX; i++) if (fxs[i].used && --fxs[i].life <= 0) fxs[i].used = 0;
    for (int i = 0; i < MAX_FLOATTEXT; i++) if (floatTexts[i].life > 0) { floatTexts[i].life--; floatTexts[i].y -= 1.2; }
}

/* ================================================================== */
/* Spieler-Aktionen (Crafting, Upgrade, Shop)                         */
/* ================================================================== */

/* Verstärkungssteine im Inventar (Art + Stufe müssen zum Item passen) */
static int InvStoneCount(int kind, int tier) {
    int n = 0;
    for (int i = 0; i < MAX_INV; i++) {
        Item *s = &player.inv[i];
        if (ICAT(s) == CAT_STONE && IKIND(s) == kind && ITIER(s) == tier) n += s->value;
    }
    return n;
}
static void InvTakeStone(int kind, int tier, int n) {
    for (int i = 0; i < MAX_INV && n > 0; i++) {
        Item *s = &player.inv[i];
        if (ICAT(s) == CAT_STONE && IKIND(s) == kind && ITIER(s) == tier) {
            int t = s->value < n ? s->value : n;
            s->value -= t; n -= t;
            if (s->value == 0) memset(s, 0, sizeof *s);
        }
    }
}
/* Ergebnis von UpgradeItemPtr */
enum { UP_NO = 0, UP_OK, UP_FAIL };
/* Ein Verstärkungsversuch: verbraucht immer einen passenden Stein; bei Misserfolg bleibt das Item-Level. */
static int UpgradeItemPtr(Item *it) {
    int sk = ItemStoneKind(it);
    if (sk < 0 || !ItemCanLevel(it)) return UP_NO;
    if (InvStoneCount(sk, ITIER(it)) < 1) return UP_NO;
    double chance = ItemUpgradeChance(it);
    InvTakeStone(sk, ITIER(it), 1);
    if (Rnd(10000) < (int)(chance * 100 + 0.5)) { ItemLevelUp(it, Rnd(100)); return UP_OK; }
    return UP_FAIL;
}

/* Zerlegen: liefert Material, Gold und Verstärkungssteine; atomar (bei Platzmangel passiert nichts). */
static int DisassembleItem(int invIdx) {
    Item *it = &player.inv[invIdx];
    DisassemblyResult r;
    if (ItemIsEmpty(it) || !ItemDisassemble(it, &r)) return 0;
    static Item backup[MAX_INV];
    memcpy(backup, player.inv, sizeof backup);
    memset(it, 0, sizeof *it);
    Item m = ItemMakeMaterial(r.matKind, r.matAmount);
    int ok = InvAdd(&m);
    if (ok && r.stones > 0) { Item st = ItemMakeStack(CAT_STONE, r.stoneTier, r.stoneKind, r.stones); ok = InvAdd(&st); }
    if (!ok) { memcpy(player.inv, backup, sizeof backup); return 0; }
    player.gold += r.gold;
    return 1;
}

/* Herstellen nach Rezept ri; sub = Klasse bzw. Rüstungsteil. Atomar. */
static int CraftRecipeDo(int ri, int sub) {
    if (ri < 0 || ri >= CraftRecipeCount) return 0;
    const CraftRecipe *c = &CraftRecipes[ri];
    Recipe r; CraftRecipeToRecipe(c, &r);
    Item out = CraftOutput(c, sub);
    if (ItemIsEmpty(&out) || !RecipeAffordable(&r)) return 0;
    static Item backup[MAX_INV];
    memcpy(backup, player.inv, sizeof backup);
    double gold = player.gold;
    RecipePay(&r);
    if (!InvAdd(&out)) { memcpy(player.inv, backup, sizeof backup); player.gold = gold; return 0; }
    return 1;
}

/* ================================================================== */
/* Diamanten-Shop (shop.dat): Limits, Käufe, Schriftrollen benutzen    */
/* ================================================================== */

static long long DaysFromCivil(int y, int m, int d) {          /* Tage seit 1970-01-01 (m: 1..12) */
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
/* Tages-, Wochen- (Montag = Wochenanfang) und Monatsnummer der lokalen Zeit */
static void ShopStamps(int *day, int *week, int *month) {
    time_t t = time(NULL);
    const struct tm *lt = localtime(&t);                      /* lokale Gerätezeit (UEFI: UTC) */
    struct tm tmv = *lt;
    long long days = DaysFromCivil(tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
    *day = (int)days; *week = (int)((days + 3) / 7); *month = (tmv.tm_year + 1900) * 12 + tmv.tm_mon;
}
/* setzt abgelaufene Limits zurück (täglich / wöchentlich / monatlich) */
static void ShopCheckPeriods(void) {
    int d, w, m; ShopStamps(&d, &w, &m);
    int rd = d != player.dayStamp, rw = w != player.weekStamp, rm = m != player.monthStamp;
    if (!rd && !rw && !rm) return;
    for (int i = 0; i < MAX_SHOP_COUNTS; i++) {
        ShopCount *c = &player.shopCounts[i];
        if (!c->id[0]) continue;
        if ((c->per == SHOPLIM_DAILY && rd) || (c->per == SHOPLIM_WEEKLY && rw) || (c->per == SHOPLIM_MONTHLY && rm)) memset(c, 0, sizeof *c);
    }
    player.dayStamp = d; player.weekStamp = w; player.monthStamp = m;
}
static ShopCount *ShopCountFor(const ShopOffer *o, int create) {
    ShopCount *freeSlot = NULL;
    for (int i = 0; i < MAX_SHOP_COUNTS; i++) {
        ShopCount *c = &player.shopCounts[i];
        if (!c->id[0]) { if (!freeSlot) freeSlot = c; continue; }
        if (!strncmp(c->id, o->id, sizeof c->id)) return c;
    }
    if (create && freeSlot) { snprintf(freeSlot->id, sizeof freeSlot->id, "%s", o->id); freeSlot->per = (unsigned char)o->limKind; return freeSlot; }
    return NULL;
}
/* verbleibende Käufe (-1 = unbegrenzt) */
static int ShopOfferLeft(const ShopOffer *o) {
    if (o->limKind == SHOPLIM_NONE) return -1;
    ShopCount *c = ShopCountFor(o, 0);
    int used = c ? c->n : 0;
    return o->limN > used ? o->limN - used : 0;
}
static Item ShopMakeFromId(const char *id, int amount) {
    Item r; memset(&r, 0, sizeof r);
    const ItemDef *d = ItemDefFind(id);
    if (!d) return r;
    if (d->cat == CAT_STONE || d->cat == CAT_SCROLL || d->cat == CAT_MATERIAL) return ItemMakeStack(d->cat, d->tier, d->kind, amount);
    r = ItemMake(d->cat, d->tier, d->kind, d->idx);
    if (d->cat == CAT_POTION) r.value = POTION_FULL;
    return r;
}
/* Kauf eines Angebots (atomar: bei Platzmangel ändert sich nichts). Rückgabe 1 = gekauft, sonst err = Grund */
static int ShopBuyOffer(int oi, char *err, int errSize) {
    ShopCheckPeriods();
    const ShopOffer *o = &ShopOffers[oi];
    if (ShopOfferLeft(o) == 0) { snprintf(err, errSize, "Limit erreicht"); return 0; }
    if (player.diamonds < o->cost) { snprintf(err, errSize, "Nicht genug Diamanten"); return 0; }
    static Item backup[MAX_INV];
    memcpy(backup, player.inv, sizeof backup);
    int ok = 1;
    if (!strcmp(o->give, "diamonds")) player.diamonds += o->amount;
    else if (!strncmp(o->give, "random_stone", 12)) {
        int fixedKind = !strcmp(o->give, "random_stone_weapon") ? STONE_WEAPON : !strcmp(o->give, "random_stone_armor") ? STONE_ARMOR : !strcmp(o->give, "random_stone_jewelry") ? STONE_JEWELRY : -1;
        for (int i = 0; i < o->amount && ok; i++) {
            Item s = ItemMakeStack(CAT_STONE, Rnd(TIER_COUNT), fixedKind >= 0 ? fixedKind : Rnd(STONE_COUNT), 1);
            ok = InvAdd(&s);
        }
    } else if (!strcmp(o->give, "random_ring") || !strcmp(o->give, "random_necklace")) {
        int neck = o->give[7] == 'n';
        for (int i = 0; i < o->amount && ok; i++) { Item j = ItemRandomJewelry(neck); ok = InvAdd(&j); }
    } else {
        Item it = ShopMakeFromId(o->give, o->amount);
        if (ItemIsEmpty(&it)) { snprintf(err, errSize, "Angebot ungültig"); return 0; }
        if (ItemIsStackable(&it)) ok = InvAdd(&it);
        else for (int i = 0; i < o->amount && ok; i++) ok = InvAdd(&it);
    }
    if (!ok) { memcpy(player.inv, backup, sizeof backup); snprintf(err, errSize, "Nicht genug freie Inventarplätze"); return 0; }
    player.diamonds -= o->cost;
    if (o->limKind != SHOPLIM_NONE) {
        ShopCount *c = ShopCountFor(o, 1);
        if (!c) { snprintf(err, errSize, "Zähler voll"); return 0; }
        c->n++;
    }
    return 1;
}

/* Schriftrolle aus dem Inventar benutzen: verlängert die Wirkung um scroll_hours ab jetzt bzw. ab Ablaufzeit */
static int UseScroll(int invIdx) {
    Item *it = &player.inv[invIdx];
    if (ICAT(it) != CAT_SCROLL) return 0;
    int k = IKIND(it);
    long long now = (long long)time(NULL), base = player.scrollUntil[k] > now ? player.scrollUntil[k] : now;
    player.scrollUntil[k] = base + (long long)(cfg.scroll_hours * 3600.0);
    if (--it->value == 0) memset(it, 0, sizeof *it);
    return 1;
}

/* ================================================================== */
/* Offline-Näherung (statt die Zeit Schritt für Schritt nachzuspielen) */
/* ================================================================== */
/* Je Karte (Instanz) wird einmal ausgerechnet, wie lange ein Durchlauf dauert und wie oft die Helden dabei sterben:
 *   Tötungszeit je Monster   = Monster-HP / Helden-Schaden pro Schritt (Gruppen addieren sich)
 *   Leben je Held            = max. HP / Schaden, den Monster in dieser Zeit anrichten  ("Kills pro Leben", kpl)
 *   Todeswahrscheinlichkeit  = 1 / (1 + (kpl / Monster je Durchlauf)^4)      (stufenlos: ~0 bei viel stärker, 0,5 bei gleichauf)
 * Ein Tod kostet die Todes-Wartezeit (death_cooldown_seconds). Aus der erwarteten Dauer je Durchlauf folgen Durchläufe,
 * Kills, Erfahrung, Gold und Kisten für die ganze Zeit; alles statisch (kein Level-Anstieg währenddessen) und wird zum Schluss auf
 * einmal gutgeschrieben. Die Kisten werden gewürfelt (ganzzahliger Teil sicher, Rest als Wahrscheinlichkeit). */
#define OFF_SAFETY      0.75   /* Gesamtabschlag: Offline ist nie besser als Online */
#define OFF_SKILL_BONUS 1.25   /* Skills/Tränke erhöhen den Schaden etwas über den Grundangriff */
#define OFF_GROUP       1.5    /* mehrere Monster greifen gleichzeitig an */
#define OFF_TOUR        1.8    /* Wegfaktor, wenn der Autopilot auch alle Abzweige abläuft */
#define OFF_KPL_EXP     2.5    /* Steilheit: wie schnell Kills pro Leben mit der Stärke wachsen */
#define OFF_WALK        1.15   /* Wegfaktor sonst (Umwege, Stehenbleiben) */

typedef struct { long long kills; double gold; int heroLevels, playerLevels; double simSec; int mode; } OfflineReport;
static OfflineReport gOff;
static double gOffPending = 0;     /* Sekunden Offline-Zeit, die die Hauptschleife als Nächstes nachholen soll (Klick in der Ansicht "Offline") */

static double OffSmooth(double x, double a, double b) {
    if (x <= a) return 0;
    if (x >= b) return 1;
    double t = (x - a) / (b - a); return t * t * (3.0 - 2.0 * t);
}
/* Anteil des Zeitraums [t0, t1], in dem Schriftrolle k wirkte */
static int gOffNoScroll = 0;      /* 1 = Nachholen ohne Schriftrollen-Wirkung (Offline-Punkte-System: Rollen gelten nur für die Echtzeit) */
static double OffScrollFrac(int k, double t0, double t1) {
    if (gOffNoScroll) return 0;
    double e = (double)player.scrollUntil[k];
    if (e <= t0 || t1 <= t0) return 0;
    return e >= t1 ? 1.0 : (e - t0) / (t1 - t0);
}
/* Kistenwahrscheinlichkeit der Stufe t, mit den Schriftrollen anteilig zur Zeit */
static double OffChestChance(int t, double fExplore, double fLuck) {
    double p = 1.0 / (double)TierChestDenominator(t);
    p *= 1.0 + fExplore;                                   /* Erkundung: x2 */
    p *= 1.0 + fLuck * (double)((1 << (t + 1)) - 1);        /* Glück: x2 .. x64 */
    return p > 1.0 ? 1.0 : p;
}

typedef struct { double n, hp, atk, dmgRate, xpM, goldM, rolls; } OffStage;   /* Summen über alle Monster eines Durchlaufs */

/* mittlere Zusammensetzung einer Karte (drei Stichproben der echten Spawn-Regeln, ohne Karten-Kollision) */
static void OffSampleStage(const StageDef *S, OffStage *o) {
    memset(o, 0, sizeof *o);
    const Template *T = &Templates[S->tmpl];
    const int samples = 3;
    for (int s = 0; s < samples; s++)
        for (int i = 0; i < T->nSpawn; i++) {
            int role = T->spawn[i].role;
            int cnt = 1;
            if (role == ROLE_NORMAL) {
                double extra = cfg.monster_count_per_level * S->level;
                cnt += (int)extra + (Rnd01() < extra - (int)extra ? 1 : 0);
            }
            for (int k = 0; k < cnt; k++) {
                Monster m; InitMonster(&m, S, PickMonsterType(S->level, role), role, 0, 0);
                o->n++; o->hp += m.hpMax; o->atk += m.atk;
                o->dmgRate += m.atk / (m.type == MONSTER_BRUTE ? 70.0 : 40.0);     /* Schaden je Schritt */
                o->xpM += Tiers[m.tier].monXp; o->goldM += Tiers[m.tier].monGold; o->rolls += Tiers[m.tier].monChestRolls;
            }
        }
    o->n /= samples; o->hp /= samples; o->atk /= samples; o->dmgRate /= samples;
    o->xpM /= samples; o->goldM /= samples; o->rolls /= samples;
}

/* Schaden je Schritt eines Helden gegen Monster */
static double OffHeroDps(int h) {
    Hero *H = &heroes[h];
    double aoe = 1.0;
    switch (H->class) { case CLASS_Warrior: aoe = 1.6; break; case CLASS_Shaman: aoe = 1.6; break; case CLASS_Knight: aoe = 1.25; break; default: break; }
    int ticks = (int)(ClassAttackInterval(H->class) / H->atkSpeed); if (ticks < 4) ticks = 4;
    double critF = 1.0 + (H->crit / 100.0) * (H->critMul - 1.0);
    return H->atk * critF * aoe * OFF_SKILL_BONUS / ticks;
}

/* Rechnet die Offline-Zeit "seconds" (Echtzeit-Sekunden seit dem Speichern) ein und schreibt sie gut */
static void OfflineEstimate(double seconds, double gamespeed, long long saveTime) {
    memset(&gOff, 0, sizeof gOff);
    gStatHeroXp = gStatPlayerXp = 0; memset(gStatChests, 0, sizeof gStatChests);
    long long kills0 = player.totalKills; double gold0 = player.gold; int plv0 = player.level, hlv0 = 0;
    for (int i = 0; i < MAX_HEROES; i++) if (heroes[i].isHero) hlv0 += heroes[i].level;
    double t0 = (double)saveTime, t1 = t0 + seconds;
    double fXp = OffScrollFrac(SCR_XP, t0, t1), fGold = OffScrollFrac(SCR_GOLD, t0, t1);
    double fExp = OffScrollFrac(SCR_EXPLORE, t0, t1), fLuck = OffScrollFrac(SCR_LUCK, t0, t1);
    double xpMul = 1.0 + fXp, goldMul = 1.0 + fGold;       /* Rollen verdoppeln */
    double ticksTotal = seconds * gamespeed * 60.0;
    for (int in = 0; in < MAX_HEROES; in++) {
        Instance *I = &instances[in];
        if (!I->used || I->nHeroes <= 0) continue;
        const StageDef *S = &Stages[I->stage];
        const Template *T = &Templates[S->tmpl];
        OffStage o; OffSampleStage(S, &o);
        if (o.n < 1) continue;
        double dps = 0, hpSum = 0, def = 0, block = 0, speed = 0; int tourAny = 0;
        for (int k = 0; k < I->nHeroes; k++) {
            Hero *H = &heroes[I->heroId[k]];
            dps += OffHeroDps(I->heroId[k]); hpSum += H->hpMax; def += H->def; block += H->block; speed += H->moveSpeed;
            if (T->tour && !H->mainOnly) tourAny = 1;
        }
        double nH = I->nHeroes; def /= nH; block /= nH; speed /= nH;
        if (dps <= 0 || speed <= 0) continue;
        double kArm = MonsterArmorK(S->level), mit = kArm / (kArm + def) * (1.0 - block / 100.0);
        double ttkRun = o.hp / dps;                                   /* Schritte, um alle Monster zu töten */
        double dmgRun = (o.dmgRate / o.n) * ttkRun * OFF_GROUP * mit;    /* Gesamtschaden je Durchlauf (ein Monster nach dem anderen) */
        /* Kills pro Leben: Zwischen den Kämpfen heilen Regeneration und Tränke (die mit jedem Kill nachgefüllt werden), entscheidend ist also,
         * wie viel eines Lebens ein einzelner Kill kostet (f). Je kleiner f, desto überproportional mehr Kills bis zum Tod (kpl = (1/f)^OFF_KPL_EXP). */
        double f = dmgRun / o.n / hpSum;
        double kpl = f > 0 ? pow(1.0 / f, OFF_KPL_EXP) : 1e9;
        double travel = T->pathLen / speed * (tourAny ? OFF_TOUR : OFF_WALK);
        double tRun = travel + ttkRun;                                /* Schritte je vollständigem Durchlauf */
        double tKill = tRun / o.n;
        double q = kpl / o.n;
        double pDie = 1.0 / (1.0 + q * q * q * q);
        double killsDie = 0.5 * (kpl < o.n ? kpl : o.n) * OffSmooth(kpl, 0.4, 1.2);   /* unter ~1 Kill je Leben: nichts */
        double killsRun = (1.0 - pDie) * o.n + pDie * killsDie;
        double deathTicks = cfg.death_cooldown_seconds * 60.0 + 1.0;
        double timeRun = (1.0 - pDie) * (tRun + 240.0) + pDie * (killsDie * tKill + deathTicks);
        if (timeRun < 60.0) timeRun = 60.0;
        double runs = ticksTotal / timeRun * OFF_SAFETY;
        double frac = killsRun / o.n;                                 /* Anteil der Monster, der je Durchlauf fällt */
        double xpKill = XpForKill(S->level) * S->xpMul * xpMul;
        double xpRun = xpKill * o.xpM * frac + (1.0 - pDie) * XpForKill(S->level) * 10.0 * S->xpMul * xpMul;
        double goldRun = GoldPerKill(S->level) * o.goldM * frac * goldMul
                       + (1.0 - pDie) * GoldPerKill(S->level) * cfg.stage_bonus_repeat * goldMul;
        double plXpRun = xpKill / S->xpMul * o.xpM * frac * cfg.player_xp_share + (1.0 - pDie) * XpForKill(S->level) * 10.0;
        double kills = runs * killsRun;
        player.totalKills += (long long)(kills + 0.5);
        player.gold += runs * goldRun;
        PlayerGainXp(runs * plXpRun);
        /* Kisten: je Stufe Erwartungswert, gewürfelt; auf die Helden nach Schadensanteil verteilt */
        for (int t = 0; t < TIER_COUNT; t++) {
            double e = runs * frac * o.rolls * OffChestChance(t, fExp, fLuck);
            for (int k = 0; k < I->nHeroes; k++) {
                int h = I->heroId[k];
                double share = e * OffHeroDps(h) / dps;
                int n = (int)share + (Rnd01() < share - (int)share ? 1 : 0);
                for (int c = 0; c < n; c++) AddChest(h, t, S->level);      /* Offline ohne Rucksack-Limit */
            }
        }
        for (int k = 0; k < I->nHeroes; k++) {
            int h = I->heroId[k];
            heroes[h].kills += (long long)(kills + 0.5);
            HeroGainXp(h, runs * xpRun);
        }
    }
    int hlv1 = 0;
    for (int i = 0; i < MAX_HEROES; i++) if (heroes[i].isHero) hlv1 += heroes[i].level;
    gOff.kills = player.totalKills - kills0; gOff.gold = player.gold - gold0;
    gOff.heroLevels = hlv1 - hlv0; gOff.playerLevels = player.level - plv0; gOff.simSec = seconds; gOff.mode = 1;
}

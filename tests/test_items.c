#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../items.h"
#include "../config.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void) {
    CfgInit();
    if (LoadItemConfigs("../data") != 0) { printf("FAIL: Konfiguration\n"); return 1; }
    /* Werte aus doc/Strength.ods */
    CHECK(fabs(TableStrength(0, 0) - 5.0) < 1e-9);
    CHECK(fabs(TableStrength(23, 21) - 10237399.7) < 1.0);
    CHECK(fabs(TableStrength(6, 21) - 405.8) < 0.1);
    /* Tier-Layout 7,5,5,5,1,1 = 24 */
    int sum = 0; for (int t = 0; t < TIER_COUNT; t++) sum += TierSlotCount(t);
    CHECK(sum == 24);
    int reqN[] = {0,1,5,10,15,20,25}, reqM[] = {20,25,35,45,50}, reqR[] = {40,50,60,70,80},
        reqU[] = {60,70,80,90,100};
    for (int i = 0; i < 7; i++) { Item w = ItemMake(CAT_WEAPON, TIER_NORMAL, 0, i); CHECK(ItemRequiredLevel(&w) == reqN[i]); }
    for (int i = 0; i < 5; i++) { Item w = ItemMake(CAT_WEAPON, TIER_MAGIC,  0, i); CHECK(ItemRequiredLevel(&w) == reqM[i]); }
    for (int i = 0; i < 5; i++) { Item w = ItemMake(CAT_WEAPON, TIER_RARE,   0, i); CHECK(ItemRequiredLevel(&w) == reqR[i]); }
    for (int i = 0; i < 5; i++) { Item w = ItemMake(CAT_WEAPON, TIER_UNIQUE, 0, i); CHECK(ItemRequiredLevel(&w) == reqU[i]); }
    Item w = ItemMake(CAT_WEAPON, TIER_BOSS, 0, 0);      CHECK(ItemRequiredLevel(&w) == 80);
    w = ItemMake(CAT_WEAPON, TIER_LEGENDARY, 0, 0);      CHECK(ItemRequiredLevel(&w) == 100);
    Item ring = ItemMake(CAT_RING, TIER_BOSS, JEW_LIFE, 0); CHECK(ItemRequiredLevel(&ring) == 1);
    Item wing = ItemMake(CAT_WINGS, TIER_LEGENDARY, 0, 0);  CHECK(ItemRequiredLevel(&wing) == 1);
    Item pot  = ItemMake(CAT_POTION, TIER_BOSS, POT_MANA, 0); CHECK(ItemRequiredLevel(&pot) == 1);

    /* Level 19 -> 21 Sprung */
    Item s = ItemMake(CAT_WEAPON, TIER_NORMAL, 0, 0); s.value = 19;
    CHECK(ItemLevelUp(&s, 0) == 21);
    s.value = 19; CHECK(ItemLevelUp(&s, 99) == 20);
    CHECK(!ItemCanLevel(&s));
    s.value = 21; CHECK(!ItemCanLevel(&s));
    s.value = 5; CHECK(ItemLevelUp(&s, 0) == 6);

    /* Halskette = 2 Ringe */
    Item rg = ItemMake(CAT_RING, TIER_RARE, JEW_WARRIOR, 0), nk = ItemMake(CAT_NECKLACE, TIER_RARE, JEW_WARRIOR, 0);
    ItemStats a, b, c; memset(&a,0,sizeof a); memset(&b,0,sizeof b); memset(&c,0,sizeof c);
    ItemAddStats(&a, &rg); ItemAddStats(&b, &rg); ItemAddStats(&b, &rg); ItemAddStats(&c, &nk);
    CHECK(fabs(b.attackPct - c.attackPct) < 1e-9 && fabs(b.critChance - c.critChance) < 1e-9);

    /* Flügel 10% .. 300% */
    CHECK(WingsSpeedPct(TIER_NORMAL) == 10.0 && WingsSpeedPct(TIER_LEGENDARY) == 300.0);

    /* Rezepte (craft.dat) */
    CHECK(CraftRecipeCount > 60);
    { int nw = 0, no = 0, na = 0, nm = 0, ns = 0, nj = 0;
      for (int i = 0; i < CraftRecipeCount; i++) {
          const CraftRecipe *cr = &CraftRecipes[i];
          Item out = CraftOutput(cr, 0); CHECK(!ItemIsEmpty(&out) && !ItemIsUnknown(&out));
          Recipe r; CraftRecipeToRecipe(cr, &r); CHECK(r.matCount == 1 && r.mats[0].value == cr->inAmount);
          switch (cr->group) { case CG_WEAPON: nw++; break; case CG_OFFHAND: no++; break; case CG_ARMOR: na++; break;
                               case CG_MATERIAL: nm++; break; case CG_STONE: ns++; break; case CG_JSTONE: nj++; break; }
      }
      CHECK(nw == 22 && na == 22 && no == 5 && nm == 3 && ns == 15 && nj == 12); }
    { Item o = CraftOutput(&CraftRecipes[0], CLASS_Mage); CHECK(!strcmp(o.id, "staff_normal_1")); }
    /* Zerlegen */
    { DisassemblyResult dr; Item st = ItemMakeStack(CAT_STONE, 0, 0, 5);
      CHECK(!ItemDisassemble(&st, &dr));
      Item sw = ItemMake(CAT_WEAPON, TIER_NORMAL, 0, 0); CHECK(ItemDisassemble(&sw, &dr) && dr.matKind == MAT_IRON && dr.matAmount == 1 && dr.gold == 1000 && dr.stones == 1);
      sw.value = 4; CHECK(ItemDisassemble(&sw, &dr) && dr.stones == 4 + 1);   /* 4 Stufen mit 100 % */
      Item bw2 = ItemMake(CAT_WEAPON, TIER_BOSS, 0, 0); CHECK(ItemDisassemble(&bw2, &dr) && dr.matKind == MAT_MITHRIL && dr.matAmount == 50 && dr.gold == 1e7);
      Item lw = ItemMake(CAT_WINGS, TIER_LEGENDARY, 0, 0); CHECK(ItemDisassemble(&lw, &dr) && dr.matAmount == 250 && dr.stones == 0);
      Item bg = ItemMake(CAT_BAG, TIER_RARE, 0, 0); CHECK(ItemDisassemble(&bg, &dr) && dr.matKind == MAT_PLATINUM && dr.stones == 0); }
    { Item ch = ChestLoot(TIER_LEGENDARY, 100); (void)ch; }

    /* Wachstum: Waffen-Stärke monoton in Level und Slot (je Tier) */
    for (int slot = 0; slot < 24; slot++) for (int l = 1; l <= 21; l++) CHECK(TableStrength(slot, l) >= TableStrength(slot, l-1));
    /* Monster wachsen logarithmisch */
    CHECK(MonsterBaseHP(100) > 1e6 * 5 && MonsterBaseHP(1) < 100);
    CHECK(HeroSlotsForPlayerLevel(1) == 1 && HeroSlotsForPlayerLevel(5) == 4 && HeroSlotsForPlayerLevel(100) == 16);

    /* Item-Strings */
    CHECK(sizeof(Item) == 34);
    { Item k = ItemMake(CAT_WEAPON, TIER_NORMAL, CLASS_Knight, 6); CHECK(!strcmp(k.id, "sword_normal_25")); CHECK(ICAT(&k) == CAT_WEAPON && IIDX(&k) == 6); }
    { Item k = ItemMake(CAT_RING, TIER_RARE, JEW_LIFE, 0); CHECK(!strcmp(k.id, "ring_life_rare")); }
    { Item k = ItemMakeStack(CAT_SCROLL, 0, SCR_LUCK, 3); CHECK(!strcmp(k.id, "scroll_luck") && k.value == 3 && ItemIsStackable(&k)); }
    { Item k = ItemMakeStack(CAT_STONE, TIER_MAGIC, STONE_ARMOR, 5); CHECK(!strcmp(k.id, "stone_armor_magic")); }
    { Item k; memset(&k, 0, sizeof k); ItemSetId(&k, "bogus_item"); CHECK(ItemIsUnknown(&k) && ICAT(&k) == CAT_NONE); }
    /* Verstärkung: Stein-Art je Kategorie, Erfolgschancen aus der Konfiguration */
    { Item k = ItemMake(CAT_OFFHAND, TIER_NORMAL, 0, 0); CHECK(ItemStoneKind(&k) == STONE_WEAPON);
      Item h = ItemMake(CAT_HELM, TIER_NORMAL, 0, 0); CHECK(ItemStoneKind(&h) == STONE_ARMOR);
      Item r2 = ItemMake(CAT_NECKLACE, TIER_NORMAL, 0, 0); CHECK(ItemStoneKind(&r2) == STONE_JEWELRY);
      Item bg = ItemMake(CAT_BAG, TIER_NORMAL, 0, 0); CHECK(ItemStoneKind(&bg) < 0 && !ItemCanLevel(&bg));
      k.value = 3; CHECK(ItemUpgradeChance(&k) == 100); k.value = 9; CHECK(ItemUpgradeChance(&k) == 50); k.value = 19; CHECK(ItemUpgradeChance(&k) == 3); }

    /* Kisten-Loot: Tier bleibt erhalten, Mindestlevel wird respektiert */
    srand(1);
    int items = 0, mats = 0;
    for (int i = 0; i < 20000; i++) {
        Item it = ChestLoot(TIER_RARE, 45);
        CHECK(ITIER(&it) == TIER_RARE);
        if (ICAT(&it) == CAT_MATERIAL) mats++; else items++;
        if (ICAT(&it) == CAT_WEAPON || (ICAT(&it) >= CAT_HELM && ICAT(&it) <= CAT_BOOTS)) CHECK(ItemRequiredLevel(&it) <= 45);
    }
    printf("Kisten: %d Items, %d Materialien (Items seltener: %s)\n", items, mats, items < mats ? "ja" : "NEIN");
    CHECK(items < mats);

    /* Ausgabe der Kurven zur Sichtprüfung */
    char b1[32], b2[32], b3[32];
    for (int l = 1; l <= 100; l += (l == 1 ? 9 : 10)) {
        FormatNumber(MonsterBaseHP(l), b1, 32); FormatNumber(MonsterBaseAttack(l), b2, 32);
        FormatNumber(HeroBaseHP(CLASS_Knight, l), b3, 32);
        printf("Map/Lv %3d: Monster-HP %8s  ATK %8s | Ritter-HP %8s\n", l, b1, b2, b3);
    }
    printf(fails ? "%d FEHLER\n" : "ALLE TESTS OK\n", fails);
    return fails != 0;
}

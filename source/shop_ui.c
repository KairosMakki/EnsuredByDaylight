/* =====================================================================
   shop_ui.c -- shop transactions and small reusable UI drawing helpers
   =====================================================================
     * atHome()/igniteBuildingAt()   misc world-interaction helpers used
                                     by the property/arson side of the
                                     economy.
     * buyItem()                     the gun-shop/pharmacy purchase logic
                                     (price comes from entities.c's priced()
                                     helper, which applies the reputation-
                                     based price multiplier).
     * wrapRun()/drawWrap()          greedy word-wrap for dialogue/HUD text
                                     at a given pixel width and font size.
     * drawRepLine()                 draws the reputation bar/label used in
                                     multiple HUD/modal screens.
     * drawStar()                    draws one wanted-level star.

   These are presentation-adjacent but kept separate from render.c because
   they're reused by several different modal screens (shop, phone, map)
   rather than belonging to the main world/HUD draw pass. */
static bool atHome(void) { return pl.car < 0 && vdist(spawnPos, pl.p) < 44; }
static int nearShop(void) { for (int i = 0; i < nb; i++) if (bl[i].special == 1 || bl[i].special == 5) { if (vdist(doorOf(&bl[i]), pl.p) < 44) return i; } return -1; }
static int nearBuilding(void) { for (int i = 0; i < nb; i++) if (vdist(doorOf(&bl[i]), pl.p) < 44) return i; return -1; }
static void igniteBuildingAt(Vector2 p) {
    if (inInt) return;
    int tx = (int)(p.x / TILE), ty = (int)(p.y / TILE);
    if (tx < 0 || ty < 0 || tx >= MW || ty >= MH) return;
    int bi = bidx[ty][tx]; if (bi <= 0 || bi > nb) return;
    Building *b = &bl[bi - 1]; if (b->burnt || b->burning) return;
    b->burning = true; b->fireT = 0;
}
/* gun shop: keys 1-6 weapons/ammo, 8 armour, 9 medkit. pharmacy (shopKind 5): 1 medkit, 2 bag of three. Returns true if something was bought. */
static bool buyItem(int key) {
    int pr = 0;
    if (key == 10) { pr = priced(50); if (pl.money < pr) { pushMsg("Not enough cash."); return false; } pl.money -= pr; pl.molotovs++; sfxUI(SFX_CASH, 0.8f); return true; }
    if (key == 11) { pr = priced(100); if (pl.money < pr) { pushMsg("Not enough cash."); return false; } pl.money -= pr; pl.grenades++; sfxUI(SFX_CASH, 0.8f); return true; }
    if (key == 12) { pr = priced(40); if (pl.money < pr) { pushMsg("Not enough cash."); return false; } pl.money -= pr; pl.smokeBombs++; sfxUI(SFX_CASH, 0.8f); return true; }
    if (shopKind == 5) {
        if (key == 1) pr = priced(120); else if (key == 2) pr = priced(300); else return false;
        if (pl.money < pr) { pushMsg("Not enough cash."); return false; }
        pl.money -= pr; pl.medkits += (key == 1 ? 1 : 3); sfxUI(SFX_CASH, 0.8f); return true;
    }
    if (key >= 1 && key < NW) { pr = priced(pl.own[key] ? W[key].ammoP : W[key].price); if (pl.money < pr) { pushMsg("Not enough cash."); return false; } pl.money -= pr; pl.own[key] = true; pl.ammo[key] += (int)(W[key].ammoN * (pl.extMag[key] ? 1.5f : 1.f)); sfxUI(SFX_CASH, 0.8f); return true; }
    if (key == 8) pr = priced(300); else if (key == 9) pr = priced(120); else return false;
    if (pl.money < pr) { pushMsg("Not enough cash."); return false; }
    pl.money -= pr; if (key == 8) pl.armor = 100; else pl.medkits++; sfxUI(SFX_CASH, 0.8f); return true;
}
/* ---- weapon attachments ---------------------------------------------
   Bought for the currently-equipped weapon (pl.wep); bullet weapons only
   (fists/arson/RPG have nothing to mount one on). which: 0 extended mag
   (+50% ammo per restock from here on), 1 suppressor (quieter, less heat,
   a little less damage), 2 sight/laser (tighter spread). Each weapon
   tracks its own attachments independently. */
static bool attachAvailable(int w) { return w > 0 && w < NW && W[w].kind == 0; }
static bool buyAttachment(int which) {
    int w = pl.wep; if (!attachAvailable(w) || !pl.own[w]) { pushMsg("Equip an owned firearm first."); return false; }
    bool *flag = which == 0 ? &pl.extMag[w] : which == 1 ? &pl.suppr[w] : &pl.sight[w];
    if (*flag) { pushMsg("Already fitted."); return false; }
    int base = W[w].price; int pr = priced(which == 0 ? base / 4 + 60 : which == 1 ? base / 3 + 120 : base / 3 + 150);
    if (pl.money < pr) { pushMsg("Not enough cash."); return false; }
    pl.money -= pr; *flag = true; sfxUI(SFX_CASH, 0.8f);
    pushMsgf("%s fitted to the %s.", which == 0 ? "Extended mag" : which == 1 ? "Suppressor" : "Laser sight", W[w].name);
    return true;
}
static int wrapRun(const char *t, int x, int y, int maxw, int fs, Color c, bool draw) {
    char line[400]; line[0] = 0; int ll = 0, yy = y, lines = 0; const char *p = t; char word[64], test[400];
    while (*p) {
        int wl = 0; while (*p && *p != ' ' && wl < 62) word[wl++] = *p++; word[wl] = 0; while (*p == ' ') p++;
        snprintf(test, sizeof test, "%s%s%s", line, ll ? " " : "", word);
        if (MeasureText(test, fs) > maxw && ll) { if (draw) DrawText(line, x, yy, fs, c); yy += fs + 4; lines++; snprintf(line, sizeof line, "%s", word); } else snprintf(line, sizeof line, "%s", test);
        ll = 1;
    }
    if (ll) { if (draw) DrawText(line, x, yy, fs, c); lines++; }
    return lines;
}
static void drawRepLine(int x, int y) {
    char b[120]; int pp = repPricePct();
    if (pp == 0) snprintf(b, sizeof b, "Standing: %s  -  standard prices", repTier());
    else snprintf(b, sizeof b, "Standing: %s  -  prices %+d%% for your reputation", repTier(), pp);
    DrawText(b, x, y, 15, repCol());
}
static void drawWrap(const char *t, int x, int y, int maxw, int fs, Color c) {
    char line[400]; line[0] = 0; int ll = 0, yy = y; const char *p = t; char word[64], test[400];
    while (*p) {
        int wl = 0; while (*p && *p != ' ' && wl < 62) word[wl++] = *p++; word[wl] = 0; while (*p == ' ') p++;
        snprintf(test, sizeof test, "%s%s%s", line, ll ? " " : "", word);
        if (MeasureText(test, fs) > maxw && ll) { DrawText(line, x, yy, fs, c); yy += fs + 4; snprintf(line, sizeof line, "%s", word); } else snprintf(line, sizeof line, "%s", test);
        ll = 1;
    }
    if (ll) DrawText(line, x, yy, fs, c);
}
static void triFill(Vector2 a, Vector2 b, Vector2 c, Color col) { DrawTriangle(a, b, c, col); DrawTriangle(a, c, b, col); }
static void drawStar(Vector2 c, float r, Color col) {
    Vector2 p[10]; for (int i = 0; i < 10; i++) { float a = -PI_F / 2 + i * PI_F / 5, rr = (i & 1) ? r * 0.42f : r; p[i] = V(c.x + cosf(a) * rr, c.y + sinf(a) * rr); }
    for (int i = 0; i < 10; i++) triFill(c, p[i], p[(i + 1) % 10], col);
}


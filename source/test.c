#ifdef EBD_TEST
/* =====================================================================
   test.c -- automated smoke test (build with -DEBD_TEST)
   =====================================================================
   Compiled in only when EBD_TEST is defined (see docs/TESTING.md). Two
   independent pieces:

     * testLogic()   a set of in-process assertions (via the CHECK() macro
                      defined alongside it) on pure game-logic functions:
                      reputation clamping/tiers, rep-gated dialogue length,
                      gang-kill reputation farming cap, etc. Prints
                      PASS/FAIL to stdout and keeps a running failure
                      count (`tfail`); never aborts, so the whole suite
                      always runs.
     * testStep()    called once per frame from main()'s loop. Drives a
                      scripted "tour" through the game by frame number
                      (`tfr`): teleports the player, forces weather/time-
                      of-day/reputation/wanted-level states, triggers
                      missions/heists/cutscenes, and calls raylib's
                      TakeScreenshot() at specific frames to produce the
                      numbered *.png reference screenshots. Ends by
                      setting `st = ST_END` and printing a final summary.

   This file exists purely for regression testing/CI and headless
   verification (see docs/TESTING.md for how to run it) -- it is not
   compiled into normal release builds. */
static int tfr = 0, tfail = 0;
#define CHECK(c, ...) do { if (c) printf("ok:   "); else { tfail++; printf("FAIL: "); } printf(__VA_ARGS__); printf("\n"); } while (0)
static void tp(Vector2 p) { pl.p = p; cam.target = p; }
static int firstSpecial(int sp) { for (int i = 0; i < nb; i++) if (bl[i].special == sp) return i; return -1; }
static int countMissionPeds(void) { int n = 0; for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && !peds[i].dead) n++; return n; }
static void testLogic(void) {
    float savedRep = rep; int savedMoney = pl.money;
    const float rv[5] = { -100, -50, 0, 50, 100 };
    printf("---- price / pay curves\n");
    int last = 1 << 30;
    for (int i = 0; i < 5; i++) { rep = rv[i]; printf("rep %4.0f  tier=%-13s priceMul=%.3f  gun $%d  armor $%d  medkit $%d  taxi20 $%d  payMul=%.3f ($1800 job -> $%d)\n", rep, repTier(), priceMul(), priced(1600), priced(300), priced(120), priced(20), rewardMul(), (int)floorf(1800 * rewardMul() + .5f)); CHECK(priced(1600) <= last, "price falls (or holds) as rep rises"); last = priced(1600); }
    rep = -100; CHECK(priced(1000) == 1250, "menace pays +25%% (got %d)", priced(1000)); rep = 100; CHECK(priced(1000) == 750, "trusted pays -25%% (got %d)", priced(1000)); rep = 0; CHECK(priced(1000) == 1000, "neutral is list price");
    rep = 100; CHECK(floorf(1000 * rewardMul() + .5f) == 1300, "trusted job pay +30%%"); rep = -100; CHECK(floorf(1000 * rewardMul() + .5f) == 700, "menace job pay -30%%");
    printf("---- purchases charge the displayed price\n");
    for (int i = 0; i < 5; i++) {
        rep = rv[i];
        shopKind = 1; pl.money = 10000; pl.own[2] = false; bool ok = buyItem(2); CHECK(ok && pl.money == 10000 - priced(450) && pl.own[2], "rep %.0f: SMG costs $%d (paid $%d)", rep, priced(450), 10000 - pl.money);
        pl.money = 10000; int am = pl.ammo[2]; ok = buyItem(2); CHECK(ok && pl.money == 10000 - priced(90) && pl.ammo[2] == am + W[2].ammoN, "rep %.0f: SMG ammo costs $%d", rep, priced(90));
        pl.money = 10000; pl.armor = 0; ok = buyItem(8); CHECK(ok && pl.armor == 100 && pl.money == 10000 - priced(300), "rep %.0f: armor $%d", rep, priced(300));
        shopKind = 5; pl.money = 10000; int mk = pl.medkits; ok = buyItem(1); CHECK(ok && pl.medkits == mk + 1 && pl.money == 10000 - priced(120), "rep %.0f: pharmacy medkit $%d", rep, priced(120));
        pl.money = 10000; mk = pl.medkits; ok = buyItem(2); CHECK(ok && pl.medkits == mk + 3 && pl.money == 10000 - priced(300), "rep %.0f: med bag $%d", rep, priced(300));
    }
    rep = -100; shopKind = 1; pl.money = priced(120) - 1; int m0 = pl.money; CHECK(!buyItem(9) && pl.money == m0, "one dollar short buys nothing and charges nothing");
    pl.money = priced(120); CHECK(buyItem(9) && pl.money == 0, "exact cash works");
    printf("---- job pay uses reputation\n");
    for (int i = 0; i < 3; i++) {
        float r0 = (float)(i == 0 ? -100 : i == 1 ? 0 : 100); rep = r0; chap = 0; mstate = 1; stage = 0; pl.money = 0; int want = (int)floorf(ms[0].reward * rewardMul() + .5f);
        finishMission(); CHECK(pl.money == want, "rep %.0f: mission 1 reward base $%d -> paid $%d (expected $%d)", r0, ms[0].reward, pl.money, want);
        CHECK(fabsf(rep - clampf(r0 + 8, -100, 100)) < .01f, "rep %.0f: completing a job adds up to +8 rep (now %.0f)", r0, rep);
        chap = 0; mstate = 0; modal = MO_NONE; mqn = 0; clearMissionEnts();
    }
    printf("---- jobs get harder or easier\n");
    int ci = -1, cj = -1; for (int i = 0; i < NCH && ci < 0; i++) for (int j = 0; j < ms[i].ns; j++) if (ms[i].s[j].type == S_KILL && ms[i].s[j].guards >= 2) { ci = i; cj = j; break; }
    if (ci >= 0) {
        int base = ms[ci].s[cj].guards; int hasT = ms[ci].s[cj].count ? 1 : 0; printf("using mission %d stage %d (base guards %d, named target %d)\n", ci + 1, cj + 1, base, hasT);
        for (int i = 0; i < 3; i++) {
            float r0 = (float)(i == 0 ? -100 : i == 1 ? 0 : 100); rep = r0; chap = ci; stage = cj; mstate = 1; clearMissionEnts(); tp(ms[ci].s[cj].pos); mqn = 0;
            startStage(); int g = countMissionPeds() - hasT; int want = base + repGuards(); if (want < 1) want = 1;
            CHECK(g == want, "rep %.0f: %d guards spawned (expected %d from base %d)", r0, g, want, base);
            clearMissionEnts();
        }
        chap = 0; mstate = 0; stage = 0;
    } else printf("(no kill stage with 2+ guards found)\n");
    rep = 0; CHECK(repGuards() == 0, "neutral rep: no guard change"); rep = -30; CHECK(repGuards() == 1, "shady: +1 guard"); rep = -60; CHECK(repGuards() == 2, "notorious: +2 guards"); rep = 60; CHECK(repGuards() == -1, "respected: -1 guard");
    printf("---- reputation events\n");
    Vector2 near = V(pl.p.x + 40, pl.p.y); rep = 0; int pi = spawnPed(near, P_CIV);
    if (pi >= 0) { peds[pi].hostile = false; killPed(pi, true); CHECK(fabsf(rep + 3.f) < .01f, "killing a civilian: rep %.1f (expected -3)", rep); }
    rep = 0; pi = spawnPed(near, P_CIV); if (pi >= 0) { peds[pi].hostile = true; killPed(pi, true); CHECK(fabsf(rep) < .01f, "killing a civilian who attacked you: no penalty (rep %.1f)", rep); }
    rep = 0; pi = spawnPed(near, P_COP); if (pi >= 0) { killPed(pi, true); CHECK(fabsf(rep + 2.5f) < .01f, "killing a cop: rep %.1f (expected -2.5)", rep); }
    rep = 0; pi = spawnPed(near, P_GANG); if (pi >= 0) { peds[pi].mission = false; killPed(pi, true); CHECK(fabsf(rep - 0.4f) < .01f, "killing a street gangster: rep %.2f (expected +0.4)", rep); }
    rep = 24.8f; pi = spawnPed(near, P_GANG); if (pi >= 0) { peds[pi].mission = false; killPed(pi, true); CHECK(rep <= 25.001f, "gang-kill rep is capped at +25 so it can't be farmed (rep %.2f)", rep); }
    rep = 30; pi = spawnPed(near, P_GANG); if (pi >= 0) { peds[pi].mission = false; killPed(pi, true); CHECK(fabsf(rep - 30.f) < .01f, "no gang-kill rep once above the cap"); }
    rep = 100; addRep(50); CHECK(rep == 100.f, "rep clamps at +100"); rep = -100; addRep(-50); CHECK(rep == -100.f, "rep clamps at -100");
    printf("---- dialogue\n");
    for (int i = 0; i < 3; i++) { rep = (float)(i == 0 ? -100 : i == 1 ? 0 : 100); chap = 0; openOffer(); CHECK(dn > 0 && dn <= 12, "rep %.0f: offer has %d lines (max 12)", rep, dn); printf("      first: %.110s\n      last : %.110s\n", dl[0], dl[dn - 1]); modal = MO_NONE; }
    for (int t = 0; t < 7; t++) { rep = t == 0 ? -100.f : t == 1 ? -50.f : t == 2 ? -20.f : t == 3 ? 0.f : t == 4 ? 20.f : t == 5 ? 50.f : 100.f; CHECK(repTierOf(rep) == t, "rep %.0f -> tier '%s'", rep, repTier()); }
    rep = savedRep; pl.money = savedMoney; chap = 0; mstate = 0; modal = MO_NONE; mqn = 0; shopKind = 1; repFlashT = 0; repFlashD = 0; repTierLast = repTierOf(rep);
    printf("==== logic: %d failure(s)\n", tfail); fflush(stdout);
}
static void testStep(void) {
    int f = ++tfr; Vector2 home = spawnPos;
    if (f == 1) { pl.money = 300; }
    if (f == 2) { testLogic(); }
    if (f == 3) TakeScreenshot("01_intro_dialog.png");
    if (f == 5) { modal = MO_NONE; dn = di = 0; gtime = 12; wx = 0; rep = 0; repTierLast = 3; mqn = 0; hintT = 25; tp(home); }
    if (f == 14) TakeScreenshot("02_day_home.png");
    if (f == 15) wx = 1; if (f == 24) TakeScreenshot("03_rain.png");
    if (f == 25) wx = 2; if (f == 32) TakeScreenshot("04_fog.png");
    if (f == 33) { wx = 0; gtime = 22.5f; } if (f == 42) TakeScreenshot("05_night.png");
    if (f == 43) { int bi = -1; float bd = 1e9f; for (int i = 0; i < nb; i++) if (bl[i].special != 4) { float d = vdist(V((bl[i].x + bl[i].w * .5f) * TILE, (bl[i].y + bl[i].h * .5f) * TILE), pl.p); if (d < bd) { bd = d; bi = i; } } if (bi >= 0) bl[bi].burning = true; gtime = 23.f; }
    if (f == 140) TakeScreenshot("06_night_fire.png");
    if (f == 141) { for (int i = 0; i < nb; i++) if (bl[i].burning) { bl[i].burning = false; bl[i].burnt = true; } gtime = 13.f; }
    if (f == 150) TakeScreenshot("07_burnt_building.png");
    if (f == 151) { rep = -100; repTierLast = 0; mqn = 0; } if (f == 158) TakeScreenshot("08_hud_menace.png");
    if (f == 159) { rep = -20; repTierLast = 2; } if (f == 166) TakeScreenshot("09_hud_shady.png");
    if (f == 167) { rep = 32; repTierLast = 4; mqn = 0; addRep(8.f); } if (f == 170) TakeScreenshot("10_hud_rep_gain_popup.png");
    if (f == 171) { rep = -10; repTierLast = 3; mqn = 0; addRep(-6.f); } if (f == 174) TakeScreenshot("11_hud_rep_loss_popup.png");
    if (f == 175) { rep = 100; repTierLast = 6; mqn = 0; repFlashT = 0; } if (f == 182) TakeScreenshot("12_hud_trusted.png");
    if (f == 183) { int g = firstSpecial(1); tp(doorOf(&bl[g])); pl.money = 5000; shopKind = 1; modal = MO_SHOP; rep = -100; } if (f == 190) TakeScreenshot("13_gunshop_menace.png");
    if (f == 191) rep = 0; if (f == 198) TakeScreenshot("14_gunshop_neutral.png");
    if (f == 199) rep = 100; if (f == 206) TakeScreenshot("15_gunshop_trusted.png");
    if (f == 207) { int g = firstSpecial(5); if (g >= 0) tp(doorOf(&bl[g])); shopKind = 5; modal = MO_SHOP; rep = 60; } if (f == 214) TakeScreenshot("16_pharmacy_respected.png");
    if (f == 215) rep = -60; if (f == 222) TakeScreenshot("17_pharmacy_notorious.png");
    if (f == 223) { modal = MO_PHONE; rep = -60; } if (f == 230) TakeScreenshot("18_phone.png");
    if (f == 231) { modal = MO_MAP; wpSet = true; wp = V(MW * TILE * .4f, MH * TILE * .4f); } if (f == 238) TakeScreenshot("19_map.png");
    if (f == 239) { modal = MO_NONE; tp(ms[0].gpos); rep = -80; openOffer(); } if (f == 246) TakeScreenshot("20_offer_menace.png");
    if (f == 247) { modal = MO_NONE; rep = 80; openOffer(); } if (f == 254) TakeScreenshot("21_offer_trusted.png");
    if (f == 255) { modal = MO_NONE; rep = 20; mqn = 0; hintT = 0; tp(ms[0].gpos); startMission(); } if (f == 264) TakeScreenshot("22_mission_active_hud.png");
    if (f == 265) { failMission("test"); mqn = 0; }
    if (f == 266) { int ci = -1, cj = -1; for (int i = 0; i < NCH && ci < 0; i++) for (int j = 0; j < ms[i].ns; j++) if (ms[i].s[j].type == S_KILL && ms[i].s[j].guards >= 2) { ci = i; cj = j; break; } if (ci >= 0) { rep = -70; chap = ci; stage = cj; mstate = 1; mqn = 0; tp(ms[ci].s[cj].pos); startStage(); } }
    if (f == 278) TakeScreenshot("23_kill_stage_notorious.png");
    if (f == 279) { clearMissionEnts(); chap = 0; mstate = 0; stage = 0; mqn = 0; rep = 0; tp(home); }
    if (f == 283) { Vector2 rp; int d; if (nearRoad(pl.p, &rp, &d)) { int ci = spawnCar(rp, d, 0, 0); if (ci >= 0) { cars[ci].mode = 2; cars[ci].driver = 0; cars[ci].speed = 0; cars[ci].v = V(0, 0); cars[ci].col = (Color){ 190, 60, 50, 255 }; } } }
    if (f == 285) { int c = nearestCar(900); CHECK(c >= 0, "a car is available to enter"); if (c >= 0) { tp(cars[c].p); enterCar(); CHECK(pl.car >= 0, "player entered the car"); } }
    if (f == 600 || f == 312) { CHECK(f == 600 || pl.car >= 0, "player is still in the car at speed test"); }
    if (f == 295) TakeScreenshot("24_in_car.png");
    if (f >= 296 && f <= 310 && pl.car >= 0) { Car *c = &cars[pl.car]; c->speed = 380; c->v = vmul(vang(c->ang), 380); }
    if (f == 312) TakeScreenshot("25_car_speed.png");
    if (f == 313 && pl.car >= 0) exitCar();
    if (f == 316) { pl.heat = 11; mqn = 0; }
    if (f == 620) TakeScreenshot("26_police_5star.png");
    if (f >= 621 && f <= 626) { wheelOn = true; wheelBuild(); } if (f == 626) TakeScreenshot("27_weapon_wheel.png");
    if (f == 627) { wheelOn = false; pl.heat = 0; }
    if (f == 630) { pl.armor = 80; pl.medkits = 3; pl.healT = .7f; mqn = 0; pushMsg("A long message to make sure the box grows with its text instead of spilling out of it: Lieutenant Hale says the case is closed and the sirens can finally stop for the night."); pushMsg("Second message queued."); }
    if (f == 640) TakeScreenshot("28_long_message_queue.png");
    if (f == 641) { mqn = 0; hurtPlayer(9999); }
    if (f == 700) TakeScreenshot("29_wasted.png");
    if (f == 760) { SetWindowSize(1024, 600); }
    if (f == 770) { TakeScreenshot("30_window_1024x600.png"); SetWindowSize(1920, 1080); }
    if (f == 785) { TakeScreenshot("31_window_1920x1080.png"); SetWindowSize(1280, 720); }
    if (f == 800) { printf("==== tour finished, %d logic failure(s)\n", tfail); fflush(stdout); st = ST_END; }
}
#endif


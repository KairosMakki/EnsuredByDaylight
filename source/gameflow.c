/* =====================================================================
   gameflow.c -- top-level game state, the cheat menu, the title screen
   =====================================================================
     * startGame()/loadGame()         new game vs. continue: seeds the RNG
                                      (world_seed), regenerates the world
                                      (world.c's genWorld), rebuilds the
                                      story (missions.c's buildStory), or
                                      restores a save (missions.c's
                                      readSave).
     * updateGame()                   the single per-frame dispatcher while
                                      `st == ST_PLAY`: input routing by
                                      active modal, player/car/ped/bullet
                                      updates, cop escalation, mission/
                                      side-job ticking, camera follow.
     * gangsAndEvents()               ambient crime events (drive-bys,
                                      random gang activity) independent of
                                      the main story.
     * updateCamera()                 camera follow/zoom.
     * drawDark()                     day/night darkness overlay (see
                                      math_util.c's shade-adjacent timing
                                      in entities.c's gtime).
     * drawTitle()                    the title screen, including the seed
                                      picker (Left/Right/R) and the 'C'
                                      character-appearance customiser.

   Cheat menu (unlocked by the key sequence in entities.c's `cheatSeq`,
   4-5-6-2):
     * cheatApply()/cheatTeleportToMission()   applies the selected cheat
                                                row (money/armor/medkits/
                                                heal/clear wanted/all
                                                weapons/max or reset rep,
                                                or an instant-teleport to
                                                any heist/mission).

   Depends on nearly everything; this is the file that ties subsystems
   together frame-to-frame. */
/* ------------------------------------------------------------ cheat menu
   Hidden debug menu: press 4, 5, 6, 2 in a row during play to open it. */
static void cheatTeleportToMission(int m) {
    if (sjActiveI >= 0) sjFail("skipped by cheat");
    if (hPhase) { heistRemoveVan(); clearHeistEnts(); inInt = false; hPhase = 0; hObj = 0; hCrack = 0; }
    clearMissionEnts();
    if (pl.car >= 0) { cars[pl.car].driver = 0; cars[pl.car].mode = 2; pl.car = -1; }
    chap = m; mstate = 0; stage = 0; wpSet = false;
    pl.heat = 0; pl.unseen = 0; pl.hp = 100; pl.healT = 0;
    pl.p = ms[m].gpos; cam.target = pl.p;
    pushMsgf("Cheat: moved to mission %d, %s. Talk to %s.", m + 1, ms[m].title, ms[m].giver);
}
static void cheatApply(int row) {
    if (row >= CHEAT_FIXED) { cheatTeleportToMission(cheatMis[row - CHEAT_FIXED]); modal = MO_NONE; return; }
    if (row >= CHEAT_ACTS) {
        int hi = (row - CHEAT_ACTS) / 2; bool start = (row - CHEAT_ACTS) % 2;
        if (hPhase || mstate) { pushMsg("Cheat: finish the current job first."); return; }
        hIdx = hi;
        if (start) {
            if (pl.money < HEIST_GATE) pl.money = HEIST_GATE;
            if (pl.armor <= 0) pl.armor = 100;
            heistStart(); modal = MO_NONE; return;
        }
        hContactB = pickB(D_RES, 3);
        pushMsgf("Cheat: %s is on the map (red marker). Talk to %s there.", HD[hi].name, HD[hi].giver);
        modal = MO_NONE; return;
    }
    switch (row) {
    case 0: pl.money += 10000; pushMsg("Cheat: +$10,000."); break;
    case 1: pl.armor = 100; pushMsg("Cheat: full armor."); break;
    case 2: pl.medkits += 5; pushMsg("Cheat: 5 medkits added."); break;
    case 3: pl.hp = 100; pl.healT = 0; pushMsg("Cheat: health restored."); break;
    case 4: pl.heat = 0; pl.unseen = 0; pushMsg("Cheat: wanted level cleared."); break;
    case 5: for (int k = 0; k < NW; k++) { pl.own[k] = true; pl.ammo[k] = 999; } pushMsg("Cheat: all weapons, 999 ammo."); break;
    case 6: rep = 100; repTierLast = repTierOf(rep); pushMsg("Cheat: reputation maxed."); break;
    case 7: rep = 0; repTierLast = repTierOf(rep); pushMsg("Cheat: reputation reset."); break;
    }
}

static void startGame(uint32_t seed) {
    inGetos = pendingGetos; pendingGetos = false; finalDeath = false;   /* a normal start is always Tigrisidas */
    memset(cars, 0, sizeof cars); memset(peds, 0, sizeof peds); memset(bul, 0, sizeof bul); memset(par, 0, sizeof par); memset(pk, 0, sizeof pk); memset(fz, 0, sizeof fz);
    genWorld(seed); buildStory(); audioSeedMusic(seed);
    int sb = -1; for (int i = 0; i < nb; i++) if (bl[i].special == 4) sb = i; if (sb < 0) sb = hqB;
    spawnPos = doorOf(&bl[sb]); memset(&pl, 0, sizeof pl); pl.p = spawnPos; pl.hp = 100; pl.car = -1; pl.money = 300; pl.wep = 1; pl.medkits = 1; pl.own[0] = pl.own[1] = true; pl.ammo[1] = 60;
    rep = 0; repFlashT = 0; repFlashD = 0; repTierLast = 3; chap = 0; mstate = 0; stage = 0; mcar = -1; mqn = 0; wheelOn = false; wpSet = false; taxiI = -1; fKeep = 0; fPress = 0; kDone = pDone = 0; stash = 0; houseNote[0] = 0; heli.on = false; heliT = 6; blockT = 8; spikeT = 15; memset(spk, 0, sizeof spk); wx = 0; blackT = 0; gtime = 8.0f; playT = 0; hintT = 25; deadFade = 0; modal = MO_NONE;
    sjActiveI = -1; sjPhase = 0; sjCar = -1; sjProg = 0; for (int i = 0; i < NSJ; i++) sjSpawn(i); heistReset();
    Vector2 rp; int d; if (nearRoad(spawnPos, &rp, &d)) { int ci = spawnCar(rp, d, 0, 2); if (ci >= 0) { cars[ci].col = (Color){ 190, 60, 50, 255 }; cars[ci].mode = 2; cars[ci].driver = 0; } }
    /* warm-up population */
    int crowd = inGetos ? 70 : 30;   /* Little Getos is busier than Tigrisidas */
    for (int i = 0; i < crowd; i++) { float a = rf(0, 6.28f), r = rf(100, 800); Vector2 p = vadd(spawnPos, vmul(vang(a), r)); int tx = (int)(p.x / TILE), ty = (int)(p.y / TILE); if (tileAt(tx, ty) == T_SIDE) spawnPed(V((tx + .5f) * TILE, (ty + .5f) * TILE), P_CIV); }
    for (int i = 0; i < 14; i++) { float a = rf(0, 6.28f), r = rf(200, 900); Vector2 p = vadd(spawnPos, vmul(vang(a), r)), sp; int dd; if (laneSpot((int)(p.x / TILE), (int)(p.y / TILE), (int)rnd(), &sp, &dd)) { bool ok = true; for (int k = 0; k < MAXCAR; k++) if (cars[k].on && vdist(cars[k].p, sp) < 80) ok = false; if (ok) { int ci = spawnCar(sp, dd, ri(0, 3) == 0 ? 4 : 0, 0); if (ci >= 0) cars[ci].mode = 0; } } }
    cam.target = pl.p; cam.zoom = 1; cam.rotation = 0;
    char b[4][240]; int n = 0;
    sayl(b, &n, "Narrator", "%s", PITCH);
    sayl(b, &n, "Narrator", "The company that covers it all runs out of a glass tower downtown. Its slogan is on every billboard: ENSURED BY DAYLIGHT.");
    sayl(b, &n, "Narrator", "You are %s '%s' %s, adjuster for Daylight Assurance & Indemnity. Your job is to make claims happen.", PN, PNICK, PLN);
    sayl(b, &n, "Narrator", "Walk to the glowing yellow marker. WASD to move, mouse to aim and shoot, F for cars, E to talk.");
    openDlg(b, n, 3); st = ST_PLAY;
}
static int titleSaveChap = -1;
/* start a fresh game on the saved seed, then restore the saved progress. You always wake up at the safehouse. */
static bool loadGame(void) {
    SaveData s; if (!readSave(&s)) return false;
    pendingGetos = s.getos != 0; startGame(s.seed);
    pl.money = s.money; pl.medkits = s.medkits; pl.kills = s.kills; pl.armor = clampf(s.armor, 0, 100); pl.hp = fmaxf(s.hp, 50.f); stash = s.stash;
    for (int i = 0; i < NW; i++) { pl.ammo[i] = s.ammo[i]; pl.own[i] = s.own[i] != 0; }
    pl.own[0] = true; pl.wep = (s.wep >= 0 && s.wep < NW && pl.own[s.wep]) ? s.wep : 0;
    fKeep = s.fKeep; fPress = s.fPress; kDone = s.kDone; pDone = s.pDone;
    for (int i = 0; i < nb && i < MAXB; i++) if (s.burnt[i]) bl[i].burnt = true;
    rep = clampf(s.rep, -100.f, 100.f); repTierLast = repTierOf(rep);
    chap = s.chap < 0 ? 0 : (s.chap > NCH ? NCH : s.chap); mstate = 0; stage = 0;
    if (s.gtime >= 0 && s.gtime < 48) gtime = s.gtime;
    modal = MO_NONE; mqn = 0; hintT = 8;
    pushMsg("Game loaded. You wake up at your safehouse.");
    if (chap < NCH) pushMsgf("Next: talk to %s at the glowing marker.", ms[chap].giver);
    return true;
}
/* ---- city life: gang crews hold turf and wake when you come near; weather, accidents,
   blackouts and festivals happen on their own. */
static void gangsAndEvents(float dt) {
    static const Color GCOL[3] = { { 190, 30, 40, 255 }, { 30, 150, 150, 255 }, { 220, 170, 30, 255 } };
    static const char *GNAME[3] = { "Crimson Vipers", "Teal Saints", "Gold Kings" };
    static float gangT = 4, accT = 60, wxT = 90, blackNext = 200, festT = 240, huntT = 90;
    int gangN = 0;
    for (int i = 0; i < MAXPED; i++) {
        Ped *q = &peds[i]; if (!q->on || q->dead || q->kind != P_GANG || q->mission) continue;
        gangN++; if (pl.hp > 0 && vdist(q->p, pl.p) < 230) q->wake = true;
    }
    if (HUNTED && mstate == 0 && stars() == 0 && pl.hp > 0) { /* you kept the ledger copy: Daylight sends hit squads */
        huntT -= dt;
        if (huntT <= 0) {
            huntT = 140 + rf(0, 120); int hn = 0;
            for (int i = 0; i < MAXPED; i++) if (peds[i].on && !peds[i].dead && peds[i].kind == P_HIT && !peds[i].mission) hn++;
            if (!hn) for (int t = 0; t < 30; t++) {
                Vector2 p = vadd(pl.p, vmul(vang(rf(0, 6.28f)), rf(420, 620)));
                if (tileAt((int)(p.x / TILE), (int)(p.y / TILE)) == T_SIDE && !onScreenish(p, 40)) {
                    for (int k = 0; k < 3; k++) { int pi = spawnPed(vadd(p, V(rf(-30, 30), rf(-30, 30))), P_HIT); if (pi >= 0) peds[pi].wake = true; }
                    pushMsg("White suits in the street. Daylight wants its ledger copy back."); break;
                }
            }
        }
    }
    gangT -= dt;
    if (gangT <= 0) {
        gangT = 12 + rf(0, 8);
        if (gangN < 15) {
            int g = (int)(rnd() % 3); float a = rf(0, 6.28f); Vector2 p = vadd(pl.p, vmul(vang(a), rf(500, 850)));
            if (tileAt((int)(p.x / TILE), (int)(p.y / TILE)) == T_SIDE && !onScreenish(p, 40))
                for (int k = 0; k < 3; k++) { int pi = spawnPed(vadd(p, V(rf(-30, 30), rf(-30, 30))), P_GANG); if (pi >= 0) { peds[pi].shirt = GCOL[g]; snprintf(peds[pi].name, 40, "%s", GNAME[g]); } }
        }
    }
    wxT -= dt;
    if (wxT <= 0) {
        wxT = 90 + rf(0, 150); wx = (wx + 1 + (int)(rnd() % 2)) % 3;
        pushMsg(wx == 0 ? "The sky clears up." : wx == 1 ? "Rain is rolling in. Streets are slick." : "Fog is coming off the river. Visibility is down.");
    }
    accT -= dt;
    if (accT <= 0) {
        accT = 60 + rf(0, 80);
        for (int t = 0; t < 40; t++) {
            Car *c = &cars[rnd() % MAXCAR];
            if (!c->on || c->wreck || c->kind != 0 || c->driver != 2) continue;
            float d = vdist(c->p, pl.p); if (d < 250 || d > 900) continue;
            c->wreck = true; c->wreckT = 0; c->hp = 0; c->v = V(0, 0); c->mode = 2;
            pushMsg("Crash reported nearby. Traffic is backing up."); break;
        }
    }
    if (blackT > 0) blackT -= dt;
    blackNext -= dt;
    if (blackNext <= 0) { blackNext = 200 + rf(0, 150); if (nightAmt() > .6f && blackT <= 0) { blackT = 70; pushMsg("Power cut across the east side. Streetlights are out."); } }
    festT -= dt;
    if (festT <= 0) {
        festT = 240 + rf(0, 120);
        if (nightAmt() < .3f) for (int t = 0; t < 30; t++) {
            Vector2 p = vadd(pl.p, vmul(vang(rf(0, 6.28f)), rf(400, 650)));
            if (tileAt((int)(p.x / TILE), (int)(p.y / TILE)) == T_PARK && !onScreenish(p, 40)) {
                for (int k = 0; k < 10; k++) spawnPed(vadd(p, V(rf(-40, 40), rf(-40, 40))), P_CIV);
                pushMsg("A street festival is starting in the park."); break;
            }
        }
    }
}
static void updateGame(float dt) {
    /* cheat sequence detector: drain the key queue every frame, only count while playing freely */
    { int k; while ((k = GetKeyPressed()) != 0) {
        if (modal != MO_NONE || pl.hp <= 0) { cheatPos = 0; continue; }
        if (k == cheatSeq[cheatPos]) {
            if (++cheatPos == 4) {
                cheatPos = 0; cheatMisN = 0;
                for (int i = 0; i < NCH; i++) if (ms[i].title[0]) cheatMis[cheatMisN++] = i;
                cheatSel = 0; modal = MO_CHEAT; break;
            }
        } else cheatPos = (k == cheatSeq[0]) ? 1 : 0;
    } }
    if (modal == MO_NONE || modal == MO_MAP) { if (IsKeyPressed(KEY_ESCAPE) && modal == MO_NONE) { modal = MO_PAUSE; return; } }
    if (modal == MO_CHEAT) {
        int rows = CHEAT_FIXED + cheatMisN;
        if (IsKeyPressed(KEY_DOWN)) cheatSel = (cheatSel + 1) % rows;
        if (IsKeyPressed(KEY_UP)) cheatSel = (cheatSel + rows - 1) % rows;
        if (IsKeyPressed(KEY_ESCAPE)) { modal = MO_NONE; return; }
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_E)) cheatApply(cheatSel);
        return;
    }
    if (modal == MO_PAUSE) { if (IsKeyPressed(KEY_ESCAPE)) modal = MO_NONE; if (IsKeyPressed(KEY_Q)) { modal = MO_NONE; st = ST_TITLE; } return; }
    if (modal == MO_MAP) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { Vector2 w = mapToWorld(GetMousePosition()); if (w.x >= 0 && w.y >= 0 && w.x < MW * TILE && w.y < MH * TILE) { wp = w; wpSet = true; pushMsg("Waypoint set. Call a taxi (P) and get in."); } }
        if (IsKeyPressed(KEY_M) || IsKeyPressed(KEY_ESCAPE)) modal = MO_NONE; return;
    }
    if (modal == MO_DLG) {
        if (IsKeyPressed(KEY_E) || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { di++; sfxUI(SFX_CLICK, 0.4f); if (di >= dn) { modal = MO_NONE; if (dAfter == 1) startMission(); if (dAfter == 4) cutStart(); if (dAfter == 5) modal = MO_CHOICE; if (dAfter == 6) heistStart(); if (dAfter == 7) crossroadsStart(); if (dAfter == 8) { crossOn = 2; modal = MO_CHOICE; } } }
        return;
    }
    if (modal == MO_CHOICE) {
        int pick = IsKeyPressed(KEY_ONE) ? 1 : IsKeyPressed(KEY_TWO) ? 2 : 0;
        if (pick && crossOn) {   /* the Tigrisidas crossroads, or the Little Getos get-out / stay choice */
            int k = crossOn; crossOn = 0; modal = MO_NONE;
            if (k == 1) { if (pick == 1) { endKind = 2; cutStart(); } else travelGetos(); }
            else if (pick == 1) { endKind = 3; cutStart(); }
            else { chap = CODA0; mstate = 0; if (saveGame()) pushMsg("Mike Zillmann is waiting at the marina marker."); }
            return;
        }
        if (pick) {
            if (chap == 9) { fKeep = (pick == 1); kDone = 1; addRep(pick == 1 ? 3.f : -3.f); pushMsg(fKeep ? "You kept a copy of the ledger. Daylight will come looking for it." : "The ledger burns. Nobody can ever prove what happened."); }
            else { fPress = (pick == 1); pDone = 1; addRep(pick == 1 ? 6.f : -6.f); pushMsg(fPress ? "The press has the statement. The city is on your side: cheaper prices, fewer grudges." : "Hale has the statement. His patrols look away longer: heat fades faster."); }
            modal = MO_NONE; if (saveGame()) pushMsg("Progress saved.");
        }
        return;
    }
    if (modal == MO_PHONE) {
        if (IsKeyPressed(KEY_P) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_THREE)) modal = MO_NONE;
        else if (IsKeyPressed(KEY_ONE)) callTaxi();
        else if (IsKeyPressed(KEY_TWO)) cancelTaxi();
        else if (IsKeyPressed(KEY_FOUR)) bribeCops();
        return;
    }
    if (modal == MO_SHOP) {
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_E)) { modal = MO_NONE; return; }
        if (shopKind == 5) { if (IsKeyPressed(KEY_ONE)) buyItem(1); if (IsKeyPressed(KEY_TWO)) buyItem(2); return; }
        for (int k = 1; k < NW; k++) if (IsKeyPressed(KEY_ONE + k - 1)) buyItem(k);
        if (IsKeyPressed(KEY_EIGHT)) buyItem(8);
        if (IsKeyPressed(KEY_NINE)) buyItem(9);
        if (IsKeyPressed(KEY_Z)) buyAttachment(0);
        if (IsKeyPressed(KEY_X)) buyAttachment(1);
        if (IsKeyPressed(KEY_C)) buyAttachment(2);
        return;
    }
    if (modal == MO_HOUSE) {
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_E)) { modal = MO_NONE; return; }
        if (IsKeyPressed(KEY_ONE)) {
            if (stars() > 0 || pl.heat > 0) snprintf(houseNote, sizeof houseNote, "The cops are right outside. Lose them first.");
            else {
                float h = fmodf(gtime, 24.f), add = 8.f - h; if (add <= 0.5f) add += 24.f;
                gtime += add; if (gtime >= 48) gtime -= 24;
                pl.hp = 100; pl.healT = 0; blackT = 0; wx = 0; sfxUI(SFX_DONE, 0.5f);
                snprintf(houseNote, sizeof houseNote, "You sleep until morning. Fully rested.");
            }
        } else if (IsKeyPressed(KEY_TWO)) {
            if (mstate == 1) snprintf(houseNote, sizeof houseNote, "Finish or abandon this job first.");
            else if (saveGame()) { snprintf(houseNote, sizeof houseNote, "Game saved."); sfxUI(SFX_CASH, 0.6f); }
            else snprintf(houseNote, sizeof houseNote, "Couldn't write the save file.");
        } else if (IsKeyPressed(KEY_THREE)) {
            if (pl.money <= 0) snprintf(houseNote, sizeof houseNote, "No cash on you.");
            else { stash += pl.money; snprintf(houseNote, sizeof houseNote, "Stashed $%d.", pl.money); pl.money = 0; sfxUI(SFX_CASH, 0.6f); }
        } else if (IsKeyPressed(KEY_FOUR)) {
            if (stash <= 0) snprintf(houseNote, sizeof houseNote, "The stash is empty.");
            else { pl.money += stash; snprintf(houseNote, sizeof houseNote, "Took out $%d.", stash); stash = 0; sfxUI(SFX_CASH, 0.6f); }
        } else if (IsKeyPressed(KEY_FIVE)) {
            openDossier();
        }
        return;
    }
    if (modal == MO_PROPERTY) {
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_E)) { modal = MO_NONE; return; }
        int bi = (propertyB >= 0 && propertyB < nb) ? propertyB : nearBuilding();
        if (bi < 0) { modal = MO_NONE; return; }
        Building *b = &bl[bi];
        int price = (b->w * b->h + 1) * 150;
        int polCost = price / 5;
        int payout = price * 2;
        if (IsKeyPressed(KEY_ONE) && !b->owned) {
            if (pl.money >= price) { pl.money -= price; b->owned = true; b->incomeRate = 2.0f; pushMsg("Property purchased. It now earns income."); sfxUI(SFX_CASH, 0.8f); }
            else pushMsg("Not enough cash.");
        }
        if (IsKeyPressed(KEY_TWO) && b->owned && !b->insured) {
            if (pl.money >= polCost) { pl.money -= polCost; b->insured = true; b->policyPayout = payout; b->claimPaid = false; pushMsg("Fire policy purchased."); sfxUI(SFX_CASH, 0.8f); }
            else pushMsg("Not enough cash.");
        }
        if (IsKeyPressed(KEY_THREE) && b->burnt && b->insured && !b->claimPaid) {
            pl.money += payout; b->claimPaid = true; b->insured = false; invSuspicion += 20; if (invSuspicion > 100) invSuspicion = 100; pushMsg("Insurance payout collected."); sfxUI(SFX_CASH, 0.9f);
        }
        return;
    }
    if (IsKeyPressed(KEY_M)) { modal = MO_MAP; return; }
    if (IsKeyPressed(KEY_P)) { modal = MO_PHONE; return; }
    if (repFlashT > 0) { repFlashT -= dt; if (repFlashT <= 0) repFlashD = 0; }
    playT += dt; hintT -= dt; gtime += dt / 20.0f; if (gtime >= 48) gtime -= 24;
    if (mqn > 0) { mqT += dt; if (mqT > 4.5f || (mqn > 1 && mqT > 3)) { for (int i = 1; i < mqn; i++) strcpy(mq[i - 1], mq[i]); mqn--; mqT = 0; } }
    playerUpdate(dt);
    if (pl.car < 0 && pl.hp > 0) gaitStep(&pl.gt, pl.p, pl.ang, dt); else pl.gt.init = false;
    if (pl.car >= 0 && cars[pl.car].kind == 3 && cars[pl.car].ap == 0 && cars[pl.car].driver == 1 && wpSet) startRide(&cars[pl.car]);
    if (IsKeyPressed(KEY_E) && pl.hp > 0 && pl.car < 0) {
        if (chap < NCH && mstate == 0 && vdist(pl.p, ms[chap].gpos) < 56) openOffer();
        else if (heistNearContact()) heistOffer();
        else if (sjActiveI < 0 && sjNearGiver() >= 0) sjStart(sjNearGiver());
        else if (nearShop() >= 0) { shopKind = bl[nearShop()].special; modal = MO_SHOP; }
        else if (atHome()) { houseNote[0] = 0; modal = MO_HOUSE; }
        else { int ni = -1; float bd = 38; for (int i = 0; i < MAXPED; i++) if (peds[i].on && !peds[i].dead && peds[i].kind == P_CIV && !peds[i].hostile) { float d = vdist(peds[i].p, pl.p); if (d < bd) { bd = d; ni = i; } }
            if (ni >= 0) { char tb[4][240]; int n; makeTalk(&peds[ni], tb, &n); openDlg(tb, n, 0); peds[ni].t = 4; } }
    }
    for (int i = 0; i < MAXPED; i++) if (peds[i].on) { updPed(i, dt); if (!peds[i].dead) gaitStep(&peds[i].gt, peds[i].p, peds[i].ang, dt); }
    if (!inInt) { updCars(dt); copManager(dt); heliUpdate(dt); updSpikes(dt); spawners(dt); missionUpdate(dt); sjUpdate(dt); gangsAndEvents(dt); }
    updBullets(dt); heistUpdate(dt);
    for (int i = 0; i < MAXFZ; i++) if (fz[i].on) { FireZ *f = &fz[i]; f->t -= dt; if (f->t <= 0) { f->on = false; continue; } igniteBuildingAt(f->p); for (int k = 0; k < 2; k++) flameAt(vadd(f->p, V(rf(-f->r, f->r) * .7f, rf(-f->r, f->r) * .7f)));
        for (int k = 0; k < MAXPED; k++) if (peds[k].on && !peds[k].dead && vdist(peds[k].p, f->p) < f->r) { hitPed(k, 28 * dt, V(0, 0), true); peds[k].flee = 4; }
        for (int k = 0; k < MAXCAR; k++) if (cars[k].on && !cars[k].wreck && vdist(cars[k].p, f->p) < f->r) carDamageAt(k, 14 * dt, true, f->p);
        if (pl.car < 0 && vdist(pl.p, f->p) < f->r) hurtPlayer(22 * dt); }
    for (int i = 0; i < nb; i++) if (bl[i].burning) { Building *b = &bl[i]; b->fireT += dt; if (rnd() % 60 == 0) sfxAt(SFX_CRACKLE, V((b->x + b->w * .5f) * TILE, (b->y + b->h * .5f) * TILE), 0.6f); if (vdist(V((b->x + b->w * .5f) * TILE, (b->y + b->h * .5f) * TILE), pl.p) < 900) for (int k = 0; k < 2; k++) { Vector2 p = V((b->x + rf(0, 1) * b->w) * TILE, (b->y + rf(0, 1) * b->h) * TILE); flameAt(p); if (rnd() % 2) smokeAt(p); } if (b->fireT > 120) { b->burning = false; b->burnt = true; if (b->insured && !b->claimPaid) { pl.money += b->policyPayout; b->claimPaid = true; b->insured = false; invSuspicion += 20; if (invSuspicion > 100) invSuspicion = 100; pushMsg("Insurance payout collected."); sfxUI(SFX_CASH, 0.9f); } } }
     /* insurance fraud economy: owned properties earn income; suspicion rises near fires */
     for (int i = 0; i < nb; i++) if (bl[i].owned && !bl[i].burnt) incomeBank += bl[i].incomeRate * dt;
     if (incomeBank >= 1.f) { int inc = (int)incomeBank; pl.money += inc; incomeBank -= inc; }
     for (int i = 0; i < nb; i++) if (bl[i].burning) {
         Vector2 bc = V((bl[i].x + bl[i].w * .5f) * TILE, (bl[i].y + bl[i].h * .5f) * TILE);
         if (vdist(bc, pl.p) < 180) invSuspicion += (int)(dt * 8);
     }
     if (invSuspicion >= 100) {
         invSuspicion = 50; pl.money -= 500; if (pl.money < 0) pl.money = 0; addHeat(3); pushMsg("Investigator is building a case against you.");
     }
     if (invSuspicion > 100) invSuspicion = 100; if (invSuspicion < 0) invSuspicion = 0;
    for (int i = 0; i < MAXPAR; i++) { Part *p = &par[i]; if (!p->on) continue; p->life -= dt; if (p->life <= 0) { p->on = false; continue; } p->p = vadd(p->p, vmul(p->v, dt)); p->v = vmul(p->v, 1 - clampf(2.2f * dt, 0, 1)); }
}
static void updateCamera(float dt) {
    float sp = pl.car >= 0 ? fabsf(cars[pl.car].speed) : 0; float tz = pl.car >= 0 ? 1.0f - clampf(sp / 400.f, 0, 1) * 0.3f : 1.1f;
    cam.zoom = lerpf(cam.zoom, tz, clampf(2 * dt, 0, 1)); cam.offset = V(GetScreenWidth() / 2.f, GetScreenHeight() / 2.f);
    Vector2 look = pl.car >= 0 ? vmul(cars[pl.car].v, 0.35f) : V(0, 0);
    Vector2 tg = vadd(pl.p, look); cam.target = vadd(cam.target, vmul(vsub(tg, cam.target), clampf(8 * dt, 0, 1)));
    shake = fmaxf(0, shake - 40 * dt); if (shake > 0) cam.target = vadd(cam.target, V(rf(-shake, shake) * .3f, rf(-shake, shake) * .3f));
}
static void drawDark(void) {
    float h = fmodf(gtime, 24.f); float sun = sinf((h - 6.f) * PI_F / 12.f); float a = clampf((0.2f - sun) * 0.85f, 0, 0.62f);
    int W_ = GetScreenWidth(), H_ = GetScreenHeight();
    if (a > 0.01f) {
        DrawRectangle(0, 0, W_, H_, (Color){ 10, 14, 50, (unsigned char)(a * 255) });
        BeginMode2D(cam); BeginBlendMode(BLEND_ADDITIVE);
        for (int i = 0; i < MAXCAR; i++) if (cars[i].on && !cars[i].wreck && cars[i].driver) { Vector2 f = vang(cars[i].ang); DrawCircleGradientV(V(cars[i].p.x + f.x * 60, cars[i].p.y + f.y * 60), 70, (Color){ 120, 110, 60, (unsigned char)(a * 260) }, (Color){ 0, 0, 0, 0 }); }
        for (int i = 0; i < nb; i++) if (bl[i].burning) DrawCircleGradientV(V((bl[i].x + bl[i].w * .5f) * TILE, (bl[i].y + bl[i].h * .5f) * TILE), 130, (Color){ 140, 60, 10, (unsigned char)(a * 260) }, (Color){ 0, 0, 0, 0 });
        { Vector2 a0 = GetScreenToWorld2D(V(0, 0), cam), a1 = GetScreenToWorld2D(V((float)W_, (float)H_), cam);
          int x0 = (int)clampf(floorf(a0.x / TILE) - 1, 0, MW - 1), x1 = (int)clampf(floorf(a1.x / TILE) + 1, 0, MW - 1);
          int y0 = (int)clampf(floorf(a0.y / TILE) - 1, 0, MH - 1), y1 = (int)clampf(floorf(a1.y / TILE) + 1, 0, MH - 1);
          for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) if (blackT <= 0 && rv[y][x] == 1 && rh[y][x] == 1)
              DrawCircleGradientV(V((x + .5f) * TILE, (y + .5f) * TILE), 120, (Color){ 255, 190, 110, (unsigned char)(a * 210) }, (Color){ 0, 0, 0, 0 }); }
        if (heli.on) DrawCircleGradientV(pl.p, 95, (Color){ 230, 230, 200, (unsigned char)(a * 230) }, (Color){ 0, 0, 0, 0 });
        EndBlendMode(); EndMode2D();
    } else if (h < 8 || h > 17) { float dusk = clampf(1 - fabsf(sun) * 2.2f, 0, 1) * 0.16f; if (dusk > 0) DrawRectangle(0, 0, W_, H_, (Color){ 255, 120, 40, (unsigned char)(dusk * 255) }); }
}
static void drawTitle(uint32_t seed) {
    int W_ = GetScreenWidth(), H_ = GetScreenHeight(); ClearBackground((Color){ 14, 16, 26, 255 });
    float t = (float)GetTime(); for (int i = 0; i < 12; i++) DrawRectangle((int)(fmodf(i * 140.f + t * 12, (float)W_ + 140) - 140), H_ - 120 - (i * 37 % 160), 120, 400, (Color){ 28, 32, 48, 255 });
    DrawCircleGradientV(V(W_ / 2.f, H_ - 80.f), 360, (Color){ 255, 170, 60, 110 }, (Color){ 0, 0, 0, 0 });
    const char *a = "ENSURED"; const char *b = "BY DAYLIGHT"; DrawText(a, W_ / 2 - MeasureText(a, 96) / 2, 110, 96, (Color){ 245, 245, 250, 255 }); DrawText(b, W_ / 2 - MeasureText(b, 64) / 2, 200, 64, (Color){ 255, 200, 70, 255 });
    char buf[240]; snprintf(buf, sizeof buf, "The city of Tigrisidas. One city, one story."); DrawText(buf, W_ / 2 - MeasureText(buf, 20) / 2, 300, 20, (Color){ 170, 170, 190, 255 });
    char sbuf[96]; snprintf(sbuf, sizeof sbuf, "City seed: %u   (LEFT/RIGHT change, R random)", seed); DrawText(sbuf, W_ / 2 - MeasureText(sbuf, 18) / 2, 326, 18, (Color){ 150, 200, 255, 255 });
    DrawText("Every seed rebuilds the whole city: streets, music, names, and the people you meet.", W_ / 2 - MeasureText("Every seed rebuilds the whole city: streets, music, names, and the people you meet.", 16) / 2, 348, 16, (Color){ 140, 140, 165, 255 });
    DrawText("[ENTER] Start the job", W_ / 2 - MeasureText("[ENTER] Start the job", 30) / 2, 360, 30, WHITE);
    if (titleSaveChap >= 0) { char cb[96]; if (titleSaveChap >= NCH) snprintf(cb, sizeof cb, "[L] Continue saved game  (story complete)"); else snprintf(cb, sizeof cb, "[L] Continue saved game  (next job: %d of %d)", titleSaveChap + 1, NCH); DrawText(cb, W_ / 2 - MeasureText(cb, 22) / 2, 394, 22, (Color){ 150, 230, 170, 255 }); }
    DrawText("[C] Customise look", W_ / 2 - MeasureText("[C] Customise look", 20) / 2, 428, 20, (Color){ 255, 220, 120, 255 });
    const char *ctl[7] = { "WASD move   Shift sprint   Mouse aim   LMB fire   1-7 / wheel switch weapon", "F enter/exit/jack car   Space handbrake   E talk / shop / take a job", "M city map   ESC pause   F1 mute   Q weapon wheel   P phone / taxi   H medkit", "Burn things. Make money. Don't die on somebody else's policy.", "Your reputation changes shop prices, taxi fares, what jobs pay and how hard they are.", "Tip: shoot only what you can outrun. Cops see everything that bleeds.", "Your safehouse (blue H): sleep, save, stash cash. The game autosaves after every job." };
    for (int i = 0; i < 7; i++) DrawText(ctl[i], W_ / 2 - MeasureText(ctl[i], 18) / 2, 462 + i * 24, 18, (Color){ 190, 190, 205, 255 });
}

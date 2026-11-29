/* =====================================================================
   heist_state.c -- side-job and street-event state machines, cop escalation
   =====================================================================
   NOTE: despite the original section banner, the actual multi-stage heist
   state machine (enter/offer/payout/leave, crew AI) lives in
   heist_render.c alongside its drawing code; this file covers the smaller,
   always-running systems around it:

     * missionUpdate()        advances the player's current main-story
                               mission stage every frame.
     * Side jobs (sj*)         sjSpawn/sjTarget/sjStart/sjFinish/sjFail/
                               sjUpdate: small optional jobs (NSJ of them)
                               that run independently of the main story.
     * spawners()              ambient world population -- keeps traffic
                               and pedestrian density around the player.
     * Roadblocks/spikes        layRoadblock/laySpikes/updSpikes: police
                               countermeasures used at higher wanted
                               levels.
     * heliUpdate()            police helicopter pursuit behaviour.
     * copManager()             drives the overall wanted-level response:
                               spawning cop cars/roadblocks/the helicopter
                               as `pl.heat` (see stars() in entities.c)
                               rises, and standing it down as heat decays.

   Original heist gating note kept for reference: heist jobs are entered
   from heist_render.c's heistEnter(), gated on $13,000 cash and owning
   body armor; each heist then runs approach -> breach -> interior
   objectives -> escape, with crew following and fighting alongside the
   player.

   Depends on: entities.c/world.c/cars.c/peds.c for the entities it
   spawns, combat.c for damage application. */
typedef struct { const char *name, *giver, *blurb; int reward, guards, crewN, crackT; bool climax; } HeistDef;
static const HeistDef HD[NHE] = {
    { "The Pawn Exchange", "Vic Dorsey", "A cash-heavy pawn shop with a back-room safe. Three guards, two of your crew, and a teller who knows where the silent alarm is.", 26000, 3, 2, 4, false },
    { "Hollis Federal Vault", "Ines Marlowe", "A bank with a time-locked vault and a real security detail. Five guards. The crack takes patience and nerve.", 58000, 5, 2, 9, false },
    { "Last Light", "Odette Brandt", "The tower job. Seven of the best guns in the city, three crew, and no clean way out. The biggest job in town.", 140000, 7, 3, 6, true },
};
static int hIdx = 0, hPhase = 0, hObj = 0, hBld = -1, hContactB = -1, hWave = 0;
static Vector2 hIn, hVault, hSafe, hGetaway, hDrop;
static int hVan = -1;   /* car index of the getaway van, -1 if none */
static float hCrack = 0, hPen = 0;
static bool hAlarm = false, hSaved = false, hComp = false, hCutDone = false;
static int hCrewN = 0, hShots0 = 0;
static void heistFail(const char *why);
static void failMission(const char *why) { if (hPhase) { heistFail(why); return; } if (mstate != 1) return; sfxUI(SFX_FAIL, 1.f); clearMissionEnts(); mstate = 0; pushMsgf("MISSION FAILED: %s", why); addRep(-3.f); pushMsg("Return to the marker to try again."); }
static void missionUpdate(float dt) {
    if (chap >= NCH || mstate != 1) return;
    Mission *m = &ms[chap]; Stage *s = &m->s[stage];
    switch (s->type) {
    case S_GOTO: if (vdist(pl.p, s->pos) < s->rad) nextStage(); break;
    case S_CAR: if (mcar < 0 || !cars[mcar].on || cars[mcar].wreck) { failMission("The target car was destroyed."); break; } if (pl.car == mcar) { cars[mcar].mode = 1; nextStage(); } break;
    case S_DELIVER:
        if (mcar < 0 || !cars[mcar].on || cars[mcar].wreck) { failMission("The car was destroyed."); break; }
        if (pl.car == mcar && vdist(pl.p, s->pos) < s->rad) { cars[mcar].on = false; pl.car = -1; pl.p = vadd(s->pos, V(0, 30)); nextStage(); }
        break;
    case S_TORCH:
        if (vdist(pl.p, s->pos) < 70 && pl.car < 0) pprog += dt; else pprog = fmaxf(0, pprog - dt * .5f);
        if (rnd() % 4 == 0 && pprog > 0) smokeAt(s->pos);
        if (pprog >= 4) { sfxAt(SFX_IGNITE, s->pos, 1.f); bl[s->bld].burning = true; addHeat(0); pl.heat = fmaxf(pl.heat, 2.6f); shake = 8; nextStage(); }
        break;
    case S_KILL: { int alive = 0; for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && !peds[i].dead) alive++;
        if (stage < 8 && s->type == S_KILL && alive == 0 && playT > 1) nextStage(); } break;
    case S_ESCAPE: if (stars() == 0) nextStage(); break;
    case S_TIMER:
        pprog += dt;
        if (vdist(pl.p, s->pos) < s->rad && (s->guards == 0 || pl.car >= 0)) nextStage();
        else if (pprog > s->count) failMission("Ran out of time.");
        break;
    case S_SURVIVE: {
        int alive = 0; for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && !peds[i].dead) alive++;
        if (alive == 0) { if (wavesLeft <= 0) { nextStage(); break; } waveT -= dt; if (waveT <= 0) { wavesLeft--; waveT = 3; for (int k = 0; k < 4; k++) { float a = rf(0, 6.28f); Vector2 p = vadd(pl.p, vmul(vang(a), rf(380, 520))); if (solidPx(p.x, p.y)) p = vadd(pl.p, vmul(vang(a + 3.14f), 400)); if (solidPx(p.x, p.y)) continue; int pi = spawnPed(p, P_HIT); if (pi >= 0) { peds[pi].mission = true; peds[pi].wake = true; } } pushMsg("More of them. They keep coming."); } }
    } break;
    case S_STEALTH: {
        bool spotted = false; for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && peds[i].wake && !peds[i].dead) spotted = true;
        if (spotted) { failMission("You were spotted."); break; }
        if (vdist(pl.p, s->pos) < s->rad) nextStage();
    } break;
    case S_ESCORT: {
        if (escPedI < 0 || !peds[escPedI].on || peds[escPedI].dead) { failMission("The witness didn't make it."); break; }
        static float escSpawnT = 0; escSpawnT -= dt;
        if (escSpawnT <= 0) { escSpawnT = rf(6, 10); Vector2 p = vadd(peds[escPedI].p, vmul(vang(rf(0, 6.28f)), rf(240, 360))); if (!solidPx(p.x, p.y)) { int gi = spawnPed(p, P_GANG); if (gi >= 0) { peds[gi].mission = true; peds[gi].wake = true; } } }
        if (vdist(peds[escPedI].p, s->pos2) < 70) { peds[escPedI].on = false; escPedI = -1; nextStage(); }
    } break;
    case S_RIG: {
        int cur = -1; for (int k = 0; k < rigN; k++) if (!rigDone[k] && vdist(pl.p, rigPts[k]) < 60 && pl.car < 0) { cur = k; break; }
        if (cur >= 0) { pprog += dt; if (rnd() % 5 == 0) smokeAt(rigPts[cur]); if (pprog >= 2.5f) { rigDone[cur] = true; pprog = 0; sfxUI(SFX_CLICK, 0.8f); pushMsgf("Charge %d of %d set.", cur + 1, rigN); } }
        else pprog = fmaxf(0, pprog - dt * .5f);
        bool allDone = true; for (int k = 0; k < rigN; k++) if (!rigDone[k]) allDone = false;
        if (allDone) nextStage();
    } break;
    case S_STAKEOUT: {
        bool blown = shotsFired > stakeoutBaseShots;
        for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && peds[i].wake && !peds[i].dead) blown = true;
        if (blown) { failMission("You were made."); break; }
        if (vdist(pl.p, s->pos) < s->rad) { pprog += dt; if (pprog >= s->count) nextStage(); } else pprog = fmaxf(0, pprog - dt * .5f);
    } break;
    case S_CHASE: {
        pprog += dt;
        if (mcar < 0 || !cars[mcar].on) { failMission("You lost it in traffic."); break; }
        if (cars[mcar].wreck || cars[mcar].hp < cars[mcar].maxHp * 0.4f || fabsf(cars[mcar].speed) < 15) {
            cars[mcar].driver = 0; cars[mcar].mode = 2; cars[mcar].kind = 0; nextStage(); break;
        }
        if (pprog > s->count) failMission("It got away.");
    } break;
    case S_DEFEND: {
        for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && !peds[i].dead && vdist(peds[i].p, s->pos) < 80) defendHp -= 16 * dt;
        if (defendHp <= 0) { failMission("The target didn't make it."); break; }
        int alive = 0; for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && !peds[i].dead) alive++;
        if (alive == 0) {
            if (defWaves <= 0) { nextStage(); break; }
            defWaveT -= dt;
            if (defWaveT <= 0) { defWaves--; defWaveT = 4.5f;
                for (int k = 0; k < 3; k++) { Vector2 p = vadd(s->pos, vmul(vang(rf(0, 6.28f)), rf(260, 400))); if (solidPx(p.x, p.y)) continue; int pi = spawnPed(p, P_GANG); if (pi >= 0) { peds[pi].mission = true; peds[pi].wake = true; } }
                pushMsg("Another wave is closing in.");
            }
        }
    } break;
    }
}

/* ------------------------------------------------------------ side jobs
   Small, repeatable, optional jobs scattered around the city, independent of the main
   story. They don't advance chap/stage, so they can be picked up any time, including
   mid-story. Each of NSJ slots cycles through a type and respawns a while after it's
   finished or failed. */
enum { SJ_TORCH, SJ_HIT, SJ_HEIST, SJ_COURIER };
typedef struct { int type, bld; char title[48]; Vector2 giverPos, pos, pos2; int reward; float cooldown; bool active; } SideJob;
static SideJob sj[NSJ];
static int sjActiveI = -1, sjPhase = 0, sjCar = -1; static float sjProg = 0;
static void sjSpawn(int i) {
    SideJob *j = &sj[i]; memset(j, 0, sizeof *j); j->type = ri(0, 3); j->reward = ri(350, 950);
    switch (j->type) {
    case SJ_TORCH: { int b = pickB(ri(0, 1) ? D_IND : D_RES, 3); j->bld = b; j->pos = doorOf(&bl[b]); j->giverPos = j->pos; snprintf(j->title, 48, "Insurance Tip: %.28s", bl[b].name); } break;
    case SJ_HIT: { int b = pickB(D_RES, 3); j->pos = doorOf(&bl[b]); j->giverPos = j->pos; snprintf(j->title, 48, "Contract: %.30s", bl[b].name); } break;
    case SJ_HEIST: { int b1 = pickB(D_DOWN, 3), b2 = pickB(D_IND, 3); j->giverPos = doorOf(&bl[b1]); j->pos = j->giverPos; j->pos2 = doorOf(&bl[b2]); snprintf(j->title, 48, "Grand Theft: %.26s", bl[b1].name); } break;
    case SJ_COURIER: { int b1 = pickB(D_RES, 3), b2 = pickB(D_DOWN, 3); j->giverPos = doorOf(&bl[b1]); j->pos2 = doorOf(&bl[b2]); snprintf(j->title, 48, "Rush Delivery: %.22s", bl[b2].name); } break;
    }
    j->reward += j->type * 150; j->active = true; j->cooldown = 0;
}
static int sjNearGiver(void) { for (int i = 0; i < NSJ; i++) if (sj[i].active && i != sjActiveI && vdist(pl.p, sj[i].giverPos) < 56) return i; return -1; }
static Vector2 sjTarget(void) {
    SideJob *j = &sj[sjActiveI];
    if (j->type == SJ_HEIST) return sjPhase == 0 ? (sjCar >= 0 ? cars[sjCar].p : j->giverPos) : j->pos2;
    if (j->type == SJ_COURIER) return j->pos2;
    return j->pos;
}
static void sjStart(int i) {
    SideJob *j = &sj[i]; sjActiveI = i; sjPhase = 0; sjProg = 0; sjCar = -1;
    if (j->type == SJ_HIT) { int guards = ri(2, 4); int pi = spawnPed(j->pos, P_GANG); if (pi >= 0) { peds[pi].sj = true; peds[pi].hp = 90; } for (int g = 0; g < guards; g++) { Vector2 p = vadd(j->pos, V(rf(-55, 55), rf(-55, 55))); if (solidPx(p.x, p.y)) p = j->pos; int gi = spawnPed(p, P_GANG); if (gi >= 0) peds[gi].sj = true; } }
    else if (j->type == SJ_HEIST) { Vector2 rp; int d; if (nearRoad(j->giverPos, &rp, &d)) { sjCar = spawnCar(rp, d, ri(0, 3), 2); if (sjCar >= 0) { cars[sjCar].col = (Color){ 50, 170, 230, 255 }; cars[sjCar].mode = 2; cars[sjCar].driver = 0; } } }
    pushMsgf("SIDE JOB: %s - pays $%d", j->title, (int)floorf(j->reward * rewardMul() + .5f));
}
static void sjClear(void) { for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].sj) peds[i].on = false; sjCar = -1; }
static void sjFinish(void) {
    SideJob *j = &sj[sjActiveI]; int pay = (int)floorf(j->reward * rewardMul() + .5f); pl.money += pay; sfxUI(SFX_DONE, 1.f);
    pushMsgf("SIDE JOB DONE: %s  +$%d", j->title, pay); addRep(1.5f);
    sjClear(); j->active = false; j->cooldown = rf(70, 160); sjActiveI = -1;
}
static void sjFail(const char *why) {
    if (sjActiveI < 0) return; SideJob *j = &sj[sjActiveI]; pushMsgf("SIDE JOB FAILED: %s", why); sfxUI(SFX_FAIL, 1.f);
    sjClear(); j->active = false; j->cooldown = rf(45, 100); sjActiveI = -1;
}
static void sjUpdate(float dt) {
    for (int i = 0; i < NSJ; i++) if (!sj[i].active && i != sjActiveI) { sj[i].cooldown -= dt; if (sj[i].cooldown <= 0) sjSpawn(i); }
    if (sjActiveI < 0) return;
    SideJob *j = &sj[sjActiveI];
    switch (j->type) {
    case SJ_TORCH:
        if (vdist(pl.p, j->pos) < 70 && pl.car < 0) sjProg += dt; else sjProg = fmaxf(0, sjProg - dt * .5f);
        if (rnd() % 4 == 0 && sjProg > 0) smokeAt(j->pos);
        if (sjProg >= 4) { sfxAt(SFX_IGNITE, j->pos, 1.f); bl[j->bld].burning = true; pl.heat = fmaxf(pl.heat, 1.6f); shake = 6; sjFinish(); }
        break;
    case SJ_HIT: { int alive = 0; for (int k = 0; k < MAXPED; k++) if (peds[k].on && peds[k].sj && !peds[k].dead) alive++; if (alive == 0 && playT > 1) sjFinish(); } break;
    case SJ_HEIST:
        if (sjCar < 0 || !cars[sjCar].on || cars[sjCar].wreck) { sjFail("The car was destroyed."); break; }
        if (sjPhase == 0) { if (pl.car == sjCar) sjPhase = 1; }
        else if (pl.car == sjCar && vdist(pl.p, j->pos2) < 70) { cars[sjCar].on = false; pl.car = -1; pl.p = vadd(j->pos2, V(0, 30)); sjFinish(); }
        break;
    case SJ_COURIER:
        sjProg += dt;
        if (vdist(pl.p, j->pos2) < 70) sjFinish();
        else if (sjProg > 90) sjFail("Ran out of time.");
        break;
    }
}

/* ------------------------------------------------------------ streaming spawns / cops */
static bool onScreenish(Vector2 p, float pad) { return fabsf(p.x - cam.target.x) < GetScreenWidth() / 2 / cam.zoom + pad && fabsf(p.y - cam.target.y) < GetScreenHeight() / 2 / cam.zoom + pad; }
static void spawners(float dt) {
    spawnT -= dt; if (spawnT > 0) return; spawnT = 0.12f;
    int nc = 0, np = 0; for (int i = 0; i < MAXCAR; i++) if (cars[i].on && cars[i].kind == 0 && !cars[i].keep) nc++; for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].kind == P_CIV) np++;
    for (int i = 0; i < MAXCAR; i++) { Car *c = &cars[i]; if (!c->on || c->keep || c->driver == 1) continue; float d = vdist(c->p, pl.p); if ((d > 1500 && !c->wreck) || (c->kind == 1 && stars() == 0 && d > 650 && !onScreenish(c->p, 60))) c->on = false; }
    for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (!q->on || q->mission) continue; float d = vdist(q->p, pl.p); if (d > 1300 || (q->kind == P_COP && stars() == 0 && d > 600 && !onScreenish(q->p, 40))) q->on = false; }
    if (nc < 44) { float a = rf(0, 6.28f), r = rf(750, 1250); Vector2 p = vadd(pl.p, vmul(vang(a), r)), sp; int d; if (!onScreenish(p, 100) && laneSpot((int)(p.x / TILE), (int)(p.y / TILE), (int)rnd(), &sp, &d)) { bool ok = true; for (int i = 0; i < MAXCAR; i++) if (cars[i].on && vdist(cars[i].p, sp) < 70) ok = false; if (ok) { static const int TM[21] = { 0,0,0,0,0,2,2,1,4,5,5,6,6,7,8,9,10,10,11,10,12 }; int mdl = TM[ri(0, 20)]; int ci = spawnCar(sp, d, mdl, 0); if (ci >= 0) cars[ci].mode = 0; } } }
    if (np < 110) { float a = rf(0, 6.28f), r = rf(520, 1000); Vector2 p = vadd(pl.p, vmul(vang(a), r)); int tx = (int)(p.x / TILE), ty = (int)(p.y / TILE); if (tileAt(tx, ty) == T_SIDE || tileAt(tx, ty) == T_PARK) { Vector2 q = V((tx + .5f) * TILE, (ty + .5f) * TILE); if (!onScreenish(q, 40)) spawnPed(q, P_CIV); } }
}
/* ---- police tactics: roadblocks and spike strips ahead of a fleeing driver (4+ stars), a helicopter at 5 stars */
static bool roadSpot(Vector2 tgt, Vector2 *ctr, bool *vert) {
    int tx, ty; if (!nearRoadTile(tgt, &tx, &ty)) return false;
    bool v = rv[ty][tx] >= 0, h = rh[ty][tx] >= 0; if (v == h) return false; /* skip intersections */
    if (v) { int left = tx - rv[ty][tx]; *ctr = V((left + 1.5f) * TILE, (ty + .5f) * TILE); *vert = true; }
    else { int top = ty - rh[ty][tx]; *ctr = V((tx + .5f) * TILE, (top + 1.5f) * TILE); *vert = false; }
    return true;
}
static bool layRoadblock(Vector2 tgt) {
    Vector2 c; bool vert; if (!roadSpot(tgt, &c, &vert)) return false;
    if (vdist(c, pl.p) < 420 || onScreenish(c, 120)) return false;
    int nbk = 0; for (int i = 0; i < MAXCAR; i++) if (cars[i].on && cars[i].block) { nbk++; if (vdist(cars[i].p, c) < 220) return false; }
    if (nbk >= 6) return false;
    int made = 0;
    for (int k = -1; k <= 1; k++) {
        Vector2 p = vert ? V(c.x + k * 30, c.y) : V(c.x, c.y + k * 30);
        int ci = spawnCar(p, vert ? 0 : 1, 3, 1); if (ci < 0) continue;
        Car *q = &cars[ci]; q->driver = 0; q->mode = 2; q->block = true; q->speed = 0; made++;
    }
    if (made) pushMsg("Roadblock ahead! Find another way, or ram it.");
    return made > 0;
}
static bool laySpikes(Vector2 tgt) {
    Vector2 c; bool vert; if (!roadSpot(tgt, &c, &vert)) return false;
    if (vdist(c, pl.p) < 380 || onScreenish(c, 100)) return false;
    for (int i = 0; i < MAXSPK; i++) if (!spk[i].on) { spk[i] = (Spike){ c, vert ? 0.f : PI_F / 2, 60.f, true }; pushMsg("Spike strip ahead!"); return true; }
    return false;
}
static void updSpikes(float dt) {
    for (int i = 0; i < MAXSPK; i++) {
        Spike *s = &spk[i]; if (!s->on) continue;
        s->t -= dt * (stars() == 0 ? 4.f : 1.f); if (s->t <= 0) { s->on = false; continue; }
        if (pl.car >= 0 && pl.hp > 0 && !cars[pl.car].flat) {
            Vector2 a = vang(s->ang), d = vsub(cars[pl.car].p, s->p);
            if (fabsf(vdot(d, a)) < 50 && fabsf(vdot(d, V(-a.y, a.x))) < 16) {
                cars[pl.car].flat = true; sparks(cars[pl.car].p, 10); sfxUI(SFX_CRASH, 0.6f); shake = fmaxf(shake, 6);
                pushMsg("Tyres shredded! Handling and top speed are gone. Ditch the car.");
            }
        }
    }
}
static void heliUpdate(float dt) {
    int sc = stars();
    if (!heli.on) {
        if (sc >= 5 && pl.hp > 0) { heliT -= dt; if (heliT <= 0) { Vector2 p = vadd(pl.p, vmul(vang(rf(0, 6.28f)), 900)); heli = (Heli){ p, V(0, 0), 260, 1.5f, 0, 0, 0, true }; pushMsg("A police helicopter is overhead!"); } }
        return;
    }
    if (sc < 4 || pl.hp <= 0) { heli.on = false; heliT = 25; return; }
    Vector2 lead = pl.car >= 0 ? vmul(cars[pl.car].v, 0.5f) : V(0, 0), tg = vadd(pl.p, lead);
    float dd = vdist(heli.p, tg); Vector2 d = vnorm(vsub(tg, heli.p));
    Vector2 want = dd > 170 ? vmul(d, fminf(290.f, 110.f + dd * 0.5f)) : vmul(V(-d.y, d.x), 110.f);
    heli.v = vadd(heli.v, vmul(vsub(want, heli.v), clampf(1.6f * dt, 0, 1)));
    heli.p = vadd(heli.p, vmul(heli.v, dt)); heli.rot += dt * 30.f; heli.cd -= dt;
    Vector2 ad = vsub(tg, heli.p); heli.ang = atan2f(ad.y, ad.x);
    if (heli.cd <= 0 && vdist(heli.p, pl.p) < 480) { heli.cd = 0.4f + rf(0, 0.2f); fireBullet(heli.p, heli.ang, 2, 1, 0.45f, 0.8f, 1.f); }
}
static void copManager(float dt) {
    int sc = stars(); copT -= dt;
    bool see = copNear(380) || (heli.on && vdist(heli.p, pl.p) < 700);
    if (sc > 0 && !see) pl.unseen += dt; else pl.unseen = 0;
    if (pl.heat > 0) pl.heat -= (see ? 0.0f : (pl.unseen > 4 ? 0.45f : 0.0f)) * clampf(1.f + rep * 0.004f, 0.6f, 1.4f) * (HALE_PROT ? 1.4f : 1.f) * dt; if (pl.heat < 0) pl.heat = 0;
    if (sc == 0) return;
    int want = sc == 1 ? 1 : sc == 2 ? 2 : sc == 3 ? 3 : sc == 4 ? 4 : 6, have = 0;
    if (HALE_PROT && sc <= 3 && want > 1) want--;
    if (sc >= 4 && pl.car >= 0 && pl.hp > 0) { /* at 4+ stars they try to cut you off */
        Car *pc = &cars[pl.car]; blockT -= dt; spikeT -= dt;
        if (vlen(pc->v) > 120) { Vector2 dir = vnorm(pc->v);
            if (blockT <= 0) blockT = layRoadblock(vadd(pl.p, vmul(dir, 650))) ? 22.f : 1.5f;
            if (spikeT <= 0) spikeT = laySpikes(vadd(pl.p, vmul(dir, 520))) ? 30.f : 1.5f; }
    }
    for (int i = 0; i < MAXCAR; i++) if (cars[i].on && cars[i].kind == 1 && !cars[i].wreck && cars[i].driver == 2) have++;
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].kind == P_COP && !peds[i].dead) have += 0;
    if (have < want && copT <= 0) {
        copT = 0.2f; float a = rf(0, 6.28f), r = rf(750, 1100); Vector2 p = vadd(pl.p, vmul(vang(a), r)), sp; int d;
        if (!onScreenish(p, 100) && laneSpot((int)(p.x / TILE), (int)(p.y / TILE), (int)rnd(), &sp, &d)) { int ci = spawnCar(sp, d, 3, 1); if (ci >= 0) { cars[ci].mode = 0; cars[ci].speed = 120; copT = 2.0f; } }
    }
}
/* ---- police bribery --------------------------------------------------
   A one-shot gamble, not a guaranteed way to lose the cops: cost and risk
   both scale with the wanted level. Odds get better with reputation (a
   trusted fixer's bribe is believable; a menace's isn't) and with Hale's
   protection; they get worse at HUNTED (daylight has eyes on you even
   among the cops). On success the heat clears outright. On failure the
   money is gone anyway (word got back to the wrong desk) and it actively
   makes things worse -- more heat, and an extra patrol car if any are
   still missing -- so spamming it isn't a free reroll. */
static float bribeCost(void) { return (float)priced((int)(380 + pl.heat * 420)); }
static float bribeChance(void) {
    int sc = stars(); if (sc <= 0) return 1.f;
    float base = 0.80f - sc * 0.115f;                 /* 5 stars -> ~22% before modifiers */
    base += rep * 0.0015f;                            /* trusted fixers get better odds, menaces worse */
    if (HALE_PROT) base += 0.12f;
    if (HUNTED) base -= 0.18f;
    return clampf(base, 0.05f, 0.9f);
}
static bool bribeCops(void) {
    if (stars() <= 0 && pl.heat <= 0) { pushMsg("No heat to shake off."); return false; }
    int cost = (int)bribeCost();
    if (pl.money < cost) { pushMsg("Not enough cash to make it worth their while."); return false; }
    pl.money -= cost;
    if (rf(0, 1) < bribeChance()) {
        pl.heat = 0; pl.unseen = 0; sfxUI(SFX_CASH, 0.9f);
        pushMsgf("Paid off the right desk sergeant for $%d. The heat's gone.", cost);
        return true;
    }
    pl.heat = fminf(12.f, pl.heat + 2.2f); pl.unseen = 0;
    pushMsgf("They took the $%d and called it in anyway. Heat's worse now.", cost);
    int have = 0; for (int i = 0; i < MAXCAR; i++) if (cars[i].on && cars[i].kind == 1 && !cars[i].wreck && cars[i].driver == 2) have++;
    if (have < 4) { float a = rf(0, 6.28f), r = rf(650, 950); Vector2 p = vadd(pl.p, vmul(vang(a), r)), sp; int d;
        if (!onScreenish(p, 100) && laneSpot((int)(p.x / TILE), (int)(p.y / TILE), (int)rnd(), &sp, &d)) { int ci = spawnCar(sp, d, 3, 1); if (ci >= 0) { cars[ci].mode = 0; cars[ci].speed = 140; } } }
    return false;
}


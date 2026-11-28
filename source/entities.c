/* =====================================================================
   entities.c -- entity type definitions, player state, reputation, fx
   =====================================================================
   The project's "schema" file: struct *definitions* for every moving or
   spawnable thing, plus the always-alive singletons (the player, camera,
   cheat-menu state) and a few small cross-cutting systems that don't
   deserve their own file.

   Types defined here (storage arrays declared right below each typedef):
     Car, Ped, Bullet, Part (particle), Pickup, FireZ, Spike, Heli, Weapon

   Systems:
     * Weapon table W[NW]    stats for every weapon (damage, fire rate,
                              spread, price, ammo capacity...). Index order
                              matches the weapon-id used everywhere else.
     * pl (player struct)    position, hp/armor, money, equipped weapon +
                              ammo, heat, medkits/molotovs/grenades/etc.
     * Reputation system     `rep` (-100..100); repCol()/repTier() map it
                              to a color/label, addRep() applies a clamped
                              change and records the delta for the HUD's
                              rise/fall flash popup.
     * Cheat-menu state      cheatSeq (the key sequence that unlocks it)
                              and CHEAT_ACT[] (menu labels); the actual
                              menu logic lives in gameflow.c.
     * Dialogue helper        sayl() appends one formatted line to a
                              dialogue array; used by missions.c's
                              story/dialogue builder.
     * Particles & pickups    spawnPart() plus blood/sparks/smoke/flame
                              convenience wrappers, plus the fire-zone and
                              item-pickup spawners (addFire/dropPickup).

   This is a unity build (see main.c): nearly every later module uses
   these globals directly, so this file is a dependency of almost
   everything compiled after it. */
/* dent[]/dentSev[]/dentN: a small ring buffer of impact locations (in the car's own
   length/width local space, so they rotate and ride along with the body) plus how hard
   each one hit (0..1). dentN counts every dent ever registered (not capped at MAXDENT),
   so `dentN % MAXDENT` is always the next slot to (re)write -- see combat.c's addDent
   and render.c's drawCar/drawBike, which only ever read the first min(dentN, MAXDENT). */
typedef struct { Vector2 p, v; float ang, hp, speed, t, stuck, wreckT, accel, maxSpd, len, wid, handling, maxHp; int driver, kind, dir, mode, nd, inter, model; bool on, wreck, keep, bike; Color col; int ap, fare; bool block, flat;
    Vector2 dent[MAXDENT]; float dentSev[MAXDENT]; int dentN; } Car;
/* walk-cycle state shared by peds and the player: `phase` advances with distance actually
   walked (so feet never skate), `amp` eases 0..~1.5 with speed (0 = standing, 1 = stroll/jog,
   >1 = sprint). All-zero is a valid "standing, uninitialised" state, so memset() spawns are fine. */
typedef struct { Vector2 last; float phase, amp; bool init; } Gait;
#define GAIT_CYCLE 40.f /* px of travel per full stride (left+right) */
static void gaitStep(Gait *g, Vector2 p, float ang, float dt) {
    if (dt <= 0) return;
    if (!g->init || vdist(p, g->last) > 48) { g->last = p; g->init = true; g->amp = 0; return; } /* spawn / teleport: don't animate the jump */
    Vector2 d = vsub(p, g->last); float dl = vlen(d); g->last = p;
    float spd = dl / dt;
    float target = spd < 10 ? 0 : clampf(spd / 40.f, 0, 1) + clampf((spd - 110.f) / 250.f, 0, .5f);
    g->amp += (target - g->amp) * clampf(12 * dt, 0, 1);
    float sgn = vdot(d, vang(ang)) < -0.5f * dl ? -1.f : 1.f; /* backpedalling runs the cycle in reverse */
    if (spd >= 10) g->phase = fmodf(g->phase + sgn * dl * (2 * PI_F / GAIT_CYCLE) + 2 * PI_F, 2 * PI_F);
}
typedef struct { Vector2 p, v; float hp, ang, t, cd, flee, deadT, wakeDist; bool on, dead, hostile, mission, wake, named, sj, escort, ally; int kind, wep, dir; uint32_t talk; Color shirt; char name[40]; Gait gt; } Ped;
typedef struct { Vector2 p, v; float life, dmg; int owner, kind; bool on; } Bullet;
typedef struct { Vector2 p, v; float life, max, size; Color c; int type; bool on; } Part;
typedef struct { Vector2 p; int kind, val, wep; float t; bool on; } Pickup;
typedef struct { Vector2 p; float t, r; bool on; } FireZ;
typedef struct { const char *name; float dmg, rate, spd, spread; int pellets, autof, price, ammoN, ammoP; float range; int kind; } Weapon;

static Car cars[MAXCAR]; static Ped peds[MAXPED]; static Bullet bul[MAXBUL]; static Part par[MAXPAR]; static Pickup pk[MAXPK]; static FireZ fz[MAXFZ];
#define MAXSPK 8
typedef struct { Vector2 p; float ang, t; bool on; } Spike;
typedef struct { Vector2 p, v; float hp, cd, ang, rot, orb; bool on; } Heli;
static Spike spk[MAXSPK]; static Heli heli; static float heliT = 6, blockT = 8, spikeT = 15;
static const Weapon W[NW] = {
    {"Fists",14,2.8f,0,0,1,0,0,0,0,28,0},
    {"M9 Tradesman",24,4.0f,900,0.025f,1,0,0,24,40,600,0},
    {"Gutter Spray SMG",14,11,950,0.09f,1,1,450,60,90,520,0},
    {"Policy Enforcer",11,1.15f,820,0.16f,8,0,800,12,60,330,0},
    {"Claims Adjuster AR",27,7.5f,1100,0.04f,1,1,1600,60,150,800,0},
    {"Arson Kit",45,1.3f,420,0,1,0,300,4,80,380,2},
    {"Total Loss RPG",160,0.7f,560,0.01f,1,0,3500,3,300,700,1}
};
static struct { Vector2 p; Gait gt; float ang, hp, armor, cd, heat, hurt, respawn, unseen; int money, wep, car; int ammo[NW]; bool own[NW]; int kills; int medkits; float healT, healLast; int molotovs, grenades, smokeBombs;
    /* weapon attachments, per weapon slot: extended mag (+carry per restock),
       suppressor (less heat/noise, slight damage trade-off), sight (tighter spread) */
    bool extMag[NW], suppr[NW], sight[NW]; } pl;
static int invSuspicion = 0, invPed = -1, propertyB = -1;
static float incomeBank = 0;

static int st = ST_TITLE, modal = MO_NONE;
/* cheat menu state (see the cheat menu section below) */
static const int cheatSeq[4] = { KEY_FOUR, KEY_FIVE, KEY_SIX, KEY_TWO };
static int cheatPos = 0, cheatSel = 0;
static int cheatMis[NCH], cheatMisN = 0;
#define CHEAT_ACTS 8
#define CHEAT_FIXED (CHEAT_ACTS + 6)   /* 6 heist rows, then the missions */
static const char *CHEAT_ACT[CHEAT_ACTS] = {
    "Add $10,000", "Full armor", "Add 5 medkits", "Heal to full health",
    "Clear wanted level", "All weapons, 999 ammo", "Max reputation", "Reset reputation to 0"
};
static int shopKind = 1; /* 1 = gun shop, 5 = pharmacy */
static float gtime = 8.0f, shake = 0, playT = 0, spawnT = 0, copT = 0, hintT = 25;
static Camera2D cam;
static Vector2 spawnPos;
static float deadFade = 0;
static int stash = 0; static char houseNote[96] = "";

/* messages / dialogue */
static char mq[6][240]; static int mqn; static float mqT;
static void pushMsg(const char *s) { if (mqn < 6) snprintf(mq[mqn++], 240, "%s", s); }
static void pushMsgf(const char *f, ...) { char t[240]; va_list a; va_start(a, f); vsnprintf(t, 240, f, a); va_end(a); pushMsg(t); }
static char dl[12][240]; static int dn, di, dAfter;
static void openDlg(char src[][240], int n, int after) { dn = n > 12 ? 12 : n; for (int i = 0; i < dn; i++) strcpy(dl[i], src[i]); di = 0; dAfter = after; modal = MO_DLG; }
static void sayl(char arr[][240], int *n, const char *who, const char *fmt, ...) {
    char t[220]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof t, fmt, a); va_end(a); snprintf(arr[*n], 240, "%s: %s", who, t); (*n)++;
}

/* ------------------------------------------------------------ reputation
   -100 (Menace) .. +100 (Trusted Fixer). It moves shop and taxi prices (+-25..30%),
   what jobs pay (+-30%), how many guards a job puts in front of you, how fast the
   cops lose interest, and what people say to your face. */
static float rep = 0, repFlashT = 0, repFlashD = 0; static int repTierLast = 3;
/* story choices. kDone/pDone: the choice has been made. fKeep: kept a ledger copy. fPress: statement went to the newspapers (else to Lt. Hale). */
static int fKeep = 0, fPress = 0, kDone = 0, pDone = 0;
#define HALE_PROT  (pDone && !fPress)   /* Hale's patrols look away: heat fades faster, fewer cops */
#define PRESS_LOVE (pDone && fPress)    /* the city is on your side: cheaper prices, lighter civilian-kill penalty */
#define HUNTED     (kDone && fKeep)     /* Daylight hit squads hunt the ledger copy */
static const float REP_CUT[6] = { -70, -35, -10, 10, 35, 70 };
static const char *REP_NAME[7] = { "Menace", "Notorious", "Shady", "Unknown", "Reliable", "Respected", "Trusted Fixer" };
static int repTierOf(float r) { int t = 0; for (int i = 0; i < 6; i++) if (r >= REP_CUT[i]) t = i + 1; return t; }
static const char *repTier(void) { return REP_NAME[repTierOf(rep)]; }
static Color repCol(void) {
    if (rep >= 10) return (Color){ 110, 235, 140, 255 };
    if (rep > -10) return (Color){ 215, 215, 225, 255 };
    if (rep > -35) return (Color){ 255, 210, 90, 255 };
    return (Color){ 255, 95, 80, 255 };
}
static float priceMul(void) { return clampf(1.f - rep * 0.0025f - (PRESS_LOVE ? 0.05f : 0.f), 0.75f, 1.30f); }
static float rewardMul(void) { return clampf(1.f + rep * 0.003f, 0.70f, 1.30f); }
static int priced(int base) { int p = (int)floorf((float)base * priceMul() + 0.5f); return p < 1 ? 1 : p; }
static int repPricePct(void) { return (int)roundf((priceMul() - 1.f) * 100.f); }
static int repPayPct(void) { return (int)roundf((rewardMul() - 1.f) * 100.f); }
static int repGuards(void) { return rep <= -60 ? 2 : rep <= -25 ? 1 : rep >= 60 ? -1 : 0; }
static void addRep(float d) {
    float old = rep; rep = clampf(rep + d, -100.f, 100.f); float got = rep - old; if (fabsf(got) < 0.01f) return;
    if (repFlashT <= 0) repFlashD = 0; repFlashD += got; repFlashT = 2.6f;
    int t = repTierOf(rep);
    if (t != repTierLast) {
        repTierLast = t;
        pushMsgf("Reputation: %s. Shop prices %+d%%, job pay %+d%%.", REP_NAME[t], repPricePct(), repPayPct());
    }
}

/* ------------------------------------------------------------ fx */
static void spawnPart(int type, Vector2 p, Vector2 v, float life, float size, Color c) {
    for (int i = 0; i < MAXPAR; i++) if (!par[i].on) { par[i] = (Part){ p, v, life, life, size, c, type, true }; return; }
}
static void blood(Vector2 p, int n) { for (int i = 0; i < n; i++) spawnPart(0, p, vmul(vang(rf(0, 6.28f)), rf(20, 120)), rf(0.4f, 1.2f), rf(1.5f, 3.2f), (Color){ 150, 10, 10, 255 }); }
static void sparks(Vector2 p, int n) { for (int i = 0; i < n; i++) spawnPart(1, p, vmul(vang(rf(0, 6.28f)), rf(60, 220)), rf(0.15f, 0.4f), rf(1, 2), (Color){ 255, 220, 120, 255 }); }
static void smokeAt(Vector2 p) { spawnPart(2, p, V(rf(-8, 8), rf(-30, -10)), rf(0.8f, 1.8f), rf(4, 9), (Color){ 60, 60, 60, 160 }); }
static void flameAt(Vector2 p) { spawnPart(3, p, V(rf(-14, 14), rf(-45, -15)), rf(0.4f, 0.9f), rf(3, 7), (Color){ 255, (unsigned char)ri(90, 180), 20, 220 }); }
static void addFire(Vector2 p, float r, float t) { for (int i = 0; i < MAXFZ; i++) if (!fz[i].on) { fz[i] = (FireZ){ p, t, r, true }; return; } }
static void dropPickup(Vector2 p, int kind, int val, int wep) { for (int i = 0; i < MAXPK; i++) if (!pk[i].on) { pk[i] = (Pickup){ vadd(p, V(rf(-6, 6), rf(-6, 6))), kind, val, wep, 0, true }; return; } }

/* ------------------------------------------------------------ spawn */
static int stars(void) { float h = pl.heat; return h >= 10 ? 5 : h >= 7 ? 4 : h >= 4.5f ? 3 : h >= 2.5f ? 2 : h >= 1 ? 1 : 0; }
static void addHeat(float h) { pl.heat += h; if (pl.heat > 12) pl.heat = 12; pl.unseen = 0; }


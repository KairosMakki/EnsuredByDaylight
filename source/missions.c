/* =====================================================================
   missions.c -- story generation, dialogue, and mission stage scripting
   =====================================================================
   The procedural narrative layer. Nothing here is hand-authored content
   for a specific playthrough: buildStory() derives the whole campaign
   (character names, targets, locations, and the per-chapter sequence of
   Stage entries -- S_GOTO/S_CAR/S_DELIVER/S_TORCH/S_KILL/S_ESCAPE/
   S_SURVIVE/S_TIMER/S_STEALTH/S_ESCORT/S_RIG/S_STAKEOUT, see header.h)
   from the world seed, using the name tables in entities.c/world.c.

     * buildStory()        generates all NCH chapters' worth of missions.
     * makeTalk()           generates ambient ped dialogue lines, flavoured
                             by the ped's kind/relationship to the player.
     * startStage()/finishMission()/clearMissionEnts()   stage lifecycle:
                             spawn the stage's required peds/cars/markers,
                             tear them down on completion or on quitting.
     * openOffer()/openDossier()   the "job offer" and "case file" UI text
                             (content, not the drawing -- see shop_ui.c/
                             heist_render.c for rendering of dialogue/
                             modal boxes).
     * saveGame()/readSave()   the on-disk save format (chapter index,
                             reputation, seed) used for Continue.

   Depends on: entities.c (sayl, pl, Ped), world.c (doorOf/buildings for
   mission locations), header.h (Stage-type enum). */
typedef struct { int type, nsay, count, bld, guards; Vector2 pos, pos2; float rad; char text[100]; char say[3][240]; } Stage;
typedef struct { char title[48], giver[32]; Vector2 gpos; char offer[7][240], outro[4][240]; int noffer, nout, ns, reward; Stage s[5]; } Mission;
static Mission ms[NCH];
/* story choice flags (fKeep, fPress, kDone, pDone) are declared with the reputation state above */
static char CITY[40], PN[24], PLN[24], PNICK[24], BOSS[48], BOSSF[24], PARTNER[32], PARTF[24], RIVAL[40], RBOSS[40], RLT[40], LT[40], LATE[40], PITCH[160];
/* Part Three cast (chapters 21-30): a property/construction racket that moves into the
   wreckage Vance left behind. */
static char VOSS[40], VOSSF[24], FIRM[40], ENF[40], ENFF[24], INSP[40], REYES[40], REYESF[24];
/* Little Getos coda cast and flow flags (the coda block is at the end of buildStory). */
static char MIKE[40], GBOSS[40], GRIVAL[40];
static int crossOn = 0;   /* MO_CHOICE mode: 1 = Tigrisidas crossroads, 2 = Little Getos get out / stay */
static int endKind = 0;   /* ending flavour read by cutStart(): 0 normal, 1 stuck, 2 stayed, 3 got out */
static bool inGetos = false, pendingGetos = false, finalDeath = false;
static int chap = 0, mstate = 0, stage = 0, mcar = -1, wavesLeft = 0;
static float pprog = 0, waveT = 0;
static int escPedI = -1;
static Vector2 rigPts[4]; static bool rigDone[4]; static int rigN = 0;
static float defendHp = 100, defWaveT = 0; static int defWaves = 0; /* S_DEFEND state, used by heist_state.c's missionUpdate */

/* ---- save file. One slot, written next to the executable. The world is rebuilt from the city seed,
   so only the player's progress and the burnt-building flags are stored. */
#define SAVE_MAGIC 0x45424453u
#define SAVE_VER 3u
typedef struct {
    uint32_t magic, ver, seed;
    int chap, money, stash, wep, medkits, kills, fKeep, fPress, kDone, pDone, getos;
    float gtime, rep, hp, armor;
    int ammo[NW]; unsigned char own[NW]; unsigned char burnt[MAXB];
} SaveData;
static char savePath[512] = "ebd_save.dat";
static bool saveGame(void) {
    SaveData s; memset(&s, 0, sizeof s);
    s.magic = SAVE_MAGIC; s.ver = SAVE_VER; s.seed = worldSeed; s.chap = chap; s.money = pl.money; s.stash = stash; s.wep = pl.wep; s.medkits = pl.medkits; s.kills = pl.kills;
    s.fKeep = fKeep; s.fPress = fPress; s.kDone = kDone; s.pDone = pDone; s.getos = inGetos ? 1 : 0; s.gtime = gtime; s.rep = rep; s.hp = pl.hp; s.armor = pl.armor;
    for (int i = 0; i < NW; i++) { s.ammo[i] = pl.ammo[i]; s.own[i] = pl.own[i] ? 1 : 0; }
    for (int i = 0; i < nb && i < MAXB; i++) s.burnt[i] = (bl[i].burnt || bl[i].burning) ? 1 : 0;
    FILE *f = fopen(savePath, "wb"); if (!f) return false;
    size_t w = fwrite(&s, sizeof s, 1, f); fclose(f); return w == 1;
}
static bool readSave(SaveData *s) {
    FILE *f = fopen(savePath, "rb"); if (!f) return false;
    size_t r = fread(s, sizeof *s, 1, f); fclose(f);
    return r == 1 && s->magic == SAVE_MAGIC && s->ver == SAVE_VER;
}

static Stage *addStage(Mission *m, int type, Vector2 pos, const char *text) {
    Stage *s = &m->s[m->ns++]; memset(s, 0, sizeof *s); s->type = type; s->pos = pos; s->rad = 60; snprintf(s->text, 100, "%s", text); return s;
}
/* a stage with the fields the coda needs; bld only matters for S_TORCH */
static void codaSt(Mission *m, int type, Vector2 pos, const char *text, int guards, int count, int bld, float rad) {
    Stage *s = addStage(m, type, pos, text); s->guards = guards; s->count = count; s->bld = bld; if (rad > 0) s->rad = rad;
}
static void buildStory(void) {
    const char *pre[8] = { "Port","Saint","New","Fort","Lake","Mount","East","Cape" }, *bas[10] = { "Marlow","Haverford","Ashgrove","Brimstone","Calder","Westbrook","Kingsmoor","Dunmere","Ember","Thornfield" };
    const char *ad[8] = { "Ash","Cinder","Hollow","Iron","Pale","Crimson","Gilded","Salt" }, *nn[6] = { "Kings","Wolves","Saints","Jackals","Ravens","Vipers" };
    const char *nk[6] = { "Smokey","Two-Shoes","Ledger","Ash","Match","Sundown" };
    const char *bf[6] = { "Vincent","Alistair","Cornelius","Desmond","Horatio","Lucian" };
    snprintf(CITY, 40, "%s", inGetos ? "Little Getos" : "Tigrisidas");
    snprintf(MIKE, 40, "Mike Zillmann"); snprintf(GBOSS, 40, "Simon Ardent"); snprintf(GRIVAL, 40, "The Velvet Syndicate");
    snprintf(PN, 24, "Dre"); snprintf(PLN, 24, "Smoltz"); snprintf(PNICK, 24, "D");
    snprintf(BOSSF, 24, "Cornelius"); snprintf(BOSS, 48, "Cornelius Pryce");
    snprintf(PARTF, 24, "Vincent"); snprintf(PARTNER, 32, "Vincent Morrow");
    snprintf(RIVAL, 40, "The Ashen Kings"); snprintf(RBOSS, 40, "Julian Vance");
    snprintf(RLT, 40, "Big Tomas Reyes"); snprintf(LT, 40, "Lt. Gordon Hale"); snprintf(LATE, 40, "Frankie Dolan");
    snprintf(VOSSF, 24, "Marguerite"); snprintf(VOSS, 40, "Marguerite Voss"); snprintf(FIRM, 40, "Voss & Kline Construction");
    snprintf(ENFF, 24, "Silas"); snprintf(ENF, 40, "Silas Crane"); snprintf(INSP, 40, "Inspector Tolliver");
    snprintf(REYESF, 24, "Nadia"); snprintf(REYES, 40, "Nadia Okafor");
    snprintf(PITCH, 160, "Fire. Flood. Theft. Death. In %s, it is all covered.", CITY);
    Vector2 hq = doorOf(&bl[hqB]); memset(ms, 0, sizeof ms);
    int bW = pickB(D_IND, 4), bL = pickB(D_RES, 4), bC = pickB(D_DOWN, 4), bChop = pickB(D_IND, 4), bT = pickB(D_DOWN, 5), bR = pickB(D_IND, 5), bDina = pickB(D_RES, 4), bArch = pickB(D_DOWN, 5);
    char t[100]; Mission *m; Stage *s;
    /* 1 */ m = &ms[0]; strcpy(m->title, "Smoke Test"); strcpy(m->giver, BOSSF); m->gpos = hq; m->reward = 500;
    sayl(m->offer, &m->noffer, BOSSF, "%s. Sit. Do you know what we sell here at Daylight Assurance?", PN);
    sayl(m->offer, &m->noffer, PN, "Insurance.");
    sayl(m->offer, &m->noffer, BOSSF, "Peace of mind. And peace of mind has a premium. Today's lesson is about the alternative.");
    sayl(m->offer, &m->noffer, BOSSF, "%s is sitting on a warehouse insured for four times its worth. The fire inspector is a friend of the firm. Go in, light it, walk out.", bl[bW].name);
    sayl(m->offer, &m->noffer, BOSSF, "Do it in daylight if you can. Nobody looks twice at a man in a hi-vis vest at noon.");
    s = addStage(m, S_TORCH, doorOf(&bl[bW]), "Set the fire"); snprintf(s->text, 100, "Torch %s", bl[bW].name); s->bld = bW; s->count = 1; sayl(s->say, &s->nsay, "Tip", "Stand in the marker until the fuel catches. Hold your nerve.");
    s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops"); sayl(s->say, &s->nsay, BOSSF, "Sirens already? Somebody wasn't a friend after all. Lose them.");
    sayl(m->outro, &m->nout, BOSSF, "Smoke on the horizon and not a witness in sight. Lovely work, %s. Five hundred, and a promise: I look after people who look after me.", PN);
    sayl(m->outro, &m->nout, "Narrator", "You should have asked what 'look after' meant.");
    /* 2 */ m = &ms[1]; strcpy(m->title, "Late Payer"); strcpy(m->giver, BOSSF); m->gpos = hq; m->reward = 700;
    sayl(m->offer, &m->noffer, BOSSF, "%s runs the corner deli on %s's block. Three months behind on premiums.", LATE, bl[bL].name);
    sayl(m->offer, &m->noffer, BOSSF, "In our business, being late is a pre-existing condition. Go and... collect.");
    sayl(m->offer, &m->noffer, PN, "He's got family.");
    sayl(m->offer, &m->noffer, BOSSF, "So do we, %s. So do we.", PN);
    s = addStage(m, S_KILL, doorOf(&bl[bL]), "Collect from the late payer"); snprintf(s->text, 100, "Settle %s's account", LATE); s->guards = 2; s->count = 1; sayl(s->say, &s->nsay, "Tip", "Press 1-7 to swap weapons. Visit a gun shop ($ marker) to restock.");
    sayl(m->outro, &m->nout, BOSSF, "A clean claim. Seven hundred. You're getting good at this, and I do mean good.");
    /* 3 */ m = &ms[2]; strcpy(m->title, "Courtesy Vehicle"); strcpy(m->giver, BOSSF); m->gpos = hq; m->reward = 900;
    sayl(m->offer, &m->noffer, BOSSF, "Somebody has been poaching my clients. %s, they call themselves. Cheap suits, cheaper matches.", RIVAL);
    sayl(m->offer, &m->noffer, BOSSF, "One of them borrowed a gold sports coupe from a policyholder of ours. Find it. Drive it to %s. Don't scratch it.", bl[bChop].name);
    s = addStage(m, S_CAR, doorOf(&bl[bC]), "Steal the gold coupe"); s->bld = bC; sayl(s->say, &s->nsay, "Tip", "Press F next to any car to jack it. Space is the handbrake.");
    s = addStage(m, S_DELIVER, doorOf(&bl[bChop]), "Deliver the coupe"); snprintf(s->text, 100, "Deliver the car to %s", bl[bChop].name); s->bld = bChop;
    sayl(m->outro, &m->nout, BOSSF, "Not a scratch. Nine hundred. That's how a professional repays an insult.");
    /* 4 */ m = &ms[3]; strcpy(m->title, "Hostile Takeover"); strcpy(m->giver, BOSSF); m->gpos = hq; m->reward = 1500;
    sayl(m->offer, &m->noffer, BOSSF, "%s have a front at %s. Cheap fire cover, half our rates. I'd call it competition if it weren't so rude.", RIVAL, bl[bT].name);
    sayl(m->offer, &m->noffer, BOSSF, "Their lookouts first, then the building. The fire department is on the payroll, so take your time. Just not too much.");
    s = addStage(m, S_KILL, doorOf(&bl[bT]), "Clear the lookouts"); snprintf(s->text, 100, "Eliminate %s lookouts", RIVAL); s->guards = 3; s->count = 0; sayl(s->say, &s->nsay, "Radio", "Their lookouts wear red. Everything else in that block is a civilian. Try to tell the difference.");
    s = addStage(m, S_TORCH, doorOf(&bl[bT]), "Torch the front"); snprintf(s->text, 100, "Torch %s", bl[bT].name); s->bld = bT;
    s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
    sayl(m->outro, &m->nout, BOSSF, "A skyline with a new smudge on it. Fifteen hundred, %s. Go and spend some of it.", PN);
    /* 5 */ m = &ms[4]; strcpy(m->title, "Competitive Bidding"); strcpy(m->giver, BOSSF); m->gpos = hq; m->reward = 2000;
    sayl(m->offer, &m->noffer, BOSSF, "%s's lieutenant, %s, is holed up at %s. He's been asking questions. About the fires. About me.", RBOSS, RLT, bl[bR].name);
    sayl(m->offer, &m->noffer, BOSSF, "I'd like those questions to stop being asked. Permanently.");
    sayl(m->offer, &m->noffer, PN, "Strange thing to be afraid of, for a man who's never had a bad day.");
    sayl(m->offer, &m->noffer, BOSSF, "Every day is a good day when the sun is shining on you, %s. Make sure it stays that way.", PN);
    s = addStage(m, S_KILL, doorOf(&bl[bR]), "Silence the lieutenant"); snprintf(s->text, 100, "Kill %s and his crew", RLT); s->guards = 4; s->count = 1; sayl(s->say, &s->nsay, "Radio", "%s keeps a shotgun under the counter. Stay mobile.", RLT);
    sayl(m->outro, &m->nout, "Narrator", "As %s hit the pavement, you noticed the Daylight Assurance receipts in his coat. Dated last month. Signed by %s.", RLT, BOSSF);
    sayl(m->outro, &m->nout, "Narrator", "Your phone buzzes. A number you don't know: 'Meet me at %s. Come alone. -%s'", bl[bDina].name, PARTF);
    /* 6 */ m = &ms[5]; strcpy(m->title, "Fine Print"); strcpy(m->giver, PARTF); m->gpos = doorOf(&bl[bDina]); m->reward = 0;
    sayl(m->offer, &m->noffer, PARTF, "You came. Good. I'm %s, from Claims. I've been watching you for a year. I'm sorry.", PARTNER);
    sayl(m->offer, &m->noffer, PARTF, "%s never lost a war. Know why? He invented the other side. Every fire %s ever lit was ours. The protection racket sells cover from fires we start.", RIVAL, RIVAL);
    sayl(m->offer, &m->noffer, PN, "Then why kill their lieutenant?");
    sayl(m->offer, &m->noffer, PARTF, "Because he was figuring it out. And because you were the one who did it. Look at page nine of the file I sent you.");
    sayl(m->offer, &m->noffer, PARTF, "There is a key-man policy on %s '%s' %s. Four million. Accidental death. Beneficiary: Daylight Assurance. It matures tonight.", PN, PNICK, PLN);
    sayl(m->offer, &m->noffer, PARTF, "Down! They're already here.");
    s = addStage(m, S_SURVIVE, bl[bDina].x * 1.f > 0 ? doorOf(&bl[bDina]) : hq, "Survive the ambush"); s->count = 3; strcpy(s->text, "Survive Daylight's hitmen (white suits)"); sayl(s->say, &s->nsay, PARTF, "Hitmen in white suits. Cover is the only good policy tonight!");
    sayl(m->outro, &m->nout, PARTF, "He'll want to clean it up. Get the original ledger from the claims archive at %s. It's all in there. Every name. Every fire.", bl[bArch].name);
    sayl(m->outro, &m->nout, PARTF, "I should have told you sooner, %s. I was scared of what you'd do with it. I'm still scared. That's why I'm still here.", PN);
    /* 7 */ m = &ms[6]; strcpy(m->title, "Material Evidence"); strcpy(m->giver, PARTF); m->gpos = doorOf(&bl[bDina]); m->reward = 2500;
    sayl(m->offer, &m->noffer, PARTF, "The archive is guarded around the clock. White suits again. Take the ledger and get out of the city's sightline.");
    sayl(m->offer, &m->noffer, PARTF, "%s from the police owes me a favor. He'll look the other way till sunrise. After that, you're a name on a list.", LT);
    s = addStage(m, S_GOTO, doorOf(&bl[bArch]), "Reach the claims archive"); snprintf(s->text, 100, "Get to %s", bl[bArch].name); s->rad = 80;
    s = addStage(m, S_KILL, doorOf(&bl[bArch]), "Clear the archive"); strcpy(s->text, "Eliminate the archive guards"); s->guards = 5; s->count = 0;
    s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
    sayl(m->outro, &m->nout, LT, "I've read your ledger, %s. I can't give you a badge, and I can't give you a pardon.", PN);
    sayl(m->outro, &m->nout, LT, "I took their money because my daughter needed surgery. I tell myself that every morning. It doesn't get easier, but it gets quieter.");
    sayl(m->outro, &m->nout, LT, "But the sun's still in the sky and my patrols don't start until it sets. Whatever you're going to do to %s, do it before dusk.", BOSS);
    /* 8 */ m = &ms[7]; strcpy(m->title, "Paid in Full"); strcpy(m->giver, PARTF); m->gpos = doorOf(&bl[bDina]); m->reward = 10000;
    sayl(m->offer, &m->noffer, PARTF, "He's at the top of the Daylight tower with a cup of tea and a stack of paperwork. I'd say you owe him a claim.");
    sayl(m->offer, &m->noffer, PN, "He insured my life. The least I can do is collect.");
    sayl(m->offer, &m->noffer, PARTF, "He'll offer you a promotion. He offers everyone a promotion, right before the policy matures. Don't sit down.");
    s = addStage(m, S_GOTO, hq, "Reach Daylight Assurance"); s->rad = 90; strcpy(s->text, "Go to the Daylight Assurance tower"); sayl(s->say, &s->nsay, PARTF, "Whatever you do, %s: don't die. Not on a policy that big.", PN);
    s = addStage(m, S_KILL, hq, "Collect on the policy"); snprintf(s->text, 100, "Kill %s and his guards", BOSS); s->guards = 7; s->count = 1;
    s = addStage(m, S_ESCAPE, V(0, 0), "Disappear");
    sayl(m->outro, &m->nout, "Narrator", "%s fell with a stack of policies in his hand. None of them were worth the paper.", BOSS);
    sayl(m->outro, &m->nout, "Narrator", "By morning the ledger was on every front page in %s. The fires stopped. The sirens kept coming for a while.", CITY);
    sayl(m->outro, &m->nout, "Narrator", "And the sun came up on a city that finally had to cover its own risks.");
    for (int tries = 0; tries < 800; tries++) { int i = ri(0, nb - 1); if (bl[i].special == 0 && bl[i].kind == D_RES && bl[i].w >= 4) { bl[i].special = 5; snprintf(bl[i].name, 56, "Mercy Pharmacy"); break; } }
    /* ---- chapters 9-12: the aftermath. Chapter 8 closes the Daylight story; these follow the fallout. */
    {
        int bDrop = pickB(D_RES, 4), bWit = pickB(D_RES, 4), bDel = pickB(D_IND, 4), bGet = pickB(D_RES, 4);
        /* 9 */ m = &ms[8]; strcpy(m->title, "Dead Drop"); strcpy(m->giver, PARTF); m->gpos = doorOf(&bl[bDina]); m->reward = 1800;
        sayl(m->offer, &m->noffer, PARTF, "Daylight isn't finished with you. Every midnight a courier leaves a case at %s.", bl[bDrop].name);
        sayl(m->offer, &m->noffer, PN, "And you want me to steal it.");
        sayl(m->offer, &m->noffer, PARTF, "I want you there first. Carbon copies of every claim they ever faked are in that case. Whoever holds it holds the city.");
        s = addStage(m, S_TIMER, doorOf(&bl[bDrop]), "Reach the drop"); s->count = 75; snprintf(s->text, 100, "Reach %s before the courier", bl[bDrop].name); sayl(s->say, &s->nsay, "Tip", "The courier leaves in 75 seconds. Sprint with Shift.");
        s = addStage(m, S_KILL, doorOf(&bl[bDrop]), "Clear the escort"); strcpy(s->text, "Eliminate the courier's escort"); s->guards = 3; s->count = 0;
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, "Narrator", "The case was full of carbon copies. Every fire on the east side, every name, every payout.");
        sayl(m->outro, &m->nout, PARTF, "Keep one copy and burn the rest. The next person who asks won't be as polite as me.");
        /* 10 */ m = &ms[9]; strcpy(m->title, "Witness Protection"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 2200;
        sayl(m->offer, &m->noffer, LT, "A woman on %s saw the warehouse fire start from inside a Daylight van. She has a statement and a very short life expectancy.", bl[bWit].name);
        sayl(m->offer, &m->noffer, PN, "Why not bring her in yourself?");
        sayl(m->offer, &m->noffer, LT, "Because I'm on Daylight's payroll too, %s. Get to her before the white suits do.", PN);
        s = addStage(m, S_GOTO, doorOf(&bl[bWit]), "Reach the witness"); snprintf(s->text, 100, "Get to the witness on %s", bl[bWit].name); s->rad = 80;
        s = addStage(m, S_SURVIVE, doorOf(&bl[bWit]), "Hold the door"); s->count = 3; strcpy(s->text, "Hold the door against the white suits");
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, LT, "She's in protective custody now, %s. So is her statement. So is your name.", PN);
        /* 11 */ m = &ms[10]; strcpy(m->title, "Rush Hour"); strcpy(m->giver, "Mags Kell"); m->gpos = doorOf(&bl[bGet]); m->reward = 2400;
        sayl(m->offer, &m->noffer, "Mags Kell", "Somebody's been running stolen insurance trucks through this city all week. Nobody checks a truck nobody looks at.");
        sayl(m->offer, &m->noffer, "Mags Kell", "I want one parked in my garage before the five o'clock rush. Get it to %s in two and a half minutes.", bl[bDel].name);
        s = addStage(m, S_CAR, doorOf(&bl[bGet]), "Steal the getaway car");
        s = addStage(m, S_TIMER, doorOf(&bl[bDel]), "Deliver the truck"); s->count = 150; s->guards = 1; snprintf(s->text, 100, "Drive to %s in 150 seconds", bl[bDel].name);
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, "Mags Kell", "Forty grand in premiums, parked where it belongs. You drive like somebody nobody's insured.");
        /* 12 */ m = &ms[11]; strcpy(m->title, "Final Claim"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 15000;
        sayl(m->offer, &m->noffer, LT, "Daylight Assurance's headquarters is still standing, %s, and still on the books as insured.", PN);
        sayl(m->offer, &m->noffer, PN, "Then the books are wrong.");
        sayl(m->offer, &m->noffer, LT, "Then fix them. Lobby first, then the tower. Everything inside is insured twice. Once is enough.");
        s = addStage(m, S_KILL, hq, "Clear the lobby"); strcpy(s->text, "Clear Daylight's lobby"); s->guards = 6; s->count = 0;
        s = addStage(m, S_TORCH, hq, "Torch the tower"); snprintf(s->text, 100, "Torch %s", bl[hqB].name); s->bld = hqB;
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, "Narrator", "The Daylight tower burned for three days. The sprinklers were on the premium schedule too.");
        sayl(m->outro, &m->nout, "Narrator", "The city stopped buying the slogan. %s kept driving, and the sun came up on a town that had finally learned to cover its own risks.", PN);
    }
    /* ---- Part Two: Clear Skies (chapters 13-20). Daylight is gone, but the vacuum it left
       behind doesn't stay empty for long. Julian Vance and the Ashen Kings move in on the
       wreckage, and Lt. Hale, Vincent and Mags Kell pull %s back in to finish the job. */
    {
        int bScout = pickB(D_IND, 4);
        int bTruck = pickB(D_RES, 4), bGarage = pickB(D_IND, 4);
        int bLaunder = pickB(D_DOWN, 4);
        int bArch2 = pickB(D_DOWN, 5);
        int bVLt = pickB(D_IND, 5);
        int bCourier2 = pickB(D_RES, 4), bEscort2 = pickB(D_DOWN, 4);
        int bRefuge = pickB(D_RES, 4);
        int bVanceHQ = pickB(D_DOWN, 6);
        Mission *m; Stage *s;
        /* 13 */ m = &ms[12]; strcpy(m->title, "New Management"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 1900;
        sayl(m->offer, &m->noffer, LT, "Daylight's gone quiet, %s, but the streets aren't. %s's people moved into the old warehouses at %s inside a week.", PN, RBOSS, bl[bScout].name);
        sayl(m->offer, &m->noffer, LT, "I need eyes on what they're doing before the Ashen Kings own this city the way %s used to.", BOSS);
        sayl(m->offer, &m->noffer, PN, "You want a scout, or a message?");
        sayl(m->offer, &m->noffer, LT, "Start with a scout. Clear their watchers, and we'll see what they're hiding.");
        s = addStage(m, S_GOTO, doorOf(&bl[bScout]), "Scout the warehouses"); snprintf(s->text, 100, "Get eyes on %s", bl[bScout].name); s->rad = 80;
        s = addStage(m, S_KILL, doorOf(&bl[bScout]), "Clear the watchers"); strcpy(s->text, "Eliminate the Ashen Kings watchers"); s->guards = 3; s->count = 0; sayl(s->say, &s->nsay, "Radio", "Same colours as before. %s never did learn a new trick.", RIVAL);
        sayl(m->outro, &m->nout, LT, "Crates of Daylight paperwork, half-burned. %s is finishing what he started as somebody else's accountant.", RBOSS);
        /* 14 */ m = &ms[13]; strcpy(m->title, "Open Account"); strcpy(m->giver, "Mags Kell"); m->gpos = doorOf(&bl[bTruck]); m->reward = 2100;
        sayl(m->offer, &m->noffer, "Mags Kell", "Vance is rebuilding his fleet out of a lot on %s. One of those trucks has my name on it, %s.", bl[bTruck].name, PN);
        sayl(m->offer, &m->noffer, "Mags Kell", "Get it to my garage at %s before his drivers notice it's gone.", bl[bGarage].name);
        s = addStage(m, S_CAR, doorOf(&bl[bTruck]), "Steal the truck"); sayl(s->say, &s->nsay, "Tip", "Press F to jack it, Space for the handbrake.");
        s = addStage(m, S_DELIVER, doorOf(&bl[bGarage]), "Deliver the truck"); snprintf(s->text, 100, "Deliver the truck to %s", bl[bGarage].name); s->bld = bGarage;
        sayl(m->outro, &m->nout, "Mags Kell", "One less truck for the Kings, one more favour for you. Keep pulling that thread, %s.", PN);
        /* 15 */ m = &ms[14]; strcpy(m->title, "Underwriting"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 2600;
        sayl(m->offer, &m->noffer, LT, "%s is laundering the fleet's takings through a 'currency exchange' at %s. No permits, no questions.", RBOSS, bl[bLaunder].name);
        sayl(m->offer, &m->noffer, LT, "Burn it down and his books go with it. Cops will come running, so be quick.");
        s = addStage(m, S_TORCH, doorOf(&bl[bLaunder]), "Torch the exchange"); snprintf(s->text, 100, "Torch %s", bl[bLaunder].name); s->bld = bLaunder; s->count = 1; sayl(s->say, &s->nsay, "Tip", "Hold your nerve in the marker until the fire catches.");
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, LT, "Another smudge on the skyline. %s is running out of places to hide his money, %s.", RBOSS, PN);
        /* 16 */ m = &ms[15]; strcpy(m->title, "Audit"); strcpy(m->giver, PARTF); m->gpos = doorOf(&bl[bDina]); m->reward = 2900;
        sayl(m->offer, &m->noffer, PARTF, "The old claims archive wasn't the only one, %s. Vance kept a second ledger at %s, in case Daylight ever turned on him.", PN, bl[bArch2].name);
        sayl(m->offer, &m->noffer, PARTF, "If it names every cop and judge on his payroll, we can finish this without burning down the whole city.");
        s = addStage(m, S_GOTO, doorOf(&bl[bArch2]), "Reach the second archive"); snprintf(s->text, 100, "Get to %s", bl[bArch2].name); s->rad = 80;
        s = addStage(m, S_KILL, doorOf(&bl[bArch2]), "Clear the archive"); strcpy(s->text, "Eliminate the archive guards"); s->guards = 4; s->count = 0;
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, PARTF, "Every bribe %s ever paid, in his own handwriting. This is worse for him than any fire.", RBOSS);
        /* 17 */ m = &ms[16]; strcpy(m->title, "Loss Adjuster"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 3400;
        sayl(m->offer, &m->noffer, LT, "%s runs Vance's muscle out of %s now. Take him off the board and the Kings lose their teeth.", RLT, bl[bVLt].name);
        sayl(m->offer, &m->noffer, PN, "Thought I already settled his account.");
        sayl(m->offer, &m->noffer, LT, "His cousin. Same name, same job, worse temper. Family business, %s.", PN);
        s = addStage(m, S_KILL, doorOf(&bl[bVLt]), "Take down the new enforcer"); snprintf(s->text, 100, "Kill %s's enforcer and his crew", RBOSS); s->guards = 4; s->count = 1; sayl(s->say, &s->nsay, "Radio", "He learned from his cousin's mistakes. Expect more guns, not more sense.");
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, LT, "Vance just lost the only man who could keep his crews in line. He'll come looking for you himself soon.");
        /* 18 */ m = &ms[17]; strcpy(m->title, "Full Coverage"); strcpy(m->giver, "Mags Kell"); m->gpos = doorOf(&bl[bCourier2]); m->reward = 3100;
        sayl(m->offer, &m->noffer, "Mags Kell", "Vance is moving his cash reserve tonight before we can touch it. One courier, one window, %s.", PN);
        sayl(m->offer, &m->noffer, "Mags Kell", "Catch him at %s before he reaches the drop, then deal with whoever he brought along.", bl[bEscort2].name);
        s = addStage(m, S_TIMER, doorOf(&bl[bEscort2]), "Catch the courier"); s->count = 80; snprintf(s->text, 100, "Reach %s before the courier", bl[bEscort2].name); sayl(s->say, &s->nsay, "Tip", "Sprint with Shift, or take a car for the distance.");
        s = addStage(m, S_KILL, doorOf(&bl[bEscort2]), "Clear the escort"); strcpy(s->text, "Eliminate the courier's escort"); s->guards = 3; s->count = 0;
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, "Mags Kell", "Vance's war chest, gone in one night. He's going to be a very angry, very broke man.");
        /* 19 */ m = &ms[18]; strcpy(m->title, "Act of God"); strcpy(m->giver, PARTF); m->gpos = doorOf(&bl[bDina]); m->reward = 3600;
        sayl(m->offer, &m->noffer, PARTF, "Vance knows it's you, %s. He sent what's left of the white suits and his own crew after the people helping you.", PN);
        sayl(m->offer, &m->noffer, PARTF, "Get to the safehouse at %s and hold the line until I can get everyone out.", bl[bRefuge].name);
        s = addStage(m, S_GOTO, doorOf(&bl[bRefuge]), "Reach the safehouse"); snprintf(s->text, 100, "Get to %s", bl[bRefuge].name); s->rad = 80;
        s = addStage(m, S_SURVIVE, doorOf(&bl[bRefuge]), "Hold the line"); s->count = 4; strcpy(s->text, "Survive Vance's crew"); sayl(s->say, &s->nsay, PARTF, "They'll keep coming until they run out of men. Keep moving, keep cover.");
        sayl(m->outro, &m->nout, PARTF, "They're not coming back from that. Vance just spent his last reserves trying to save face, %s.", PN);
        /* 20 */ m = &ms[19]; strcpy(m->title, "Clear Skies"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 18000;
        sayl(m->offer, &m->noffer, LT, "%s is barricaded in the old Vance Holdings tower at %s with whatever's left of his crew.", RBOSS, bl[bVanceHQ].name);
        sayl(m->offer, &m->noffer, PN, "One tower down already this year. What's one more.");
        sayl(m->offer, &m->noffer, LT, "Clear it, torch it if you have to, and get out. This time there's no claim to collect on the other end. It just has to be over.");
        s = addStage(m, S_KILL, doorOf(&bl[bVanceHQ]), "Clear the tower"); snprintf(s->text, 100, "Kill %s and his crew", RBOSS); s->guards = 6; s->count = 1; sayl(s->say, &s->nsay, "Radio", "%s doesn't run. He never had anywhere better to be.", RBOSS);
        s = addStage(m, S_TORCH, doorOf(&bl[bVanceHQ]), "Torch the tower"); snprintf(s->text, 100, "Torch %s", bl[bVanceHQ].name); s->bld = bVanceHQ;
        s = addStage(m, S_ESCAPE, V(0, 0), "Disappear for good");
        sayl(m->outro, &m->nout, "Narrator", "Two towers, two empires, one city left standing between them.");
        sayl(m->outro, &m->nout, "Narrator", "%s drove out past the harbour as the second fire of the year lit up the water, and didn't look back at %s again.", PN, CITY);
        sayl(m->outro, &m->nout, "Narrator", "Whatever came next for %s, it came without a slogan on a billboard telling them it was covered.", CITY);
    }
    /* ---- Part Three: Load Bearing (chapters 21-30). The insurance racket is dead, but the
       real estate underneath it isn't. Marguerite Voss and Voss & Kline Construction have
       been condemning and "accidentally" collapsing buildings across the city for the payout
       and the land underneath -- a different kind of fraud with the same old appetite. */
    {
        int bSite = pickB(D_IND, 5), bOffice = pickB(D_DOWN, 4), bBribe = pickB(D_RES, 4), bGarage3 = pickB(D_IND, 4);
        int bCondemn = pickB(D_RES, 5), bInspOff = pickB(D_DOWN, 4);
        int bCollapse = pickB(D_DOWN, 5), bCourt = pickB(D_DOWN, 5), bTower3 = pickB(D_DOWN, 6);
        Mission *m; Stage *s;
        /* 21 */ m = &ms[20]; strcpy(m->title, "Ground Floor"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 2800;
        sayl(m->offer, &m->noffer, LT, "New player in town, %s. %s has been buying up condemned blocks all over %s and nobody's asking why they're condemned.", PN, FIRM, CITY);
        sayl(m->offer, &m->noffer, LT, "A woman named %s runs it. Her site at %s is as good a place as any to start asking questions.", VOSS, bl[bSite].name);
        sayl(m->offer, &m->noffer, PN, "You want me to ask nicely?");
        sayl(m->offer, &m->noffer, LT, "I want you to ask at all. Her site guards don't take kindly to either.");
        s = addStage(m, S_GOTO, doorOf(&bl[bSite]), "Scout the construction site"); snprintf(s->text, 100, "Get eyes on %s", bl[bSite].name); s->rad = 80;
        s = addStage(m, S_KILL, doorOf(&bl[bSite]), "Clear the site guards"); strcpy(s->text, "Eliminate the site guards"); s->guards = 3; s->count = 0; sayl(s->say, &s->nsay, "Radio", "Hard hats, harder attitudes. Standard issue for %s.", FIRM);
        sayl(m->outro, &m->nout, LT, "Blueprints stamped 'condemned' before the first brick was ever laid. %s isn't building anything, %s. She's harvesting.", VOSS, PN);
        /* 22 */ m = &ms[21]; strcpy(m->title, "Paper Trail"); strcpy(m->giver, PARTF); m->gpos = doorOf(&bl[bDina]); m->reward = 3000;
        sayl(m->offer, &m->noffer, PARTF, "Her real books are in a locked office at %s, not the site trailer. Get in and out without waking the whole floor.", bl[bOffice].name);
        sayl(m->offer, &m->noffer, PARTF, "One alarm and you're explaining yourself to a lot more than a night watchman.");
        s = addStage(m, S_STEALTH, doorOf(&bl[bOffice]), "Reach the locked office unseen"); snprintf(s->text, 100, "Slip past security at %s", bl[bOffice].name); s->guards = 4; s->rad = 70; sayl(s->say, &s->nsay, "Tip", "Guards wake if you get too close or too loud. A wide circle beats a straight line.");
        sayl(m->outro, &m->nout, PARTF, "Every condemned block cross-referenced with a payout. %s isn't collapsing buildings, %s. She's demolishing them on a schedule.", VOSS, PN);
        /* 23 */ m = &ms[22]; strcpy(m->title, "Runaway"); strcpy(m->giver, "Mags Kell"); m->gpos = doorOf(&bl[bBribe]); m->reward = 3200;
        sayl(m->offer, &m->noffer, "Mags Kell", "%s pays her inspectors in cash, %s, and the cash just left %s in the back of a delivery van.", VOSS, PN, bl[bBribe].name);
        sayl(m->offer, &m->noffer, "Mags Kell", "Run it down before it reaches the bank. Whatever's in those envelopes has names on it.");
        s = addStage(m, S_CHASE, doorOf(&bl[bBribe]), "Run down the bribe van"); s->count = 55; strcpy(s->text, "Force the van to stop before it escapes"); sayl(s->say, &s->nsay, "Tip", "Get a car and ram it until it can't keep moving. It won't last forever at that speed.");
        sayl(m->outro, &m->nout, "Mags Kell", "Envelopes for half the inspectors on the east side. %s bought this city cheap, one bribe at a time.", VOSS);
        /* 24 */ m = &ms[23]; strcpy(m->title, "Load Bearing"); strcpy(m->giver, REYESF); m->gpos = doorOf(&bl[bCondemn]); m->reward = 3500;
        sayl(m->offer, &m->noffer, REYESF, "I'm %s. I signed off on three of %s's condemnations before I understood what I was really signing.", REYES, VOSS);
        sayl(m->offer, &m->noffer, REYESF, "The building at %s isn't close to failing. I can prove it, but I need someone to get me inside past her crew first.", bl[bCondemn].name);
        sayl(m->offer, &m->noffer, PN, "And if I say no?");
        sayl(m->offer, &m->noffer, REYESF, "Then she tears it down Thursday with the tenants' furniture still inside. Please.");
        s = addStage(m, S_GOTO, doorOf(&bl[bCondemn]), "Escort Nadia to the building"); snprintf(s->text, 100, "Get to %s", bl[bCondemn].name); s->rad = 80;
        s = addStage(m, S_RIG, doorOf(&bl[bCondemn]), "Document the structure"); s->count = 3; strcpy(s->text, "Rig survey markers around the building"); sayl(s->say, &s->nsay, REYESF, "Hold position at each marker. I need steady readings, not fast ones.");
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, REYESF, "Sound as a bank vault. %s is going to kill a building that didn't need killing, %s, and I have the numbers to prove it.", bl[bCondemn].name, PN);
        /* 25 */ m = &ms[24]; strcpy(m->title, "Hold the Site"); strcpy(m->giver, REYESF); m->gpos = doorOf(&bl[bCondemn]); m->reward = 3800;
        sayl(m->offer, &m->noffer, REYESF, "%s found out I talked. She's sending %s and a demolition crew to finish the job early, readings or not.", VOSS, ENF);
        sayl(m->offer, &m->noffer, REYESF, "If that building comes down with my evidence still inside, none of this matters. Hold them off.");
        s = addStage(m, S_DEFEND, doorOf(&bl[bCondemn]), "Protect the building"); s->count = 3; s->guards = 3; strcpy(s->text, "Defend the condemned building from Voss's crew"); sayl(s->say, &s->nsay, "Radio", "They're not here to talk. Keep them away from the structure.");
        sayl(m->outro, &m->nout, REYESF, "Still standing, and so am I. %s isn't going to forgive either of those things.", VOSS);
        /* 26 */ m = &ms[25]; strcpy(m->title, "Inspector's Cut"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 4000;
        sayl(m->offer, &m->noffer, LT, "%s signs every condemnation %s needs and takes a cut on every one. He's booked a flight out of %s tonight.", INSP, VOSS, CITY);
        sayl(m->offer, &m->noffer, LT, "His office at %s has the originals, not copies. Get there before his car does.", bl[bInspOff].name);
        s = addStage(m, S_TIMER, doorOf(&bl[bInspOff]), "Beat the inspector to his office"); s->count = 90; snprintf(s->text, 100, "Reach %s before %s leaves", bl[bInspOff].name, INSP); sayl(s->say, &s->nsay, "Tip", "A stolen car will close the distance faster than running.");
        s = addStage(m, S_KILL, doorOf(&bl[bInspOff]), "Deal with his escort"); strcpy(s->text, "Eliminate the inspector's hired guns"); s->guards = 3; s->count = 0;
        sayl(m->outro, &m->nout, LT, "Signed condemnations for buildings that never failed an inspection in their lives. %s just became a very unpopular man wherever he's landing.", INSP);
        /* 27 */ m = &ms[26]; strcpy(m->title, "Cave In"); strcpy(m->giver, REYESF); m->gpos = doorOf(&bl[bCondemn]); m->reward = 4400;
        sayl(m->offer, &m->noffer, REYESF, "%s moved up the demolition at %s to tonight, charges and all, to bury the one piece of evidence she can't buy back: you.", VOSS, bl[bCollapse].name);
        sayl(m->offer, &m->noffer, REYESF, "Get out from under it. I can't lose both the building and you in the same night.");
        s = addStage(m, S_GOTO, doorOf(&bl[bCollapse]), "Reach the condemned tower"); snprintf(s->text, 100, "Get to %s", bl[bCollapse].name); s->rad = 80;
        s = addStage(m, S_SURVIVE, doorOf(&bl[bCollapse]), "Survive the collapse crew"); s->count = 3; strcpy(s->text, "Survive Voss's demolition crew"); sayl(s->say, &s->nsay, "Radio", "Charges are already set. Worry about the men with guns before you worry about the building.");
        s = addStage(m, S_ESCAPE, V(0, 0), "Get clear before it comes down");
        sayl(m->outro, &m->nout, REYESF, "I heard it fall from six blocks away. You weren't under it. That's the only part of tonight that went right.", PN);
        /* 28 */ m = &ms[27]; strcpy(m->title, "Insurance Fraud"); strcpy(m->giver, "Mags Kell"); m->gpos = doorOf(&bl[bGarage3]); m->reward = 4700;
        sayl(m->offer, &m->noffer, "Mags Kell", "%s's own ledger is leaving the city in an armored car tonight, %s. Everything she's done, everyone she's paid.", VOSS, PN);
        sayl(m->offer, &m->noffer, "Mags Kell", "Run it off the road before it crosses the bridge. After that it's someone else's jurisdiction.");
        s = addStage(m, S_CHASE, doorOf(&bl[bGarage3]), "Run down the armored car"); s->count = 70; strcpy(s->text, "Force the armored car to stop"); sayl(s->say, &s->nsay, "Tip", "It's built heavier than the bribe van was. Keep ramming.");
        s = addStage(m, S_ESCAPE, V(0, 0), "Lose the cops");
        sayl(m->outro, &m->nout, "Mags Kell", "Her whole operation, in a lockbox on the back seat. %s is about to have a very bad morning, %s.", VOSS, PN);
        /* 29 */ m = &ms[28]; strcpy(m->title, "Foundation"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 5200;
        sayl(m->offer, &m->noffer, LT, "Nadia's testifying against %s at %s today. %s isn't the type to let a hearing go the way it should.", VOSS, bl[bCourt].name, VOSSF);
        sayl(m->offer, &m->noffer, LT, "She's sent %s to make sure Nadia never reaches the stand. Get there first and keep it that way.", ENF);
        s = addStage(m, S_DEFEND, doorOf(&bl[bCourt]), "Protect the courthouse"); s->count = 4; s->guards = 3; strcpy(s->text, "Defend the courthouse until Nadia testifies"); sayl(s->say, &s->nsay, "Radio", "%s leads this one personally. He won't stop on his own.", ENF);
        s = addStage(m, S_KILL, doorOf(&bl[bCourt]), "Take down Silas Crane"); snprintf(s->text, 100, "Kill %s", ENF); s->guards = 0; s->count = 1; sayl(s->say, &s->nsay, "Tip", "He'll hang back behind his crew until they thin out. Don't let him run.");
        sayl(m->outro, &m->nout, LT, "Nadia testified with the dust still on her jacket. %s is going to spend a long time explaining herself to a judge now.", VOSS);
        /* 30 */ m = &ms[29]; strcpy(m->title, "Topping Out"); strcpy(m->giver, LT); m->gpos = hq; m->reward = 20000;
        sayl(m->offer, &m->noffer, LT, "%s barricaded herself on the top floor of her own tower at %s. Says she'll burn every record in the building before she hands over a page.", VOSS, bl[bTower3].name);
        sayl(m->offer, &m->noffer, PN, "Funny. That used to be somebody else's move.");
        sayl(m->offer, &m->noffer, LT, "Clear it floor by floor if you have to. This is the last name on the list, %s. Make it count.", PN);
        s = addStage(m, S_KILL, doorOf(&bl[bTower3]), "Clear the tower"); snprintf(s->text, 100, "Kill %s and her crew", VOSS); s->guards = 6; s->count = 1; sayl(s->say, &s->nsay, "Radio", "%s doesn't believe anyone can reach the top floor. Prove her wrong.", VOSS);
        s = addStage(m, S_TORCH, doorOf(&bl[bTower3]), "Burn the records"); snprintf(s->text, 100, "Torch %s", bl[bTower3].name); s->bld = bTower3;
        s = addStage(m, S_ESCAPE, V(0, 0), "Disappear for good");
        sayl(m->outro, &m->nout, "Narrator", "Three empires in one year, and %s walked out of all three fires.", PN);
        sayl(m->outro, &m->nout, "Narrator", "%s stopped condemning buildings that didn't need it, mostly because there was nobody left at the top to sign the order.", FIRM);
        sayl(m->outro, &m->nout, "Narrator", "The city kept standing, which, in %s, had started to feel like the whole point.", CITY);
    }
    /* ---- Little Getos coda (chapters 31-50, indices CODA0..NCH-1). Only reachable by going north
       with the cash for it and choosing to stay in crime. Mike Zillmann runs these jobs. The last one
       ends with Dre shot dead (finishMission -> deathCutStart in cutscene.c). */
    {
        int cA = pickB(D_DOWN, 4), cB = pickB(D_RES, 5), cC = pickB(D_IND, 4), cD = pickB(D_DOWN, 6), cE = pickB(D_RES, 6), cF = pickB(D_DOWN, 5);
        Mission *m; char t2[100];
        /* 30 */ m = &ms[30]; strcpy(m->title, "Lakeside Pickup"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cA]); m->reward = 6000;
        sayl(m->offer, &m->noffer, MIKE, "I'm Mike Zillmann. Heard you came north with a clean name and a dirty past. Same as me.");
        sayl(m->offer, &m->noffer, MIKE, "A courier collects cash from a lakeside villa at %s tonight. I want that cash.", bl[cA].name);
        sayl(m->offer, &m->noffer, PN, "Lakeside villas. Not my usual neighbourhood.");
        sayl(m->offer, &m->noffer, MIKE, "Nothing up here is anybody's usual neighbourhood. Adjust.");
        codaSt(m, S_GOTO, doorOf(&bl[cA]), "Get to the lakeside villa", 0, 0, 0, 80);
        codaSt(m, S_CHASE, doorOf(&bl[cA]), "Run down the courier's car", 0, 40, 0, 60);
        sayl(m->outro, &m->nout, MIKE, "Stay with me and you'll stop asking what anything costs.");
        /* 31 */ m = &ms[31]; strcpy(m->title, "Velvet Rope"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cB]); m->reward = 7000;
        sayl(m->offer, &m->noffer, MIKE, "%s's man runs the Velvet Rope at %s. He's skimming from his own guests.", GBOSS, bl[cB].name);
        sayl(m->offer, &m->noffer, PN, "And we just walk in?");
        sayl(m->offer, &m->noffer, MIKE, "We walk in past the door staff, take the money, and leave before the bass drops.");
        codaSt(m, S_STEALTH, doorOf(&bl[cB]), "Slip past the door staff", 4, 0, 0, 70);
        codaSt(m, S_KILL, doorOf(&bl[cB]), "Clear the VIP lounge", 4, 0, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "Cash on the table and nobody bleeding in the photos. That's a good night.");
        /* 32 */ m = &ms[32]; strcpy(m->title, "Penthouse Guests"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cD]); m->reward = 7500;
        sayl(m->offer, &m->noffer, MIKE, "A broker is holding a private auction in the penthouse at %s. Bodyguards included.", bl[cD].name);
        sayl(m->offer, &m->noffer, MIKE, "Buyers come in, the bodyguards stay behind. Your job is the broker.");
        codaSt(m, S_GOTO, doorOf(&bl[cD]), "Get to the penthouse lobby", 0, 0, 0, 80);
        codaSt(m, S_KILL, doorOf(&bl[cD]), "Kill the broker and his guards", 5, 1, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "The broker's wallet is ours now. Half of it was stolen from the people he sold to.");
        /* 33 */ m = &ms[33]; strcpy(m->title, "Gold Coast Delivery"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cE]); m->reward = 8000;
        sayl(m->offer, &m->noffer, MIKE, "A parcel is waiting at %s. Pick it up and get it to the marina before the sun comes up.", bl[cE].name);
        sayl(m->offer, &m->noffer, PN, "What's in it?");
        sayl(m->offer, &m->noffer, MIKE, "Your cut. Don't open it.");
        codaSt(m, S_GOTO, doorOf(&bl[cE]), "Pick up the parcel", 0, 0, 0, 80);
        codaSt(m, S_SURVIVE, doorOf(&bl[cE]), "Hold the delivery route", 0, 3, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "Delivered. The parcel is a watch that costs more than your first car. You're learning.");
        /* 34 */ m = &ms[34]; strcpy(m->title, "Valet Problem"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cA]); m->reward = 8000;
        sayl(m->offer, &m->noffer, MIKE, "A valet at the marina just drove off in a Maybach that isn't his. Find it before the owner does.");
        codaSt(m, S_CHASE, doorOf(&bl[cA]), "Chase the valet's stolen Maybach", 0, 50, 0, 60);
        codaSt(m, S_ESCAPE, V(0, 0), "Lose the cops", 0, 0, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "Keep the car, drop the owner's name. Nobody up here reports a theft they can explain.");
        /* 35 */ m = &ms[35]; strcpy(m->title, "Silent Partner"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cF]); m->reward = 8500;
        sayl(m->offer, &m->noffer, MIKE, "%s keeps the books for the Velvet Syndicate in an office at %s. Two guards, one ledger.", GRIVAL, bl[cF].name);
        sayl(m->offer, &m->noffer, MIKE, "Get the ledger before their accountant finishes his coffee.");
        codaSt(m, S_STEALTH, doorOf(&bl[cF]), "Reach the partner's office unseen", 3, 0, 0, 70);
        codaSt(m, S_TIMER, doorOf(&bl[cF]), "Take the ledger before the clock runs out", 0, 75, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "Every name in that ledger owes somebody up here. Now they owe us.");
        /* 36 */ m = &ms[36]; strcpy(m->title, "Cold Harbour"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cC]); m->reward = 9000;
        sayl(m->offer, &m->noffer, MIKE, "The Syndicate is stashing product in a harbour warehouse at %s. Take it and hold it for us.", bl[cC].name);
        codaSt(m, S_GOTO, doorOf(&bl[cC]), "Reach the harbour warehouse", 0, 0, 0, 80);
        codaSt(m, S_DEFEND, doorOf(&bl[cC]), "Hold the harbour warehouse", 3, 3, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "Cold water, cold product, and a warehouse that's ours until somebody louder shows up.");
        /* 37 */ m = &ms[37]; strcpy(m->title, "Chandelier"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cA]); m->reward = 9000;
        sayl(m->offer, &m->noffer, MIKE, "A gallery opening at %s, a very expensive chandelier, and a very cheap set of support beams.", bl[cA].name);
        sayl(m->offer, &m->noffer, PN, "You want me to drop the chandelier on somebody?");
        sayl(m->offer, &m->noffer, MIKE, "I want them to remember the night the chandelier fell.");
        codaSt(m, S_RIG, doorOf(&bl[cA]), "Rig the gallery's support beams", 0, 3, 0, 0);
        codaSt(m, S_ESCAPE, V(0, 0), "Get out before the lights go", 0, 0, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "The chandelier hit the floor, the guests hit the exits, and the insurance company wrote a very long letter.");
        /* 38 */ m = &ms[38]; strcpy(m->title, "Rooftop Stakeout"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cD]); m->reward = 9500;
        sayl(m->offer, &m->noffer, MIKE, "A handoff happens on the roof at %s tonight. I need the people on that roof to stay on that roof.", bl[cD].name);
        codaSt(m, S_GOTO, doorOf(&bl[cD]), "Get to the rooftop", 0, 0, 0, 80);
        codaSt(m, S_SURVIVE, doorOf(&bl[cD]), "Hold the rooftop until the handoff", 0, 3, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "Handoff complete. Our side got the money, theirs got a view of the city.");
        /* 39 */ m = &ms[39]; strcpy(m->title, "Hot Wire"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cB]); m->reward = 9500;
        sayl(m->offer, &m->noffer, MIKE, "An armoured SUV is crossing the bridge with the Syndicate's payroll in the back. Stop it.");
        codaSt(m, S_CHASE, doorOf(&bl[cB]), "Force the armoured SUV off the bridge", 0, 60, 0, 60);
        codaSt(m, S_ESCAPE, V(0, 0), "Lose the cops", 0, 0, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "Payroll for half the Syndicate in one open trunk. They'll be paying us back for a while.");
        /* 40 */ m = &ms[40]; strcpy(m->title, "The Vale Estate"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cB]); m->reward = 10000;
        sayl(m->offer, &m->noffer, MIKE, "%s's crew found out we took the payroll. They're coming for the Vale estate's gate tonight.", GRIVAL);
        sayl(m->offer, &m->noffer, MIKE, "Hold the estate grounds. Once they stop coming, we're done.");
        codaSt(m, S_GOTO, doorOf(&bl[cB]), "Approach the Vale estate gate", 0, 0, 0, 80);
        codaSt(m, S_DEFEND, doorOf(&bl[cB]), "Defend the estate grounds", 4, 4, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "The gate held. The grounds are a mess. Nobody up here will say a word about it.");
        /* 41 */ m = &ms[41]; strcpy(m->title, "Night Shift"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cC]); m->reward = 10000;
        sayl(m->offer, &m->noffer, MIKE, "The night crew at %s takes the same walk every night. Tonight they'll find us waiting.", bl[cC].name);
        codaSt(m, S_GOTO, doorOf(&bl[cC]), "Get to the night crew's route", 0, 0, 0, 80);
        codaSt(m, S_SURVIVE, doorOf(&bl[cC]), "Survive the night crew", 0, 4, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "A long night, and nobody on our side went home in a bag. That's the job.");
        /* 42 */ m = &ms[42]; strcpy(m->title, "Quiet Money"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cE]); m->reward = 10500;
        sayl(m->offer, &m->noffer, MIKE, "The Syndicate's vault at %s is in a building where nobody has been allowed to sleep for a week.", bl[cE].name);
        sayl(m->offer, &m->noffer, PN, "Quiet, then.");
        sayl(m->offer, &m->noffer, MIKE, "Quiet is the only way we get out of this one.");
        codaSt(m, S_STEALTH, doorOf(&bl[cE]), "Crack the vault in silence", 4, 0, 0, 70);
        codaSt(m, S_ESCAPE, V(0, 0), "Get clear before the alarm", 0, 0, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "Not a single shot fired, and the vault door still closes perfectly. Crime's a craft, D.");
        /* 43 */ m = &ms[43]; strcpy(m->title, "Fire Sale"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cF]); m->reward = 11000;
        sayl(m->offer, &m->noffer, MIKE, "The Syndicate is moving product out of %s before the insurance clock runs out. We torch it first.", bl[cF].name);
        codaSt(m, S_GOTO, doorOf(&bl[cF]), "Get to the warehouse", 0, 0, 0, 80);
        snprintf(t2, 100, "Torch %s", bl[cF].name);
        codaSt(m, S_TORCH, doorOf(&bl[cF]), t2, 0, 0, cF, 0);
        codaSt(m, S_ESCAPE, V(0, 0), "Disappear before the fire trucks", 0, 0, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "The warehouse is ash, the product is ash, and the paperwork is the kind of ash nobody can read.");
        /* 44 */ m = &ms[44]; strcpy(m->title, "Gilded Cage"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cD]); m->reward = 11000;
        sayl(m->offer, &m->noffer, MIKE, "%s lives behind gold railings at %s. He's the one who ordered the Vale estate hit.", GBOSS, bl[cD].name);
        sayl(m->offer, &m->noffer, MIKE, "Get him alone. He'll hang around his bodyguards like they're furniture.");
        snprintf(t2, 100, "Kill %s and his guards", GBOSS);
        codaSt(m, S_GOTO, doorOf(&bl[cD]), "Get past the gold railings", 0, 0, 0, 80);
        codaSt(m, S_KILL, doorOf(&bl[cD]), t2, 6, 1, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "%s hit the floor in his own gold cage. I'd call that poetic if I wrote the poetry.", GBOSS);
        /* 45 */ m = &ms[45]; strcpy(m->title, "Long Shadows"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cA]); m->reward = 11500;
        sayl(m->offer, &m->noffer, MIKE, "One of the Syndicate's runners is driving his shadow route out past the lake tonight.");
        codaSt(m, S_GOTO, doorOf(&bl[cA]), "Reach the shadow route", 0, 0, 0, 80);
        codaSt(m, S_CHASE, doorOf(&bl[cA]), "Run down the Syndicate runner", 0, 60, 0, 60);
        sayl(m->outro, &m->nout, MIKE, "Long shadows, short memories. He won't be telling anyone where he was going now.");
        /* 46 */ m = &ms[46]; strcpy(m->title, "Ten Percent"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cB]); m->reward = 12000;
        sayl(m->offer, &m->noffer, MIKE, "The Syndicate takes ten percent off every shop on the boardwalk. Their collectors meet at %s on Fridays.", bl[cB].name);
        sayl(m->offer, &m->noffer, MIKE, "Clear the collectors, then plant bugs in the office so we can hear where the money goes.");
        codaSt(m, S_KILL, doorOf(&bl[cB]), "Clear the Syndicate's collectors", 3, 0, 0, 0);
        codaSt(m, S_RIG, doorOf(&bl[cE]), "Plant the bugs in the collection office", 0, 2, 0, 0);
        codaSt(m, S_ESCAPE, V(0, 0), "Lose the cops", 0, 0, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "Ten percent of ten percent. We're on the books now, and so is everybody who paid.");
        /* 47 */ m = &ms[47]; strcpy(m->title, "The Other Side of the Lake"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cC]); m->reward = 12500;
        sayl(m->offer, &m->noffer, MIKE, "They're moving the money across the lake on a dock at %s. Keep it from leaving the shore.", bl[cC].name);
        codaSt(m, S_GOTO, doorOf(&bl[cC]), "Get to the lakeside dock", 0, 0, 0, 80);
        codaSt(m, S_DEFEND, doorOf(&bl[cC]), "Hold the lakeside dock", 4, 3, 0, 0);
        codaSt(m, S_CHASE, doorOf(&bl[cC]), "Run down the getaway car", 0, 70, 0, 60);
        sayl(m->outro, &m->nout, MIKE, "The lake is calm again. Our money's dry, theirs is in the water.");
        /* 48 */ m = &ms[48]; strcpy(m->title, "Crossfire"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cD]); m->reward = 13000;
        sayl(m->offer, &m->noffer, MIKE, "%s's last enforcers are coming down the boulevard at %s. Everything from here on is crossfire.", GRIVAL, bl[cD].name);
        sayl(m->offer, &m->noffer, MIKE, "Hold the street until they run out of bullets, then finish the last of them.");
        codaSt(m, S_SURVIVE, doorOf(&bl[cD]), "Hold the crossfire", 0, 4, 0, 0);
        snprintf(t2, 100, "Kill %s's last enforcer", GRIVAL);
        codaSt(m, S_KILL, doorOf(&bl[cD]), t2, 4, 1, 0, 0);
        sayl(m->outro, &m->nout, MIKE, "The boulevard is quiet. Somewhere up the hill, somebody is writing a very short apology.");
        /* 49 */ m = &ms[49]; strcpy(m->title, "Dre's Last Job"); strcpy(m->giver, MIKE); m->gpos = doorOf(&bl[cA]); m->reward = 15000;
        sayl(m->offer, &m->noffer, MIKE, "This is the last one, D. %s wants to talk to you on the pier at the marina. He wants the whole thing ended there.", GBOSS);
        sayl(m->offer, &m->noffer, PN, "And you?");
        sayl(m->offer, &m->noffer, MIKE, "I'll be right next to you. That's the plan.");
        codaSt(m, S_GOTO, doorOf(&bl[cA]), "Get to the marina pier", 0, 0, 0, 80);
        snprintf(t2, 100, "Kill %s's man on the pier", GBOSS);
        codaSt(m, S_KILL, doorOf(&bl[cA]), t2, 5, 1, 0, 0);
        codaSt(m, S_ESCAPE, V(0, 0), "Get clear", 0, 0, 0, 0);
        /* no outro: finishing this job ends Dre's story (see finishMission) */
    }
    (void)t;
}

static void makeTalk(Ped *q, char out[][240], int *n) {
    char t[220]; *n = 0; uint32_t r = q->talk; const char *jobs[8] = { "baker","tram driver","night nurse","stock clerk","locksmith","teacher","bartender","courier" };
    const char *beefs[6] = { "My landlord says the building is 'inherently flammable'. It's brick.","The rent on my shop is up again.","I haven't slept since the sirens started.","My dog won't walk past the harbour any more.","I miss when the streets felt calm.","Every price in this city doubled once Daylight came to town." };
    const char *you[6] = { "Just passing through.","Keep it quiet.","Stay safe.","Heard.","Noted.","Take care of yourself." };
    int mood = (int)(r % 7);
    if (r % 4 == 0 && pl.heat <= 0) {
        static const char *pool[28] = {
            "The Crimson Vipers have been posted on the corner all week. Nobody walks past them without looking at their shoes.",
            "Teal Saints offered to 'protect' my shop. I said I'd think about it. They didn't take no for an answer.",
            "The Gold Kings keep their cars parked outside the bakery. Good bread, bad neighbours.",
            "Rain again. My roof leaks over the stairwell and the landlord says it's 'weather damage', like that's a plan.",
            "The power went out on this block for an hour last night. Everybody came out on the stoop and talked. It was almost nice.",
            "Fog came off the river and swallowed the bridge. The buses are running late and nobody's sure which stop is which.",
            "A truck jackknifed on the ring road this morning. Traffic's been a mess since. Take the back streets if you can.",
            "My daughter wants to be a pilot. I told her to start with a bus licence first. Be practical, that's my advice.",
            "The pigeons on Calder Street are organised. I'm not joking. They have a leader and everything.",
            "They're putting a new fountain in the square. Last one lasted three weeks before someone took the pumps.",
            "I sell radios from this cart. The jingle on the Daylight ads is stuck in my head and I hate it.",
            "The market's cheaper on Thursdays, but the Saints run the stalls on that side and they check your change.",
            "Somebody spray-painted a crown on the old clock tower. The council wants to paint over it. Nobody's buying the paint.",
            "They closed the harbour road for the boat parade and forgot to tell the taxi drivers. Chaos, honestly.",
            "I watched a man sell a stolen bike to a police officer last week. Nobody said anything. That's Tigrisidas for you.",
            "The school on Fenwick reopened. Half the kids are scared of the gangs and the other half want to join them.",
            "Insurance on my van went up four times this year. Four times. I asked for a reason and got a leaflet.",
            "Did you hear the sirens last night? Ambulance, fire engine, the lot. Bad night by the east docks.",
            "The fishmonger says the river's been warm for weeks. Nothing's biting, and the eels are coming up on the mud.",
            "My cousin drives for a taxi company now. Says the fares are a joke but the tips from the rich ones pay the rent.",
            "Festival season's coming. The park gets packed and that's when the pickpockets come out. Keep a hand on your wallet.",
            "I don't trust anyone who smiles at me from a Daylight van. Smile at me from your own door, I'll believe you.",
            "We had a blackout on the east side, and for an hour everybody could see the stars. Mad, that is. You forget they're up there.",
            "Two brothers were arguing on the bridge this morning about who got the corner. One of them has a bandage on his hand now.",
            "The old cinema on Parrish is going to be a car park. The whole neighbourhood's grieving, but only in the bar.",
            "A stray dog got into the bakery and walked out with a loaf. Honestly, respect to the dog.",
            "Nobody in the city goes out after dark on the north side unless they've got company. That's the rule now."
        };
        sayl(out, n, q->name, "%s", pool[(r / 4) % 28]);
        sayl(out, n, PN, "%s", you[(r / 3) % 6]);
        return;
    }

    if (pl.heat > 0) { const char *l[3] = { "Please! Whatever you did, I wasn't there. I didn't see anything.","Is that who the police are looking for? Oh no. Oh no.","Don't shoot! I have a cat!" }; snprintf(t, 220, "%s", l[r % 3]); sayl(out, n, q->name, "%s", t); return; }
    if (pDone && r % 5 == 2) {
        sayl(out, n, q->name, "%s", fPress ? "I read that whole witness statement in the paper. Somebody finally said it out loud." : "They say the Lieutenant has a witness in a quiet room. Quiet rooms don't make headlines.");
        sayl(out, n, PN, "%s", you[(r / 3) % 6]); return;
    }
    if (kDone && r % 6 == 3) {
        sayl(out, n, q->name, "%s", fKeep ? "White suits have been asking around for something that went missing. Stay out of their way." : "They say every page burned. Funny how the fires stopped, too.");
        sayl(out, n, PN, "%s", you[(r / 3) % 6]); return;
    }
    if (rep >= 35 && r % 3 == 0) {
        const char *l[3] = { "Aren't you the one who's been sorting out the east side? People say you're good for this city.", "My neighbour says you keep your word. In this town that's rare.", "If you ever need anything, just ask. People remember who's been fair." };
        sayl(out, n, q->name, "%s", l[(r / 3) % 3]); sayl(out, n, PN, "%s", you[(r / 3) % 6]); return;
    }
    if (rep <= -35 && r % 3 == 0) {
        const char *l[3] = { "Please keep walking. I don't want any trouble.", "I've heard what you did. I'm just buying bread, I swear.", "They say you shoot first. I'll be quiet, okay?" };
        sayl(out, n, q->name, "%s", l[(r / 3) % 3]); sayl(out, n, PN, "%s", you[(r / 3) % 6]); return;
    }
    if (mood == 0) {
        if (chap >= 7) snprintf(t, 220, "They say there was shooting at the Daylight tower. Whole city's holding its breath.");
        else if (chap >= 5) snprintf(t, 220, "Somebody wiped out %s's lieutenant. I wouldn't want to hold their policy right now.", RIVAL);
        else if (chap >= 3) snprintf(t, 220, "Fire at a front for %s. Third one this month. Funny how Daylight never seems to burn.", RIVAL);
        else if (chap >= 1) snprintf(t, 220, "Did you see the smoke over the east side? Everybody's saying it was an accident. Everybody's saying it very loudly.");
        else snprintf(t, 220, "Have you heard the radio jingle? 'Ensured by Daylight.' It gets stuck in your head.");
    } else if (mood == 1) {
        int sh = -1; float bd = 1e9f; for (int i = 0; i < nb; i++) if (bl[i].special == 1) { float d = vdist(V((bl[i].x + bl[i].w * .5f) * TILE, (bl[i].y + bl[i].h * .5f) * TILE), q->p); if (d < bd) { bd = d; sh = i; } }
        if (sh >= 0) { Vector2 d = vsub(V((bl[sh].x + bl[sh].w * .5f) * TILE, (bl[sh].y + bl[sh].h * .5f) * TILE), q->p); float a = atan2f(d.y, d.x) * RAD2DEG; const char *dirs[8] = { "east","south-east","south","south-west","west","north-west","north","north-east" }; int k = (int)floorf((a + 22.5f) / 45.f); k = (k % 8 + 8) % 8;
            snprintf(t, 220, "Looking for hardware? %s is about %d blocks %s of here. Don't tell them I sent you.", bl[sh].name, (int)(bd / 480) + 1, dirs[k]); } else snprintf(t, 220, "Nice day.");
    } else if (mood == 2) {
        float h = fmodf(gtime, 24.f);
        if (h > 20 || h < 5) snprintf(t, 220, "Streets get dangerous after dark. Anyone who tells you otherwise is selling something.");
        else snprintf(t, 220, "Enjoy the daylight while it lasts. That's what they say, isn't it?");
    } else if (mood == 3) {
        const char *l[4] = { "I tried to buy fire insurance from Daylight. The premium was 'what's the worst that could happen?'","Daylight told me they cover everything. Except, apparently, the things they cover.","My cousin got a quote from Daylight. Two weeks later his shop burned. Coincidence, they said.","I asked for a discount and the salesman smiled. I've been sleeping with the lights on since." };
        snprintf(t, 220, "%s", l[(r / 7) % 4]);
    } else if (mood == 4) snprintf(t, 220, "Name's %s. I'm a %s. %s", q->name, jobs[(r / 9) % 8], beefs[(r / 5) % 6]);
    else if (mood == 5) snprintf(t, 220, "Nobody in %s trusts the police any more, and nobody trusts the people who say they'll protect us from the police either.", CITY);
    else snprintf(t, 220, "You look like someone who needs a coffee more than a conversation. Anyway, hello.");
    sayl(out, n, q->name, "%s", t); sayl(out, n, PN, "%s", you[(r / 3) % 6]);
}

static void openDossier(void) {
    static char lines[12][240]; int n = 0;
    sayl(lines, &n, "Case File", "City: %s. Seed %u. You are %s '%s' %s, adjuster for Daylight Assurance & Indemnity.", CITY, worldSeed, PN, PNICK, PLN);
    sayl(lines, &n, "Cornelius Pryce", "Founder of Daylight Assurance. Sells peace of mind; buys fires. Every claim he pays is one he arranged.");
    sayl(lines, &n, "Vincent Morrow", "Claims department. The one who tells you the truth when it is already too late, and stays to help anyway.");
    sayl(lines, &n, "Lt. Gordon Hale", "Police liaison. On Daylight's payroll, but not beyond regret. Gives you until dusk.");
    sayl(lines, &n, "Julian Vance", "Boss of the Ashen Kings. Took Daylight's leftovers and called it an empire.");
    sayl(lines, &n, "Mags Kell", "Independent operator. Trucks, garages, and favours paid in cash.");
    sayl(lines, &n, "Frankie Dolan", "Late payer. The first person you were asked to collect from. His family still lives on the block.");
    sayl(lines, &n, "Marguerite Voss", "Runs Voss & Kline Construction. Condemns buildings that aren't failing, then collects when they do.");
    sayl(lines, &n, "Nadia Okafor", "Structural engineer. Signed Voss's condemnations until she read her own numbers twice.");
    sayl(lines, &n, "Reputation", "Your name opens doors or closes them: %s (%+d).", repTier(), (int)floorf(rep + .5f));
    sayl(lines, &n, "Note", "Keep a copy of the ledger, or burn it. Tell the city, or tell Hale. The ending is yours.");
    openDlg(lines, n, 0);
}
static void clearMissionEnts(void) {
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission) peds[i].on = false;
    for (int i = 0; i < MAXCAR; i++) if (cars[i].on && cars[i].keep) { if (pl.car == i) { pl.car = -1; cars[i].driver = 0; } cars[i].keep = false; if (cars[i].kind == 5) cars[i].kind = 0; }
    mcar = -1; escPedI = -1; rigN = 0;
}
static void startStage(void) {
    Mission *m = &ms[chap]; Stage *s = &m->s[stage]; pprog = 0; mcar = -1; wavesLeft = 0;
    pushMsgf("OBJECTIVE: %s", s->text);
    for (int i = 0; i < s->nsay; i++) pushMsg(s->say[i]);
    if (s->type == S_CAR) { Vector2 rp; int d; if (nearRoad(s->pos, &rp, &d)) { mcar = spawnCar(rp, d, 1, 2); if (mcar >= 0) { cars[mcar].col = (Color){ 230, 190, 40, 255 }; cars[mcar].keep = true; cars[mcar].mode = 2; } } }
    if (s->type == S_DELIVER) { mcar = -1; for (int i = 0; i < MAXCAR; i++) if (cars[i].on && cars[i].keep) mcar = i; }
    if (s->type == S_KILL) {
        int g0 = s->guards, gd = g0;
        if (g0 > 0) { gd = g0 + repGuards(); if (gd < 1) gd = 1; if (gd > g0) pushMsgf("Word is out about you: %d extra guard(s) on watch.", gd - g0); else if (gd < g0) pushMsg("Your contacts thinned out the guard detail."); }
        int tgt = s->count; if (tgt) { int pi = spawnPed(s->pos, P_GANG); if (pi >= 0) { peds[pi].mission = true; peds[pi].named = true; peds[pi].hp = 140; peds[pi].wep = (chap == 7) ? 4 : 2; peds[pi].shirt = (chap == 7) ? (Color){ 250, 250, 240, 255 } : (Color){ 220, 60, 200, 255 }; if (chap == 1) { snprintf(peds[pi].name, 40, "%s", LATE); peds[pi].hp = 60; peds[pi].wep = 1; } else if (chap == 4) snprintf(peds[pi].name, 40, "%s", RLT); else if (chap == 7) { snprintf(peds[pi].name, 40, "%s", BOSS); peds[pi].kind = P_HIT; } else if (chap == 16) { char nb2[40]; snprintf(nb2, 40, "%s's Cousin", RLT); snprintf(peds[pi].name, 40, "%s", nb2); peds[pi].wep = 3; } else if (chap == 19) { snprintf(peds[pi].name, 40, "%s", RBOSS); peds[pi].kind = P_HIT; peds[pi].hp = 180; peds[pi].wep = 4; } else if (chap == 28) { snprintf(peds[pi].name, 40, "%s", ENF); peds[pi].kind = P_HIT; peds[pi].wep = 3; } else if (chap == 29) { snprintf(peds[pi].name, 40, "%s", VOSS); peds[pi].kind = P_HIT; peds[pi].hp = 190; peds[pi].wep = 4; } } }
        for (int g = 0; g < gd; g++) { Vector2 p = vadd(s->pos, V(rf(-60, 60), rf(-60, 60))); if (solidPx(p.x, p.y)) p = s->pos; int pi = spawnPed(p, chap >= 5 ? P_HIT : P_GANG); if (pi >= 0) { peds[pi].mission = true; if (chap == 1) { peds[pi].kind = P_GANG; } } }
    }
    if (s->type == S_ESCAPE) { pl.heat = fmaxf(pl.heat, 4.6f); }
    if (s->type == S_SURVIVE) { wavesLeft = s->count; waveT = 1.5f; }
    if (s->type == S_TORCH) { Vector2 p = vadd(s->pos, V(rf(-80, 80), rf(60, 120))); if (solidPx(p.x, p.y)) p = s->pos; if (chap == 3) { /* rival watchers */ } }
    if (s->type == S_STEALTH) { for (int g = 0; g < s->guards; g++) { Vector2 p = vadd(s->pos, V(rf(-100, 100), rf(-100, 100))); if (solidPx(p.x, p.y)) p = s->pos; int pi = spawnPed(p, P_GANG); if (pi >= 0) { peds[pi].mission = true; peds[pi].wakeDist = 130; } } }
    if (s->type == S_ESCORT) {
        escDest = s->pos2; int pi = spawnPed(s->pos, P_CIV); if (pi >= 0) { peds[pi].mission = true; peds[pi].escort = true; peds[pi].named = true; peds[pi].hp = 80; snprintf(peds[pi].name, 40, "The Witness"); escPedI = pi; } else escPedI = -1;
    }
    if (s->type == S_RIG) {
        rigN = s->count; if (rigN > 4) rigN = 4; if (rigN < 1) rigN = 1;
        for (int k = 0; k < rigN; k++) { Vector2 p = vadd(s->pos, vmul(vang(k * 2.0944f + rf(-.25f, .25f)), rf(55, 95))); if (solidPx(p.x, p.y)) p = s->pos; rigPts[k] = p; rigDone[k] = false; }
    }
    if (s->type == S_STAKEOUT) {
        stakeoutBaseShots = shotsFired;
        for (int g = 0; g < s->guards; g++) { Vector2 p = vadd(s->pos, V(rf(-120, 120), rf(-120, 120))); if (solidPx(p.x, p.y)) p = s->pos; int pi = spawnPed(p, P_GANG); if (pi >= 0) { peds[pi].mission = true; peds[pi].wakeDist = 110; } }
    }
    if (s->type == S_CHASE) {
        Vector2 rp; int d; mcar = -1;
        if (nearRoad(s->pos, &rp, &d)) { mcar = spawnCar(rp, d, 1, 2); if (mcar >= 0) { cars[mcar].col = (Color){ 200, 40, 40, 255 }; cars[mcar].keep = true; cars[mcar].mode = 1; cars[mcar].kind = 5; cars[mcar].driver = 2; cars[mcar].speed = 180; } }
    }
    if (s->type == S_DEFEND) {
        defendHp = 100; defWaves = s->count > 0 ? s->count : 3; defWaveT = 1.5f;
        for (int g = 0; g < s->guards; g++) { Vector2 p = vadd(s->pos, vmul(vang(rf(0, 6.28f)), rf(260, 380))); if (solidPx(p.x, p.y)) continue; int pi = spawnPed(p, P_GANG); if (pi >= 0) { peds[pi].mission = true; peds[pi].wake = true; } }
    }
}
static void startMission(void) { mstate = 1; stage = 0; clearMissionEnts(); startStage(); }
static void finishMission(void) {
    Mission *m = &ms[chap]; int done = chap;
    /* Dre's last coda job: the job ends with Dre shot dead, not with a payout (see cutscene.c) */
    if (done == NCH - 1) { clearMissionEnts(); chap = NCH; mstate = 0; deathCutStart(); return; }
    int pay = (int)floorf(m->reward * rewardMul() + 0.5f); pl.money += pay; sfxUI(SFX_DONE, 1.f);
    if (repPayPct() != 0) pushMsgf("JOB COMPLETE: %s  +$%d  (%+d%% for your reputation)", m->title, pay, repPayPct()); else pushMsgf("JOB COMPLETE: %s  +$%d", m->title, pay);
    addRep(8.f);
    bool last = (done == STORY_END);
    clearMissionEnts(); chap++; mstate = 0;
    if (last) chap = NCH;   /* Topping Out done: the crossroads decide what happens next */
    else if (chap != 9 && chap != 10) { if (saveGame()) pushMsg("Progress saved."); } /* chapters 9/10 save once the story choice is made */
    if (m->nout > 0) openDlg(m->outro, m->nout, last ? 7 : (chap == 9 || chap == 10) ? 5 : 3);
    else if (last) crossroadsStart();
    if (!last && chap < NCH) pushMsgf("Next: talk to %s at the glowing marker.", ms[chap].giver);
}
static void openOffer(void) {
    Mission *m = &ms[chap]; char tmp[12][240]; int n = 0; int t = repTierOf(rep);
    switch (t) {
    case 6: sayl(tmp, &n, m->giver, "%s! For you I skip the haggling. Good chair, good rate.", PN); break;
    case 5: sayl(tmp, &n, m->giver, "Word is you deliver. Around here that counts for something."); break;
    case 4: sayl(tmp, &n, m->giver, "You've been decent to work with. Let's keep it that way."); break;
    case 2: sayl(tmp, &n, m->giver, "I've heard some things about you. I'll want this done clean."); break;
    case 1: sayl(tmp, &n, m->giver, "People talk, %s, and none of it's good. I'll pay, just not what I'd pay a friend.", PN); break;
    case 0: sayl(tmp, &n, m->giver, "Everyone in %s knows your name and nobody says it kindly. Take the job and keep your head down.", CITY); break;
    default: break;
    }
    if (chap == 9 && kDone) sayl(tmp, &n, m->giver, "%s", fKeep ? "You kept a copy of the ledger. Smart, and dangerous: Daylight's white suits will come looking for it." : "You burned the ledger. Clean, and nobody can ever prove what you did.");
    if (chap == 10 && pDone) sayl(tmp, &n, m->giver, "%s", fPress ? "Everybody's talking about that statement in the papers. People around here are warming to you." : "Word is Hale has the statement locked down. His cops will go easy on you for a while.");
    if (chap == 11) { char cb[220]; snprintf(cb, sizeof cb, "%s%s", HALE_PROT ? "Hale's patrols look away longer now. " : (PRESS_LOVE ? "The papers made you popular, so shop prices are lower. " : ""), HUNTED ? "Watch out, though: Daylight's hitmen still want that ledger copy." : "Nobody is hunting you for it, which is the best kind of quiet."); sayl(tmp, &n, m->giver, "%s", cb); }
    for (int i = 0; i < m->noffer && n < 10; i++) { snprintf(tmp[n], 240, "%s", m->offer[i]); n++; }
    int pay = (int)floorf(m->reward * rewardMul() + 0.5f);
    if (repPayPct() != 0) sayl(tmp, &n, m->giver, "It pays $%d. That's %d%% %s the usual, on account of your name.", pay, abs(repPayPct()), repPayPct() > 0 ? "above" : "below");
    else sayl(tmp, &n, m->giver, "It pays $%d.", pay);
    openDlg(tmp, n, 1);
}
static void nextStage(void) { stage++; if (stage >= ms[chap].ns) finishMission(); else startStage(); }

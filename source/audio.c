/* =====================================================================
   audio.c -- fully procedural audio: SFX synthesis, music, engine sound
   =====================================================================
   Nothing here is loaded from disk. Every sound effect is synthesised once at
   start-up from oscillators and filtered noise; the music is a generative
   sequencer whose key, mode, chords, arpeggio and tempo come from the city seed,
   and whose drums and tension rise with police heat. The engine is a live
   harmonic oscillator driven by the car's speed and throttle. */
#define AR 22050
#define AFR 2048
#define TAU 6.2831853f
enum { SFX_PISTOL, SFX_SMG, SFX_SHOTGUN, SFX_RIFLE, SFX_EXPLO, SFX_FLAME, SFX_RPG, SFX_PUNCH, SFX_HURT, SFX_DIE, SFX_CRASH, SFX_CLICK, SFX_CASH, SFX_PICK, SFX_DONE, SFX_FAIL, SFX_IGNITE, SFX_CRACKLE, SFX_SIREN, SFX_COUNT };
static const int WSFX[NW] = { SFX_PUNCH, SFX_PISTOL, SFX_SMG, SFX_SHOTGUN, SFX_RIFLE, SFX_FLAME, SFX_RPG };
static Sound sfxS[SFX_COUNT];
static AudioStream musicS, engS;
static bool audioOK = false;
static uint32_t arng = 0x2545F491u;
static float arf(void) { arng ^= arng << 13; arng ^= arng >> 17; arng ^= arng << 5; return (float)(arng & 0xFFFFFF) / 8388607.5f - 1.f; }
static float sclip(float x) { return x / (1.f + fabsf(x)); }
static float mtof(int m) { return 440.f * powf(2.f, (m - 69) / 12.f); }
static short toS16(float x) { return (short)(clampf(x, -1.f, 1.f) * 30000.f); }
static float *allocBuf(float dur, int *n) { *n = (int)(AR * dur); return (float *)calloc((size_t)*n, sizeof(float)); }
static Sound finishSfx(float *b, int n, float gain) {
    short *d = (short *)MemAlloc((unsigned)n * sizeof(short));
    for (int i = 0; i < n; i++) d[i] = (short)(sclip(b[i] * gain) * 30000.f);
    Wave w = { .frameCount = (unsigned)n, .sampleRate = AR, .sampleSize = 16, .channels = 1, .data = d };
    Sound s = LoadSoundFromWave(w); MemFree(d); free(b); return s;
}
/* a plucked/sustained note added into a buffer: 0 sine, 1 square, 2 triangle, 3 saw */
static void addNote(float *b, int n, float t0, float f, float dur, float amp, int wave) {
    int i0 = (int)(t0 * AR), i1 = (int)((t0 + dur) * AR); if (i1 > n) i1 = n;
    for (int i = i0; i < i1; i++) {
        float t = (float)(i - i0) / AR, ph = fmodf(f * t, 1.f), v;
        switch (wave) { case 1: v = ph < .5f ? 1.f : -1.f; break; case 2: v = 4.f * fabsf(ph - .5f) - 1.f; break; case 3: v = 2.f * ph - 1.f; break; default: v = sinf(TAU * ph); }
        b[i] += v * fminf(1.f, t * 300.f) * expf(-t * 4.f / dur) * amp;
    }
}
static void genShot(float *b, int n, float body, float dec, float nmix, float lpA) {
    float st = 0, ph = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / AR; st += lpA * (arf() - st);
        ph += body * (0.35f + 0.65f * expf(-t * 25.f)) / AR;
        b[i] = sinf(TAU * ph) * expf(-t * dec) * (1.f - nmix) + st * 1.6f * expf(-t * dec * 1.7f) * nmix;
    }
}
static void genBoom(float *b, int n) {
    float st = 0, ph = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / AR; st += .05f * (arf() - st); ph += (38.f + 70.f * expf(-t * 6.f)) / AR;
        b[i] = st * 2.6f * expf(-t * 2.8f) + sinf(TAU * ph) * .9f * expf(-t * 3.4f) + arf() * .35f * expf(-t * 16.f);
    }
}
static void genWhoosh(float *b, int n, float rise) {
    float st = 0, dur = (float)n / AR;
    for (int i = 0; i < n; i++) { float t = (float)i / AR, x = t / dur; st += (.02f + rise * x * x) * (arf() - st); b[i] = st * 2.2f * sinf(3.14159f * x); }
}
static void genPunch(float *b, int n) {
    float ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / AR; ph += (170.f * expf(-t * 18.f) + 45.f) / AR; b[i] = sinf(TAU * ph) * expf(-t * 28.f) * .9f + arf() * expf(-t * 90.f) * .4f; }
}
static void genHurt(float *b, int n) {
    float ph = 0, dur = (float)n / AR;
    for (int i = 0; i < n; i++) { float t = (float)i / AR; ph += (520.f * (1.f - .6f * t / dur)) / AR; ph -= floorf(ph); b[i] = (2.f * ph - 1.f) * .25f * fminf(1.f, t * 100.f) * fmaxf(0.f, 1.f - t / dur) * (.7f + .3f * sinf(TAU * 25.f * t)); }
}
static void genDie(float *b, int n) {
    float ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / AR; ph += (300.f * expf(-t * 2.5f) + 50.f) / AR; float fr = ph - floorf(ph); b[i] = (4.f * fabsf(fr - .5f) - 1.f) * .5f * expf(-t * 3.f) + arf() * .12f * expf(-t * 8.f); }
}
static void genCrash(float *b, int n) {
    float st = 0, ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / AR; st += .25f * (arf() - st); ph += (95.f * expf(-t * 10.f) + 40.f) / AR; b[i] = st * 1.8f * expf(-t * 12.f) + sinf(TAU * ph) * .7f * expf(-t * 14.f); }
}
static void genCrackle(float *b, int n) {
    for (int i = 0; i < n; i++) if (arf() > .985f) { float a = arf(); for (int k = 0; k < 60 && i + k < n; k++) b[i + k] += a * expf(-k * .12f) * arf(); }
}
static void genSiren(float *b, int n) {
    float ph = 0, dur = (float)n / AR;
    for (int i = 0; i < n; i++) {
        float t = (float)i / AR; ph += (700.f + 260.f * sinf(TAU * t / 1.6f)) / AR;
        float sq = (ph - floorf(ph)) < .5f ? 1.f : -1.f;
        b[i] = (sinf(TAU * ph) * .6f + sq * .2f) * fminf(1.f, t * 20.f) * fminf(1.f, (dur - t) * 20.f) * .8f;
    }
}
static void buildSfx(void) {
    int n; float *b;
    b = allocBuf(.22f, &n); genShot(b, n, 190, 26, .5f, .5f); sfxS[SFX_PISTOL] = finishSfx(b, n, 1.f);
    b = allocBuf(.14f, &n); genShot(b, n, 230, 38, .6f, .6f); sfxS[SFX_SMG] = finishSfx(b, n, .9f);
    b = allocBuf(.40f, &n); genShot(b, n, 110, 13, .8f, .35f); sfxS[SFX_SHOTGUN] = finishSfx(b, n, 1.1f);
    b = allocBuf(.30f, &n); genShot(b, n, 140, 17, .45f, .45f); sfxS[SFX_RIFLE] = finishSfx(b, n, 1.f);
    b = allocBuf(1.6f, &n); genBoom(b, n); sfxS[SFX_EXPLO] = finishSfx(b, n, 1.f);
    b = allocBuf(.5f, &n); genWhoosh(b, n, .3f); sfxS[SFX_FLAME] = finishSfx(b, n, .7f);
    b = allocBuf(.8f, &n); genWhoosh(b, n, .08f); sfxS[SFX_RPG] = finishSfx(b, n, .9f);
    b = allocBuf(.2f, &n); genPunch(b, n); sfxS[SFX_PUNCH] = finishSfx(b, n, 1.f);
    b = allocBuf(.3f, &n); genHurt(b, n); sfxS[SFX_HURT] = finishSfx(b, n, 1.f);
    b = allocBuf(.7f, &n); genDie(b, n); sfxS[SFX_DIE] = finishSfx(b, n, 1.f);
    b = allocBuf(.5f, &n); genCrash(b, n); sfxS[SFX_CRASH] = finishSfx(b, n, 1.f);
    b = allocBuf(.04f, &n); addNote(b, n, 0, 1500, .03f, .6f, 0); sfxS[SFX_CLICK] = finishSfx(b, n, 1.f);
    b = allocBuf(.4f, &n); addNote(b, n, 0, 1320, .2f, .35f, 0); addNote(b, n, .08f, 1760, .3f, .35f, 0); sfxS[SFX_CASH] = finishSfx(b, n, 1.f);
    b = allocBuf(.5f, &n); { float f[4] = { 600, 800, 1000, 1300 }; for (int k = 0; k < 4; k++) addNote(b, n, k * .05f, f[k], .12f, .12f, 1); } sfxS[SFX_PICK] = finishSfx(b, n, 1.f);
    b = allocBuf(1.4f, &n); { float f[4] = { 523, 659, 784, 1047 }; for (int k = 0; k < 4; k++) addNote(b, n, k * .1f, f[k], .45f, .15f, 1); } sfxS[SFX_DONE] = finishSfx(b, n, 1.f);
    b = allocBuf(1.0f, &n); addNote(b, n, 0, 330, .35f, .35f, 2); addNote(b, n, .18f, 262, .4f, .35f, 2); addNote(b, n, .36f, 233, .6f, .35f, 2); sfxS[SFX_FAIL] = finishSfx(b, n, 1.f);
    b = allocBuf(.6f, &n); genWhoosh(b, n, .2f); sfxS[SFX_IGNITE] = finishSfx(b, n, .8f);
    b = allocBuf(.3f, &n); genCrackle(b, n); sfxS[SFX_CRACKLE] = finishSfx(b, n, .5f);
    b = allocBuf(1.6f, &n); genSiren(b, n); sfxS[SFX_SIREN] = finishSfx(b, n, .6f);
}

/* ---- generative music state */
static int mRoot = 48, mScale[7], mProg[4], mTri[4][3], mArp[64];
static float mStepLen = 3937.5f, mAcc = 0;
static int mStepNo = 0;
static float mHeat = 0, mHeatT = 0, mNight = 0, mNightT = 0, mVol = .5f, mVolT = .5f;
typedef struct { float ph, f, env; } Osc;
static Osc oPad[3], oBass, oArp, oKick;
static float bassLP, ambLP, hatPrev, hatEnv, snEnv, kickEnv, dBass, dArp, dKick, dHat, dSn;
/* ---- engine state */
static float eSpd, eSpdT, eThr, eAmp, eAmpT, ePh;

static int degMidi(int k) { return mRoot + mScale[k % 7] + 12 * (k / 7); }
static void mStepTrig(int s) {
    int s16 = s % 16, bar = (s / 16) % 4;
    if (s16 == 0) { oBass.f = mtof(mTri[bar][0] - 12); oBass.env = .9f; for (int k = 0; k < 3; k++) oPad[k].f = mtof(mTri[bar][k]) * (1.f + .002f * (k - 1)); }
    if (mArp[s]) { oArp.f = mtof(mArp[s]); oArp.env = .8f; }
    if (s16 % 4 == 0 && mHeat > .15f) kickEnv = 1.f;
    if ((s16 & 1) && mHeat > .35f) hatEnv = 1.f;
    if ((s16 == 4 || s16 == 12) && mHeat > .55f) snEnv = 1.f;
}
/* ---- cutscene music: a swung ii-V-I-vi loop (walking bass, comping, sax-like lead) */
static bool cutMode = false;
static float jzAcc = 0, jzHat = 0; static int jzStep = 0;
static float jzPh[8], jzF[8], jzEnv[8];
static const int JZ_CH[4][4] = { {50,53,57,60}, {55,59,62,65}, {48,52,55,59}, {45,49,52,55} };
static const int JZ_ROOT[4] = { 38, 43, 36, 33 };
static void jzNote(float f, float amp) { int v = 0; for (int i = 1; i < 8; i++) if (jzEnv[i] < jzEnv[v]) v = i; jzF[v] = f; jzPh[v] = 0; jzEnv[v] = amp; }
static float jazzSample(void) {
    const float dt = 1.f / AR;
    float step = AR * 0.25f;   /* eighth note at 120 bpm */
    jzAcc += 1.f;
    if (jzAcc >= step) {
        jzAcc -= step; jzStep++;
        int s = jzStep % 8, bar = (jzStep / 8) % 4;
        if (s == 0 || s == 5) for (int k = 0; k < 4; k++) jzNote(mtof(JZ_CH[bar][k]), 0.09f);
        if (s % 2 == 0) { int walk[4] = { 0, 4, 7, 10 }; jzNote(mtof(JZ_ROOT[bar] + (s == 0 ? 0 : walk[(s / 2) % 4])), 0.22f); }
        if (s % 2 == 1) jzHat = 0.5f;
        if (bar % 2 == 0 && (s == 0 || s == 3 || s == 6)) jzNote(mtof(JZ_CH[bar][(s / 3) % 4] + 12), 0.10f);
    }
    float out = 0;
    for (int v = 0; v < 8; v++) {
        if (jzEnv[v] < 1e-4f) continue;
        jzPh[v] = fmodf(jzPh[v] + jzF[v] * dt, 1.f);
        float ph = TAU * jzPh[v];
        out += (sinf(ph) + 0.25f * sinf(2 * ph)) * jzEnv[v];
        jzEnv[v] *= expf(-dt * 3.f);
    }
    jzHat *= expf(-dt * 60.f);
    out += arf() * jzHat * 0.12f;
    return sclip(out * 1.2f) * 0.5f;
}
static float musicSample(void) {
    if (cutMode) return jazzSample();
    const float dt = 1.f / AR;
    mHeat += (mHeatT - mHeat) * .0002f; mNight += (mNightT - mNight) * .0002f; mVol += (mVolT - mVol) * .0005f;
    mStepLen = AR * 15.f / (84.f + 26.f * mHeat);
    mAcc += 1.f;
    if (mAcc >= mStepLen) { mAcc -= mStepLen; mStepNo = (mStepNo + 1) & 63; mStepTrig(mStepNo); }
    float s = 0;
    for (int k = 0; k < 3; k++) { oPad[k].ph = fmodf(oPad[k].ph + oPad[k].f * dt, 1.f); s += (4.f * fabsf(oPad[k].ph - .5f) - 1.f) * .028f; }
    oBass.ph = fmodf(oBass.ph + oBass.f * dt, 1.f); bassLP += .06f * ((2.f * oBass.ph - 1.f) - bassLP); s += bassLP * .24f * oBass.env; oBass.env *= dBass;
    oArp.ph = fmodf(oArp.ph + oArp.f * dt, 1.f); s += (sinf(TAU * oArp.ph) + .3f * sinf(2.f * TAU * oArp.ph)) * .09f * oArp.env; oArp.env *= dArp;
    kickEnv *= dKick; oKick.ph = fmodf(oKick.ph + (48.f + 60.f * kickEnv) * dt, 1.f); s += sinf(TAU * oKick.ph) * kickEnv * .45f;
    hatEnv *= dHat; float nz = arf(); s += (nz - hatPrev) * hatEnv * .08f; hatPrev = nz;
    snEnv *= dSn; s += arf() * snEnv * .12f;
    ambLP += .02f * (arf() - ambLP); s += ambLP * (1.5f + 2.f * mNight);
    return sclip(s * 1.3f) * mVol;
}
static float engSample(void) {
    eSpd += (eSpdT - eSpd) * .0004f; eAmp += (eAmpT - eAmp) * .0006f;
    ePh = fmodf(ePh + (24.f + .22f * eSpd + 4.f * eThr) / AR, 1.f);
    float v = 0; for (int h = 1; h <= 4; h++) v += sinf(TAU * h * ePh) / h;
    return v * .3f * eAmp + arf() * .03f * eAmp * (.4f + eThr);
}
static short abuf[AFR];
static void pumpStreams(void) {
    while (IsAudioStreamProcessed(musicS)) { for (int i = 0; i < AFR; i++) abuf[i] = toS16(musicSample()); UpdateAudioStream(musicS, abuf, AFR); }
    while (IsAudioStreamProcessed(engS))   { for (int i = 0; i < AFR; i++) abuf[i] = toS16(engSample());   UpdateAudioStream(engS, abuf, AFR); }
}
/* the city seed picks key, mode, chord progression and the arpeggio line */
static void audioSeedMusic(uint32_t seed) {
    static const int SC[3][7] = { { 0,2,3,5,7,8,10 }, { 0,2,3,5,7,9,10 }, { 0,1,3,5,7,8,10 } };
    static const int PR[3][4] = { { 0,5,2,6 }, { 0,3,6,4 }, { 0,1,5,6 } };
    arng = (seed * 2654435761u) ^ 0x9E3779B9u; if (!arng) arng = 1; for (int i = 0; i < 8; i++) arf();
    int mode = (int)(seed % 3);
    mRoot = 45 + (int)((seed / 3) % 12);
    for (int i = 0; i < 7; i++) mScale[i] = SC[mode][i];
    for (int i = 0; i < 4; i++) { mProg[i] = PR[mode][i]; for (int k = 0; k < 3; k++) mTri[i][k] = degMidi(mProg[i] + 2 * k); }
    for (int s = 0; s < 64; s++) {
        int bar = s / 16, s16 = s % 16; float chance = (s16 % 4 == 0) ? .85f : (s16 % 2 == 0 ? .5f : .2f);
        mArp[s] = 0;
        if ((arf() + 1.f) * .5f < chance) { int ti = (int)((arf() + 1.f) * .5f * 2.99f), oc = (int)((arf() + 1.f) * .5f * 1.99f); mArp[s] = mTri[bar][ti] + 12 * oc; }
    }
    mStepNo = 0; mAcc = 0; mStepTrig(0);
}
static void audioInit(void) {
    if (!IsAudioDeviceReady()) return;
    audioOK = true;
    dBass = expf(-1.f / (1.8f * AR)); dArp = expf(-1.f / (.32f * AR)); dKick = expf(-1.f / (.16f * AR)); dHat = expf(-1.f / (.035f * AR)); dSn = expf(-1.f / (.14f * AR));
    SetAudioStreamBufferSizeDefault(AFR);
    musicS = LoadAudioStream(AR, 16, 1); engS = LoadAudioStream(AR, 16, 1);
    PlayAudioStream(musicS); PlayAudioStream(engS);
    buildSfx(); audioSeedMusic(1);
}
static void audioUpdate(bool inCar, float speed, float thr, float heat, float night, float vol) {
    if (!audioOK) return;
    eSpdT = speed; eThr = thr; eAmpT = inCar ? .25f + .3f * thr : 0.f;
    mHeatT = clampf(heat, 0, 1); mNightT = clampf(night, 0, 1); mVolT = vol;
    pumpStreams();
}
static void sfxUI(int id, float vol) { if (!audioOK) return; SetSoundVolume(sfxS[id], clampf(vol, 0, 1)); SetSoundPitch(sfxS[id], 1.f); PlaySound(sfxS[id]); }
static void sfxAt(int id, Vector2 p, float vol) {
    if (!audioOK) return;
    float d = vdist(p, pl.p), a = clampf(1.f - d / 1400.f, 0, 1); a = a * a * vol; if (a < .015f) return;
    SetSoundVolume(sfxS[id], clampf(a, 0, 1)); SetSoundPitch(sfxS[id], 1.f + .06f * arf()); PlaySound(sfxS[id]);
}
static void audioShutdown(void) {
    if (!audioOK) return;
    for (int i = 0; i < SFX_COUNT; i++) UnloadSound(sfxS[i]);
    UnloadAudioStream(musicS); UnloadAudioStream(engS); audioOK = false;
}
/* 0 at noon, 1 deep night: drives window lights, lamp glows and the post pass */
static float blackT = 0; static int wx = 0; /* blackout timer; weather 0 clear, 1 rain, 2 fog */
static float nightAmt(void) { float h = fmodf(gtime, 24.f); float sun = sinf((h - 6.f) * PI_F / 12.f); return clampf((.2f - sun) * 1.2f, 0, 1); }

/* ---- entity spawning -----------------------------------------------
   spawnPed/spawnCar scan the fixed-size peds[]/cars[] pools for a free
   (".on == false") slot and initialise it. They live in this file simply
   because they were grouped with the rest of the "system setup" code in
   the original source; functionally they belong to entities.c/world.c as
   much as to audio.c. */
static int spawnPed(Vector2 p, int kind) {
    Color pal[10] = { {200,60,60,255},{60,100,200,255},{230,200,60,255},{70,170,90,255},{190,90,190,255},{230,230,230,255},{240,140,50,255},{90,200,200,255},{120,80,50,255},{50,50,60,255} };
    for (int i = 0; i < MAXPED; i++) if (!peds[i].on) {
        Ped *q = &peds[i]; memset(q, 0, sizeof *q); q->on = true; q->p = p; q->kind = kind; q->hp = 50; q->dir = (int)(rnd() % 4); q->t = rf(1, 4); q->talk = rnd(); q->shirt = pal[ri(0, 9)]; q->ang = q->dir * PI_F / 2;
        snprintf(q->name, 40, "%s %s", FN[ri(0, 19)], LN[ri(0, 19)]);
        if (kind == P_COP) { q->hp = 70; q->shirt = (Color){ 30, 50, 120, 255 }; q->wep = 1; snprintf(q->name, 40, "Officer %s", LN[ri(0, 19)]); }
        if (kind == P_GANG) { q->hp = 70; q->shirt = (Color){ 150, 40, 40, 255 }; q->wep = ri(1, 2); }
        if (kind == P_HIT) { q->hp = 90; q->shirt = (Color){ 240, 240, 235, 255 }; q->wep = 2; }
        if (kind == P_INV) { q->hp = 80; q->shirt = (Color){ 40, 40, 90, 255 }; q->wep = 1; snprintf(q->name, 40, "Investigator %s", LN[ri(0, 19)]); }
        return i;
    }
    return -1;
}
/* ---- car classes --------------------------------------------------
   model 0 sedan, 1 muscle, 2 van, 3 cop interceptor, 4 taxi, 5 pickup,
   6 sport compact, 7 SUV, 8 muscle coupe (spoiler), 9 stretch limo,
   10 sport motorcycle, 11 sedan (variant), 12 cruiser motorcycle.
   Each class has its own top speed, acceleration, handling (steering
   responsiveness multiplier used by carPhys) and durability (maxHp):
   bikes are the fastest/most agile but have the least hp and leave
   their rider far more exposed in a crash; vans/trucks/the limo are
   slow and sluggish to turn but soak up a lot of punishment. */
#define NCARMODEL 13
static int spawnCar(Vector2 p, int dir, int model, int kind) {
    static const float len[NCARMODEL] = { 40,40,50,42,42, 46,40,52,66,80, 26,44,30 };
    static const float wid[NCARMODEL] = { 20,19,24,20,20, 24,19,24,26,26, 10,22,12 };
    static const float mx[NCARMODEL]  = { 300,400,240,390,300, 300,460,240,210,220, 420,280,340 };
    static const float ac[NCARMODEL]  = { 240,330,170,340,240, 220,380,170,130,120, 420,200,330 };
    static const float hd[NCARMODEL]  = { 1.0f,1.15f,0.75f,1.1f,1.0f, 0.85f,1.25f,0.8f,0.9f,0.65f, 1.7f,1.0f,1.45f };
    static const float hp[NCARMODEL]  = { 100,90,150,120,100, 150,80,160,140,170, 45,100,60 };
    static const bool  bk[NCARMODEL]  = { false,false,false,false,false, false,false,false,false,false, true,false,true };
    if (model < 0 || model >= NCARMODEL) model = 0;
    Color pal[12] = { {200,40,40,255},{40,90,200,255},{225,225,225,255},{35,35,40,255},{60,160,90,255},{180,180,60,255},{150,70,170,255},{200,120,40,255},{40,170,170,255},{230,120,40,255},{120,90,200,255},{90,110,130,255} };
    for (int i = 0; i < MAXCAR; i++) if (!cars[i].on) {
        Car *c = &cars[i]; memset(c, 0, sizeof *c); c->on = true; c->p = p; c->dir = dir; c->ang = dir * PI_F / 2; c->kind = kind; c->model = model;
        c->driver = (kind == 2) ? 0 : 2; c->len = len[model]; c->wid = wid[model]; c->maxSpd = mx[model]; c->accel = ac[model]; c->handling = hd[model]; c->maxHp = hp[model]; c->hp = c->maxHp; c->bike = bk[model];
        c->col = pal[ri(0, 11)]; if (model == 3) c->col = (Color){ 235, 235, 240, 255 }; if (model == 4) c->col = (Color){ 240, 200, 30, 255 }; if (model == 1) c->col = pal[ri(0, 1) ? 0 : 6];
        if (kind == 1) { c->maxSpd *= 0.82f; c->accel *= 0.80f; } /* cop cars: slightly slower so they can be escaped */
        return i;
    }
    return -1;
}


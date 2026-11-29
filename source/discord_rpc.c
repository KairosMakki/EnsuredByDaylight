/* =====================================================================
   discord_rpc.c -- Discord "Rich Presence" status, hand-rolled IPC client
   =====================================================================
   A tiny, dependency-free client for Discord's local IPC protocol -- the
   same one the official discord-rpc/discord-game-sdk libraries speak.
   There's no network traffic and no external library: just a Unix domain
   socket (Linux/macOS) or a named pipe (Windows) to the Discord client
   running on the same machine, carrying small hand-built JSON frames.
   This keeps it consistent with the rest of the project (no external
   assets, one translation unit, nothing to link against).

     * discordInit()        call once at startup. Tries to connect and
                             handshake; if Discord isn't running (or this
                             platform/build has no socket support) it
                             just leaves itself disconnected and every
                             other call below becomes a no-op.
     * discordTick(dt)       call once per frame, from any top-level
                             screen. Figures out what the player is
                             currently doing (title screen, which story
                             chapter/stage, which heist phase, which side
                             job, free-roaming with N wanted stars, a
                             paused/shop/map/phone modal...) and pushes a
                             new SET_ACTIVITY frame to Discord whenever
                             that status actually changes, throttled so
                             we never spam Discord with updates.
     * discordShutdown()     closes the connection on exit.

   Depends on: entities.c (pl, st, modal, stars()), missions.c (chap,
   mstate, stage, ms[], NCH), heist_state.c (hPhase, hIdx, HD[], NHE,
   sjActiveI, sj[]). Read-only: this file never changes any gameplay
   state, so if the whole thing silently does nothing (Discord closed,
   platform unsupported, pipe busy) the game plays identically.

   One-time setup to get the little game icon showing up next to the
   status text: in the Discord Developer Portal, under this app's
   "Rich Presence > Art Assets", upload an image and name its asset key
   "ebd_logo" (see the "large_image" field below). Nothing here breaks
   if that's never done -- Discord just shows the text with no artwork. */
#ifdef _WIN32
/* raylib.h (pulled in by header.h, included before this file) already
   defines its own Rectangle/CloseWindow/ShowCursor/etc. A plain
   <windows.h> drags in wingdi.h/winuser.h, whose same-named declarations
   clash with those -- so keep windows.h down to just the kernel32 file/
   pipe/process calls we actually use and nothing from GDI or USER32. */
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#define NOMINMAX
#include <windows.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#endif

#define DISCORD_APP_ID "1576476692011286528"

#ifdef _WIN32
static HANDLE dpipe = INVALID_HANDLE_VALUE;
#define DPIPE_OPEN (dpipe != INVALID_HANDLE_VALUE)
#else
static int dpipe = -1;
#define DPIPE_OPEN (dpipe >= 0)
#endif
static bool dConnected = false;
static float dReconnectT = 0;         /* counts down to the next connect attempt while disconnected */
static float dSendCooldown = 0;       /* Discord asks clients not to hammer SET_ACTIVITY; we rate-limit ourselves */
static bool dPending = false;         /* a status change arrived while we were still cooling down */
static char dPendingDetails[128] = "", dPendingState[128] = "";
static char dLastSig[256] = "";       /* "details|state" we last actually sent, so no-op frames aren't resent every frame */
static int64_t dStartEpoch = 0;       /* wall-clock time the current playthrough started, for Discord's "elapsed" timer */

static int discordPid(void) {
#ifdef _WIN32
    return (int)GetCurrentProcessId();
#else
    return (int)getpid();
#endif
}
static void discordCloseSocket(void) {
#ifdef _WIN32
    if (DPIPE_OPEN) CloseHandle(dpipe); dpipe = INVALID_HANDLE_VALUE;
#else
    if (DPIPE_OPEN) close(dpipe); dpipe = -1;
#endif
    dConnected = false; dPending = false; dLastSig[0] = 0;
}
static bool discordWriteRaw(const void *buf, int n) {
    if (!DPIPE_OPEN) return false;
#ifdef _WIN32
    DWORD w = 0; return WriteFile(dpipe, buf, (DWORD)n, &w, NULL) && (int)w == n;
#else
    return write(dpipe, buf, (size_t)n) == n;
#endif
}
static bool discordSendFrame(int op, const char *json) {
    int32_t hdr[2]; hdr[0] = op; hdr[1] = (int32_t)strlen(json);
    if (!discordWriteRaw(hdr, 8) || !discordWriteRaw(json, hdr[1])) { discordCloseSocket(); return false; }
    return true;
}
/* non-blocking drain of whatever Discord sends back (handshake ACK, SET_ACTIVITY ack, or
   nothing at all) -- we don't care about the content, just need to notice a closed pipe. */
static void discordDrain(void) {
    if (!DPIPE_OPEN) return;
    char buf[512];
#ifdef _WIN32
    for (;;) { DWORD avail = 0; if (!PeekNamedPipe(dpipe, NULL, 0, NULL, &avail, NULL)) { discordCloseSocket(); return; }
        if (avail == 0) return;
        DWORD r = 0; if (!ReadFile(dpipe, buf, sizeof buf, &r, NULL) || r == 0) { discordCloseSocket(); return; } }
#else
    for (;;) { ssize_t r = read(dpipe, buf, sizeof buf); if (r > 0) continue; if (r == 0) { discordCloseSocket(); return; }
        if (errno == EAGAIN || errno == EWOULDBLOCK) return; discordCloseSocket(); return; }
#endif
}
static bool discordConnect(void) {
#ifdef _WIN32
    for (int i = 0; i < 10 && !DPIPE_OPEN; i++) {
        char name[64]; snprintf(name, sizeof name, "\\\\.\\pipe\\discord-ipc-%d", i);
        HANDLE h = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) { dpipe = h; DWORD mode = PIPE_NOWAIT; SetNamedPipeHandleState(h, &mode, NULL, NULL); }
    }
#else
    const char *dirs[4] = { getenv("XDG_RUNTIME_DIR"), getenv("TMPDIR"), getenv("TMP"), "/tmp" };
    for (int d = 0; d < 4 && !DPIPE_OPEN; d++) {
        if (!dirs[d] || !dirs[d][0]) continue;
        for (int i = 0; i < 10 && !DPIPE_OPEN; i++) {
            struct sockaddr_un addr; memset(&addr, 0, sizeof addr); addr.sun_family = AF_UNIX;
            int n = snprintf(addr.sun_path, sizeof addr.sun_path, "%s/discord-ipc-%d", dirs[d], i);
            if (n < 0 || (size_t)n >= sizeof addr.sun_path) continue; /* runtime-dir path too long for a unix socket, skip it */
            int fd = socket(AF_UNIX, SOCK_STREAM, 0); if (fd < 0) continue;
            if (connect(fd, (struct sockaddr *)&addr, sizeof addr) == 0) dpipe = fd; else close(fd);
        }
    }
    if (DPIPE_OPEN) fcntl(dpipe, F_SETFL, fcntl(dpipe, F_GETFL, 0) | O_NONBLOCK);
#endif
    if (!DPIPE_OPEN) return false;
    char hs[96]; snprintf(hs, sizeof hs, "{\"v\":1,\"client_id\":\"%s\"}", DISCORD_APP_ID);
    if (!discordSendFrame(0, hs)) return false;
    dConnected = true; dLastSig[0] = 0; dSendCooldown = 0; return true;
}
static void discordInit(void) {
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN); /* a dead pipe should fail the write(), not kill the game */
#endif
    dStartEpoch = (int64_t)time(NULL);
    discordConnect(); /* fine if this fails -- discordTick() keeps retrying */
}
static void discordShutdown(void) {
    if (dConnected) discordSendFrame(2, "{}"); /* opcode 2 = CLOSE */
    discordCloseSocket();
}
static void jsonEsc(char *dst, int dstSize, const char *src) {
    int o = 0;
    for (int i = 0; src[i] && o < dstSize - 2; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '"' || c == '\\') { dst[o++] = '\\'; dst[o++] = (char)c; }
        else if (c == '\n' || c == '\r' || c == '\t') { dst[o++] = '\\'; dst[o++] = 'n'; }
        else if (c < 0x20) continue;
        else dst[o++] = (char)c;
    }
    dst[o] = 0;
}
/* ---- turn the current game state into a two-line status: "details" (top line) and
   "state" (second line, Discord's own terms). This is the only part of the file that
   actually looks at gameplay state, and it only reads it. */
static void discordDescribe(char *details, int dn, char *state, int sn) {
    if (st == ST_TITLE) { snprintf(details, dn, "At the title screen"); snprintf(state, sn, "Picking a seed"); return; }
    if (st == ST_CUT) { snprintf(details, dn, "Watching the ending"); snprintf(state, sn, "%s", CITY); return; }
    if (st == ST_END) { snprintf(details, dn, pl.hp <= 0 ? "Wasted" : "Game over"); snprintf(state, sn, "%s", CITY); return; }
    /* st == ST_PLAY from here on */
    if (modal == MO_PAUSE) { snprintf(details, dn, "Paused"); snprintf(state, sn, "Chapter %d of %d", chap + 1 > NCH ? NCH : chap + 1, NCH); return; }
    if (modal == MO_SHOP) { snprintf(details, dn, "At a shop"); snprintf(state, sn, "Buying supplies"); return; }
    if (modal == MO_MAP) { snprintf(details, dn, "Checking the map"); snprintf(state, sn, "%s", CITY); return; }
    if (modal == MO_PHONE) { snprintf(details, dn, "On the phone"); snprintf(state, sn, "Calling a taxi"); return; }
    if (hPhase > 0 && hIdx < NHE) {
        snprintf(details, dn, "Heist: %s", HD[hIdx].name);
        if (hPhase == 1) snprintf(state, sn, "Approaching the job");
        else if (hPhase == 2) snprintf(state, sn, "%s", hObj == 0 ? "Getting past the guards" : hObj == 1 ? "Cracking the safe" : "Grabbing the cash");
        else if (hPhase == 3) snprintf(state, sn, "Driving the crew to the drop");
        else snprintf(state, sn, "Holding the drop-off");
        return;
    }
    if (sjActiveI >= 0) { snprintf(details, dn, "Side job: %s", sj[sjActiveI].title); snprintf(state, sn, "In progress"); return; }
    if (mstate == 1 && chap < NCH) {
        Mission *m = &ms[chap]; Stage *s = &m->s[stage];
        snprintf(details, dn, "Chapter %d: %s", chap + 1, m->title);
        snprintf(state, sn, "%s", s->text[0] ? s->text : "In progress");
        return;
    }
    if (chap >= NCH) { snprintf(details, dn, "Ensured by Daylight"); snprintf(state, sn, "Free roam, story complete"); return; }
    snprintf(details, dn, "Chapter %d: %s", chap + 1, ms[chap].title);
    if (stars() > 0) snprintf(state, sn, "Wanted: %d star%s", stars(), stars() == 1 ? "" : "s");
    else if (pl.car >= 0) snprintf(state, sn, "Driving around %s", CITY);
    else snprintf(state, sn, "On foot in %s", CITY);
}
static void discordTick(float dt) {
    if (!dConnected) { dReconnectT -= dt; if (dReconnectT <= 0) { dReconnectT = 10.f; discordConnect(); } return; }
    discordDrain();
    if (!dConnected) return; /* discordDrain() may just have detected a closed pipe */
    if (dSendCooldown > 0) dSendCooldown -= dt;
    char details[128], state[128];
    discordDescribe(details, sizeof details, state, sizeof state);
    char sig[256]; snprintf(sig, sizeof sig, "%s|%s", details, state);
    if (strcmp(sig, dLastSig) != 0) { dPending = true; snprintf(dPendingDetails, sizeof dPendingDetails, "%s", details); snprintf(dPendingState, sizeof dPendingState, "%s", state); }
    if (dPending && dSendCooldown <= 0) {
        char ed[260], es[260]; jsonEsc(ed, sizeof ed, dPendingDetails); jsonEsc(es, sizeof es, dPendingState);
        char json[768];
        snprintf(json, sizeof json,
            "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%d,\"activity\":{\"details\":\"%s\",\"state\":\"%s\","
            "\"timestamps\":{\"start\":%lld},\"assets\":{\"large_image\":\"ebd_logo\",\"large_text\":\"Ensured by Daylight\"}}},"
            "\"nonce\":\"ebd-%u\"}",
            discordPid(), ed, es, (long long)dStartEpoch, (unsigned)rnd());
        if (discordSendFrame(1, json)) { snprintf(dLastSig, sizeof dLastSig, "%s|%s", dPendingDetails, dPendingState); dPending = false; dSendCooldown = 15.f; }
    }
}

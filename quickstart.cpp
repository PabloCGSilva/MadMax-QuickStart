// Quick Start for Mad Max (2015): the game opens in the last save, without the opening screens and the main menu.
// Once per launch: "exit to main menu" in the pause menu works as always.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "MinHook.h"

#define QS_VERSION "0.1.0-beta2 (GOG + Steam)"

static char g_dir[MAX_PATH];                            // the folder this plugin is in, with the last backslash
static ULONGLONG g_t0;
static int g_mode, g_watch; static float g_volume = 1.f;

static void Log(const char* f, ...) {
    char b[1024]; va_list v; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v);
    char p[MAX_PATH + 20]; snprintf(p, sizeof p, "%sQuickStart.log", g_dir);
    static SRWLOCK l = SRWLOCK_INIT; AcquireSRWLockExclusive(&l);
    FILE* h = nullptr; if (!fopen_s(&h, p, "a") && h) { SYSTEMTIME s; GetLocalTime(&s); fprintf(h, "[%02d:%02d:%02d +%7.2f] %s\n", s.wHour, s.wMinute, s.wSecond, (GetTickCount64() - g_t0) / 1000.0, b); fclose(h); }
    ReleaseSRWLockExclusive(&l);
}

// ---- the game: two builds. On GOG "stateChange" is CGameState::ChangeState; on Steam it is its caller, GameUpdate, which calls it first ----
enum { F_changeState, F_menuUpdate, F_follow, F_event, F_relay, F_screen, F_isActive, F_nodeCount, F_nodeAt, F_post, F_request, F_activate, F_hasAutosave, F_isIdle, F_mayLoad, F_loadAutosave, FUNCTIONS };
enum { V_state, V_reqState, V_loadStep, V_skipFrontEnd, V_inMainMenu, V_enterMainMenu, V_saves, VARIABLES };
struct Build { const char* name; uint32_t stamp; uintptr_t f[FUNCTIONS]; uint64_t code[FUNCTIONS]; uintptr_t v[VARIABLES]; };   // code: the first eight bytes of each function
static const Build BUILDS[] = {
    { "GOG", 0x566520B2, { 0x1403CBD40, 0x14025A870, 0x14024A9B0, 0x14025A270, 0x1402660F0, 0x14028C060, 0x140236880, 0x140F71FF0, 0x140F72000, 0x140007C00, 0x140262DB0, 0x140255950, 0x1404BFA30, 0x140492A10, 0x140492970, 0x1404BFAA0 },
      { 0x3D8020EC83485340ULL, 0x5541544157565540ULL, 0x8348554154415740ULL, 0x5541544157565540ULL, 0x6C894808245C8948ULL, 0x20EC834857565340ULL, 0x6C894808245C8948ULL, 0xC308408B08418B48ULL, 0xC148C28B08418B4CULL, 0xC74860EC83485340ULL, 0x5541544157565540ULL, 0x0000E5840FD28548ULL, 0xA80000012981B60FULL, 0x818B00000E8C918BULL, 0x694800000C20918BULL, 0x95E900000C20918BULL },
      { 0x14171A32C, 0x1416C4EE4, 0x1416C4EEC, 0x14171A328, 0x14171A32B, 0x1416C4EE1, 0x1417116C8 } },
    { "Steam", 0x5628A448, { 0x141FC8640, 0x141E1D770, 0x141E0CAB0, 0x141E1D170, 0x141E296F0, 0x141E54090, 0x141DF70B0, 0x143005BE0, 0x143005C00, 0x141B74880, 0x141E260F0, 0x141E18450, 0x1420D72A0, 0x1420A27B0, 0x1420A2660, 0x1420D7320 },
      { 0x6C894808245C8948ULL, 0x4155415441575655ULL, 0xEC83485541544157ULL, 0x4155415441575655ULL, 0x6C894808245C8948ULL, 0x4820EC8348575653ULL, 0x6C894808245C8948ULL, 0xC308408B08418B48ULL, 0xC148D08908418B4CULL, 0x44C74860EC834853ULL, 0x4155415441575655ULL, 0x0000F1840FD28548ULL, 0xA80000012981B60FULL, 0x818B00000E5C918BULL, 0x694800000C20918BULL, 0x65E900000C20918BULL },
      { 0x1417FDB2C, 0x14179EF44, 0x14179EF4C, 0x1417FDB28, 0x1417FDB2B, 0x14179EF41, 0x1417F4ED0 } } };
static const Build* g_b = &BUILDS[0];
template <class T> static T& Var(int i) { return *(T*)g_b->v[i]; }
static int& State()       { return Var<int>(V_state); }             // 0 none, 1 start-up, 2 loading, 3 running
static int& ReqState()    { return Var<int>(V_reqState); }          // 5 = no change asked
static int& LoadStep()    { return Var<int>(V_loadStep); }
static uint8_t& SkipFrontEnd()  { return Var<uint8_t>(V_skipFrontEnd); }    // read by the menu's state machine at start-up ("Skip FE")
static uint8_t& InMainMenu()    { return Var<uint8_t>(V_inMainMenu); }
static uint8_t& EnterMainMenu() { return Var<uint8_t>(V_enterMainMenu); }
static uint8_t* Saves()   { return Var<uint8_t*>(V_saves); }        // CSaveManager
static bool HasAutosave(void* s)  { return ((bool (*)(void*))g_b->f[F_hasAutosave])(s); }
static bool IsIdle(void* s)       { return ((bool (*)(void*))g_b->f[F_isIdle])(s); }
static int  MayLoad(void* s)      { return ((int (*)(void*))g_b->f[F_mayLoad])(s); }         // 0 = yes
static void LoadAutosave(void* s) { ((void (*)(void*))g_b->f[F_loadAutosave])(s); }          // what "Continue" calls

static void SendGameEvent(unsigned id) { ((void (*)(unsigned))g_b->f[F_post])(id); }
static void (*o_Post)(unsigned);
static void h_Post(unsigned id) {
    if (g_watch) { static unsigned seen[512]; static int n; bool old = false; for (int i = 0; i < n; i++) old |= seen[i] == id; if (!old && n < 512) { seen[n++] = id; Log("event %08X", id); } }
    o_Post(id);
}
static bool (*o_Request)(void*, unsigned);
static bool h_Request(void* p, unsigned id) { bool r = o_Request(p, id); static unsigned last; if (g_watch && (r || id != last)) Log("menu: transition %08X asked: %d", id, r); last = id; return r; }
static void (*o_Activate)(void*, void*);
static unsigned long long Offset(void* p, void* node) { __try { return (uint8_t*)node - **(uint8_t***)p; } __except (EXCEPTION_EXECUTE_HANDLER) { return (unsigned long long)node; } }
static volatile bool g_menuMode;                         // while the sound is put in the main menu's mode
static void h_Activate(void* p, void* node) { if (g_menuMode) { if (g_watch) Log("menu: main menu not shown"); return; } if (g_watch) Log("menu: state %llX on", Offset(p, node)); o_Activate(p, node); }

static const unsigned START_SAVE_ENUMERATION = 0xCFF8DFFA;      // the event the menu posts after "press any key"
static bool g_done;
static void Look() {
    static int last[12]; uint8_t* s = Saves(); int now[12] = { State(), ReqState(), LoadStep(), SkipFrontEnd(), InMainMenu(), EnterMainMenu(), s != nullptr };
    if (s) { now[7] = s[0xD0C]; now[8] = *(int*)(s + 0xC2C); now[9] = HasAutosave(s); now[10] = MayLoad(s); now[11] = s[0xD0A] | s[0xD08] << 1 | s[0xD11] << 2; }
    if (!memcmp(last, now, sizeof now)) return; memcpy(last, now, sizeof now);
    Log("state %d (asked %d) step %d, skip %d, in menu %d, to menu %d | saves %d: listed %d, state %X, autosave %d, may load %d, device/lock %d", now[0], now[1], now[2], now[3], now[4], now[5], now[6], now[7], now[8], now[9], now[10], now[11]);
}
// The menu is a state machine (graphs/gui/state_machine). "Resume game" in the main menu (node 230) leads to: loading screen on,
// "loading" as the state (so the end of the load turns the pause menu and the controls on), the game's own screens loaded.
static uint64_t NodeCount(void* g)          { return ((uint64_t (*)(void*))g_b->f[F_nodeCount])(g); }
static void* NodeAt(void* g, uint64_t i)    { return ((void* (*)(void*, uint64_t))g_b->f[F_nodeAt])(g, i); }
static unsigned NodeClass(void* n)          { return *(unsigned*)n; }
static bool Follow(void* p, void* n, unsigned exit) { return ((bool (*)(void*, void*, unsigned))g_b->f[F_follow])(p, n, exit); }   // the links of one exit of a node
static const unsigned RESUME_GAME = 0xA68F8186, NEXT = 0x95BBDCAD, SENT = 0xBE938FCE, HIDDEN = 0x8F950285, SCREEN = 0x830F13D0, EVENT = 0x012D8210, WRITE = 0x4438ED3B;
static const int NODES = 444, LEGAL = 222, MAIN_MENU = 230, LOADING = 233, LEGAL_OFF = 244, MENU_PREP = 170;
static volatile int g_resume;                           // "Resume game": 1 = asked, 2 = done, 3 = not possible
static volatile bool g_holdVideo, g_holdEvent;          // only between the end of the first load and the start of the save's load
static volatile int g_holdLoad;                         // 1 = from "Resume game" on, 2 = the save is loading, 3 = loaded, 0 = off
static void (*o_MenuUpdate)(void*);
static bool IsStateMachine(void* p) { __try { void* g = *(void**)p; return g && NodeCount(g) == NODES; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
// Before the main menu shows, the game puts its sound in the menu's mode ("flowmode_frontend"). The world stays silent if that never happened
// (0.1.0-beta1), so the step is followed here too, without showing the menu. True once the sound had a moment to notice.
static bool MenuSound(void* p) {
    static ULONGLONG at; if (at) return GetTickCount64() - at >= 400; if (!IsStateMachine(p)) return false; at = GetTickCount64();
    __try { void* n = NodeAt(*(void**)p, MENU_PREP); if (NodeClass(n) != EVENT) { Log("menu: no sound step"); return false; } g_menuMode = true; bool r = Follow(p, n, SENT); g_menuMode = false; Log("menu: sound in the menu's mode %d", r); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_menuMode = false; Log("menu: sound fault"); }
    return false;
}
static void Resume(void* p) {
    __try {
        void* g = *(void**)p; if (!g || NodeCount(g) != NODES) return; void *n = NodeAt(g, MAIN_MENU), *l = NodeAt(g, LEGAL), *s = NodeAt(g, LEGAL_OFF);
        if (NodeClass(NodeAt(g, LOADING)) != SCREEN || NodeClass(n) != SCREEN || NodeClass(l) != SCREEN || NodeClass(s) != WRITE || NodeClass(NodeAt(g, MENU_PREP)) != EVENT) { Log("the menu is not the one expected"); g_resume = 3; return; }
        g_resume = 2; g_holdLoad = 1; bool a = Follow(p, s, NEXT), r = Follow(p, n, RESUME_GAME); Log("menu: legal screen off %d, resume game %d", a, r);
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_resume = 3; g_holdLoad = 0; Log("menu: fault"); }
}
// The end of the menu's own load turns the loading screen off again before the save is in (black screen, the health bar drawn wrong).
// It stays until the save's load is over; then the game turns it off itself, or this does two seconds later.
static bool IsActive(void* p, void* n) { return ((bool (*)(void*, void*))g_b->f[F_isActive])(p, n); }
static int g_heldLoad; static ULONGLONG g_loadedAt;
static const unsigned OFF = 0x01F883C0;                  // a screen's inputs: 2803B9ED on, 01F883C0 off
static int (*o_Screen)(void*, void*, unsigned);
static int h_Screen(void* p, void* node, unsigned which) {
    if (g_holdLoad && which == OFF && node && IsStateMachine(p) && node == NodeAt(*(void**)p, LOADING)) {
        if (g_holdLoad < 3) { if (!g_heldLoad++) Log("menu: loading screen kept"); return 1; }
        g_holdLoad = 0; Log("menu: loading screen off (by the game)");
    }
    return o_Screen(p, node, which);
}
static void LoadingScreen(void* p) {
    if (g_holdLoad == 1 && State() == 2) g_holdLoad = 2;
    if (g_holdLoad == 2 && State() == 3) { g_holdLoad = 3; g_loadedAt = GetTickCount64(); Log("the save is loaded (loading screen kept %d times)", g_heldLoad); }
    if (g_holdLoad != 3 || GetTickCount64() - g_loadedAt < 2000 || !IsStateMachine(p)) return;
    void* n = NodeAt(*(void**)p, LOADING); g_holdLoad = 0; bool on = IsActive(p, n); Log("menu: loading screen off (on %d)", on); if (on) o_Screen(p, n, OFF);
}
static void h_MenuUpdate(void* p) { bool ready = (g_holdEvent || g_resume == 1) && MenuSound(p); if (g_resume == 1 && ready) Resume(p); if (g_holdLoad) LoadingScreen(p); o_MenuUpdate(p); }
// The legal screen starts the logo video when it is gone: not this time.
static bool (*o_OnOff)(void*, void*, unsigned);
static bool h_OnOff(void* p, void* node, unsigned which) {
    if (g_holdVideo && which == HIDDEN && IsStateMachine(p) && node == NodeAt(*(void**)p, LEGAL)) { g_holdVideo = false; Log("menu: logo video held back"); return true; }
    return o_OnOff(p, node, which);
}
// "resume_game" ends every load. The one of the menu's own load would end the save's loading screen before its time.
static bool (*o_Event)(void*, unsigned);
static bool h_Event(void* p, unsigned id) {
    if (g_holdEvent && id == RESUME_GAME && IsStateMachine(p)) { Log("menu: the first load's end held back"); return false; }
    return o_Event(p, id);
}
static bool (*o_Relay)(void*, unsigned);
static bool h_Relay(void* p, unsigned id) {
    if (g_holdEvent && id == RESUME_GAME && IsStateMachine(p)) { Log("menu: the first load's end held back (relay)"); return false; }
    return o_Relay(p, id);
}

// The first load of a launch builds the main menu's place in the world. When it is there, the menu's own "Resume game" is followed and the save loaded.
static void Tick() {
    if (g_watch) Look();
    static ULONGLONG doneAt; if (g_done && (g_holdVideo || g_holdEvent)) { if (!doneAt) doneAt = GetTickCount64(); else if (GetTickCount64() - doneAt > 3000) { g_holdVideo = g_holdEvent = false; Log("menu: nothing held back any more"); } }
    if (g_mode != 1 || g_done) return;
    uint8_t* s = Saves(); if (!s) return;
    static bool asked; if (State() == 2 && !asked) { asked = true; Log("asking for the list of saves"); SendGameEvent(START_SAVE_ENUMERATION); }
    bool menu = State() == 3 && InMainMenu();
    bool closing = State() == 2 && LoadStep() == 13 && EnterMainMenu();                 // the menu's place is about to open
    if (!menu && !closing) return;
    if (!s[0xD0C] || !IsIdle(s)) return;
    if (!HasAutosave(s) || MayLoad(s)) { g_done = true; Log("no save to go on with (saved game %d, needs an add-on %d): the menu as always", HasAutosave(s), MayLoad(s)); return; }
    if (closing) { g_holdEvent = true; return; }
    g_holdVideo = true;
    if (!g_resume) g_resume = 1; if (g_resume == 1) return;
    g_done = true; if (g_resume != 2) { g_holdVideo = g_holdEvent = false; return; }
    Log("loading the last save");
    LoadAutosave(s);
}
static void (*o_ChangeState)(void*);
static void SafeTick() { __try { Tick(); } __except (EXCEPTION_EXECUTE_HANDLER) { if (!g_done) { g_done = true; Log("fault: off"); } } }
static void h_ChangeState(void* p) { SafeTick(); o_ChangeState(p); }
static void (*o_GameUpdate)(void*, bool, float, void*, bool);
static void h_GameUpdate(void* p, bool a, float dt, void* cache, bool c) { SafeTick(); o_GameUpdate(p, a, dt, cache, c); }

// tests only: the game's whole mix quieter (TestVolume=)
static int (*o_SoundUpdate)(void*);
static int h_SoundUpdate(void* es) {
    static HMODULE ex = GetModuleHandleA("fmodex64.dll"), ev = GetModuleHandleA("fmod_event64.dll");
    static auto sys = (int (*)(void*, void**))GetProcAddress(ev, "FMOD_EventSystem_GetSystemObject"); static auto grp = (int (*)(void*, void**))GetProcAddress(ex, "FMOD_System_GetMasterChannelGroup");
    static auto vol = (int (*)(void*, float))GetProcAddress(ex, "FMOD_ChannelGroup_SetVolume");
    void *s = nullptr, *g = nullptr; if (sys && grp && vol && !sys(es, &s) && s && !grp(s, &g) && g) { int r = vol(g, g_volume); static bool said; if (!said) { said = true; Log("test volume %.2f: %d", g_volume, r); } }
    return o_SoundUpdate(es);
}

// the game's own code, or another mod's jump over its first five bytes
static bool CodeThere(int i) {
    __try { uint64_t now = *(const uint64_t*)g_b->f[i]; return now == g_b->code[i] || ((now & 0xFF) == 0xE9 && now >> 40 == g_b->code[i] >> 40); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static int CodeMissing() { for (int i = 0; i < FUNCTIONS; i++) if (!CodeThere(i)) return i; return -1; }
static bool Hook(const char* name, int i, void* to, void** from) {
    void* p = (void*)g_b->f[i]; MH_STATUS s = MH_CreateHook(p, to, from); if (s == MH_OK) s = MH_EnableHook(p);
    if (s != MH_OK) Log("%s: %s", name, MH_StatusToString(s));
    return s == MH_OK;
}
static DWORD WINAPI SoundLater(void*) {
    for (int i = 0; i < 600; i++, Sleep(50)) if (HMODULE m = GetModuleHandleA("fmod_event64.dll")) {
        void* f = (void*)GetProcAddress(m, "?update@EventSystem@FMOD@@QEAA?AW4FMOD_RESULT@@XZ"); MH_STATUS s = f ? MH_CreateHook(f, (void*)h_SoundUpdate, (void**)&o_SoundUpdate) : MH_UNKNOWN; if (s == MH_OK) s = MH_EnableHook(f);
        if (s != MH_OK) Log("test volume: %s", MH_StatusToString(s)); return 0;
    }
    return 0;
}

static void Start() {
    if (MH_Initialize() != MH_OK) { Log("MinHook failed"); return; }
    if (!Hook("menu", F_menuUpdate, (void*)h_MenuUpdate, (void**)&o_MenuUpdate) || !Hook("menu screens", F_follow, (void*)h_OnOff, (void**)&o_OnOff) || !Hook("menu events", F_event, (void*)h_Event, (void**)&o_Event)
        || !Hook("menu relay", F_relay, (void*)h_Relay, (void**)&o_Relay) || !Hook("menu screen on/off", F_screen, (void*)h_Screen, (void**)&o_Screen) || !Hook("menu state", F_activate, (void*)h_Activate, (void**)&o_Activate)) { Log("off"); return; }
    if (g_watch) {
        Hook("events", F_post, (void*)h_Post, (void**)&o_Post);
        Hook("menu request", F_request, (void*)h_Request, (void**)&o_Request);
    }
    if (g_b == &BUILDS[0] ? !Hook("state change", F_changeState, (void*)h_ChangeState, (void**)&o_ChangeState) : !Hook("game update", F_changeState, (void*)h_GameUpdate, (void**)&o_GameUpdate)) return;
    if (g_volume < 1.f) CloseHandle(CreateThread(nullptr, 0, SoundLater, nullptr, 0, nullptr));
    Log("ready");
}
// Steam's code is only there some seconds after the start: wait until every function is, unchanged for a moment.
static DWORD WINAPI StartLater(void*) {
    int good = 0; for (int i = 0; i < 6000 && good < 5; i++, Sleep(20)) good = CodeMissing() < 0 ? good + 1 : 0;
    if (good < 5) { Log("the game's code did not appear (function %d): off", CodeMissing()); return 0; }
    Start(); return 0;
}

BOOL APIENTRY DllMain(HMODULE m, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(m); g_t0 = GetTickCount64();
    GetModuleFileNameA(m, g_dir, MAX_PATH); if (char* s = strrchr(g_dir, '\\')) s[1] = 0;
    char p[MAX_PATH + 20], q[MAX_PATH + 30]; snprintf(p, sizeof p, "%sQuickStart.log", g_dir); snprintf(q, sizeof q, "%s.previous", p); MoveFileExA(p, q, MOVEFILE_REPLACE_EXISTING);
    snprintf(p, sizeof p, "%sQuickStart.ini", g_dir); char t[32];
    g_mode = GetPrivateProfileIntA("QuickStart", "Enabled", 1, p); g_watch = GetPrivateProfileIntA("QuickStart", "Watch", 0, p); GetPrivateProfileStringA("QuickStart", "TestVolume", "1", t, sizeof t, p); g_volume = (float)atof(t);
    Log("Quick Start %s, enabled %d, watch %d", QS_VERSION, g_mode, g_watch);
    const uint8_t* exe = (const uint8_t*)GetModuleHandleA(nullptr); const uint32_t stamp = *(const uint32_t*)(exe + *(const int*)(exe + 0x3C) + 8);
    g_b = nullptr; for (auto& k : BUILDS) if (k.stamp == stamp) g_b = &k;
    if (exe != (const uint8_t*)0x140000000 || !g_b) { g_b = &BUILDS[0]; Log("unknown version of the game (%08X): nothing is done", stamp); return TRUE; }
    Log("%s version", g_b->name);
    if (g_mode != 1 && !g_watch) { Log("off"); return TRUE; }
    if (g_b != &BUILDS[0]) CloseHandle(CreateThread(nullptr, 0, StartLater, nullptr, 0, nullptr));
    else if (int m = CodeMissing(); m >= 0) Log("other code in function %d: off", m); else Start();
    return TRUE;
}

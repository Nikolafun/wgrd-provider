// Two looks for the main menu: a Soviet television set and the allied command room. The layers (pictures, lights, two film frames, buttons) are ordinary
// interface components of the mod; they sit in four boxes that this file finds by their place. It shows the layers of the chosen side, starts and
// stops the films and reads the two buttons. The films are plain files in wgrd_data, played by the game's own film player.
#include "common.h"
static const int LOOKS = 2, WIDE = 512, HIGH = 384; // 0: Soviet, 1: NATO
struct Film { const wchar_t* file; BYTE path[16]; DWORD player, table; bool again; float base, last; DWORD tried; };
// The film frames of the mod name two files that the game brings but never shows; the bytes are the game's own hash of those names.
static Film F[LOOKS] = {{L"wgrd_data\\menu_ussr.wmv", {0xe0, 0x3f, 0xe6, 0xa9, 0xbc, 0x82, 0xff, 0xc3, 0x81, 0xb7, 0x0d, 0x43, 0xd4, 0xdf, 0xb6, 0xa0}, 0, 0, false, 0, 0, 0}, {L"wgrd_data\\menu_nato.wmv", {0x5a, 0xbd, 0x9e, 0x4f, 0x0d, 0x53, 0x91, 0x25, 0xf4, 0x2b, 0xe8, 0x6a, 0x30, 0x3e, 0xd2, 0x68}, 0, 0, false, 0, 0, 0}};
static bool g_on; static int g_side = 1; static DWORD g_menu_at, g_home_at, g_film_at; static bool g_home; static DWORD g_since;
// The loading screen is a film as well (assets\\videos\\outgame.wmv). If wgrd_data has a film for it, that one is shown; same size (1920 x 1200), no sound.
static const BYTE LOADING[16] = {0xf1, 0x31, 0x66, 0x4a, 0x29, 0xaf, 0x95, 0x94, 0xe5, 0xeb, 0x71, 0xc2, 0x5e, 0x2a, 0x4c, 0x42};
static DWORD Ago(DWORD at) { return at ? GetTickCount() - at : ~0u; }
static int Which(DWORD name) { BYTE h[16]; ((void* (__cdecl*)(void*, DWORD))0x513a40u)(h, name); for (int i = 0; i < LOOKS; ++i) if (!memcmp(h, F[i].path, 16)) return i; return -1; }
// ---- films ----
static bool Playing(DWORD player) { return *(BYTE*)(player + 0x116) != 0; }
// The game starts a film by itself only once, right after it was loaded. A film that was stopped (each one is, while the game starts up) needs its "play" function.
static void Play(DWORD player, int i) {
    const DWORD loader = *(DWORD*)(player + 0x104); if (Playing(player) || !*(DWORD*)(player + 0x100) || !loader || *(DWORD*)(loader + 8)) return; const DWORD state = *(DWORD*)(loader + 0x70); if (state != 2 && state != 3) return; // 1: still loading, 4: broken
    Film& f = F[i]; if (Ago(f.tried) < 300) return; f.tried = GetTickCount(); const DWORD d = *(DWORD*)(player + 0x100); const float fps = *(float*)(d + 0x18), length = fps > 1 ? *(int*)(d + 0x2c) / fps : 0;
    // it goes on where it was; at its end, or if it stopped at once, from the beginning
    const bool back = f.base + 3 > length || (f.base > 0 && f.last < 1); if (back) { ((void (__fastcall*)(DWORD, void*, int))0x74f540u)(d, nullptr, 1); f.base = 0; } f.last = 0;
    ((void (__fastcall*)(DWORD, void*))0x7dbc70u)(player, nullptr); static int said; if (++said <= 20) Log("menu: film %d started %s, second %d of %d, it was in state %d\r\n", i, back ? "from the beginning" : "again", (int)f.base, (int)length, state);
}
static void Stop(DWORD player) { if (Playing(player)) ((void (__fastcall*)(DWORD, void*, int))0x7dd210u)(player, nullptr, 1); } // back to the start
// The interface opens a film: its size and "has sound" come from a table of the game. All films of the interface share it, the loading screen and
// the tutorial too, so ours get new lines at its end. The table grows as the game itself lets it grow (space, size at +0x20, +0x2c; lines at +0x28).
static DWORD Line(DWORD table, int i) {
    DWORD &space = *(DWORD*)(table + 0x20), &lines = *(DWORD*)(table + 0x28), &count = *(DWORD*)(table + 0x2c); if (count > 1000 || !lines) return 0;
    for (DWORD k = 0; k < count; ++k) if (!memcmp((void*)(lines + 0x1c * k), F[i].path, 16)) return lines + 0x1c * k;
    if (count >= space) {
        const DWORD more = count + LOOKS, fresh = ((DWORD (__fastcall*)(DWORD, void*, DWORD))0x53c9d0u)(table + 0x20, nullptr, more); if (!fresh) return 0;
        memcpy((void*)fresh, (void*)lines, 0x1c * count); if (space) ((void (__cdecl*)(DWORD, DWORD))0x528b40u)(0, lines); lines = fresh; space = more;
    }
    return lines + 0x1c * count++;
}
typedef void (__fastcall *OpenFn)(DWORD player, void* edx, DWORD film, DWORD flag); static const DWORD OPEN_AT = 0x10e76e4u, OPEN_FN = 0x7d9f20u;
static void __fastcall OpenHook(DWORD player, void* edx, DWORD film, DWORD flag) {
    const int i = film ? Which(film + 0x18) : -1; const DWORD table = i >= 0 ? *(DWORD*)(film + 0x20) : 0;
    if (const DWORD line = table ? Line(table, i) : 0) {
        memcpy((void*)line, F[i].path, 16); *(DWORD*)(line + 0x10) = WIDE; *(DWORD*)(line + 0x14) = HIGH; *(DWORD*)(line + 0x18) = 1;
        F[i].player = player; F[i].table = table; Log("menu: film %d opened by the interface, %d films in the table\r\n", i, *(DWORD*)(table + 0x2c));
    }
    ((OpenFn)OPEN_FN)(player, edx, film, flag);
}
// The game asks the Windows Media reader for one sample after the other, on whichever of its threads is free, and takes every error for the end of the
// film. Some of these threads were never prepared for Windows components. So a function of ours sits in between that prepares the thread and asks again.
typedef HRESULT (__stdcall *SampleFn)(void*, DWORD, void**, void*, void*, void*, void*, void*); static void* g_reader[LOOKS]; static SampleFn g_ask; static const HRESULT OVER = (HRESULT)0xc00d0bcf;
static HRESULT __stdcall Sample(void* reader, DWORD stream, void** out, void* time, void* length, void* flags, void* number, void* which) {
    int i = LOOKS - 1; while (i >= 0 && g_reader[i] != reader) --i; const SampleFn ask = g_ask; HRESULT r = ask(reader, stream, out, time, length, flags, number, which); if (r == S_OK || r == OVER) return r;
    static HRESULT (__stdcall *prepare)(void*, DWORD); if (!prepare) { HMODULE m = LoadLibraryA("ole32.dll"); prepare = m ? (HRESULT (__stdcall*)(void*, DWORD))GetProcAddress(m, "CoInitializeEx") : nullptr; }
    const HRESULT c = prepare ? prepare(nullptr, 0) : -1; HRESULT again = ask(reader, stream, out, time, length, flags, number, which);
    static LONG said; if (InterlockedIncrement(&said) <= 40) Log("menu: film %d, stream %d, thread %d: Windows says %x; prepared (%x), then %x\r\n", i, stream & 0xffff, GetCurrentThreadId(), r, c, again); return again;
}
static void Between(int i, void* reader) { // one entry in the reader's own list of functions; it holds for every film
    DWORD* slot = *(DWORD**)reader + 7; DWORD now, old; g_reader[i] = reader; if (!Rd((DWORD)slot, &now, 4) || now == (DWORD)&Sample || g_ask) return;
    if (!VirtualProtect(slot, 4, PAGE_EXECUTE_READWRITE, &old)) return; g_ask = (SampleFn)now; *(volatile DWORD*)slot = (DWORD)&Sample; VirtualProtect(slot, 4, old, &old); Log("menu: film samples watched\r\n");
}
// The film player hands the stream of a packed file to the Windows Media reader. For ours the reader opens the file next to the game instead.
extern "C" HRESULT __stdcall OpenFilm(DWORD name, void* reader, void* stream) {
    void** vt = *(void***)reader; const int i = Which(name); wchar_t p[MAX_PATH]; BYTE h[16];
    if (i < 0 && (((void* (__cdecl*)(void*, DWORD))0x513a40u)(h, name), !memcmp(h, LOADING, 16)) && Beside(L"wgrd_data\\loading.wmv", p) && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) {
        const HRESULT r = ((HRESULT (__stdcall*)(void*, const wchar_t*))vt[3])(reader, p); static int said; if (++said <= 5) Log("menu: film of the loading screen %s (%x)\r\n", r < 0 ? "refused by Windows" : "opened", r); if (r >= 0) return r;
    }
    if (i >= 0 && Beside(F[i].file, p)) {
        HRESULT r = ((HRESULT (__stdcall*)(void*, const wchar_t*))vt[3])(reader, p); Log("menu: film %d, file %s (%x)\r\n", i, r < 0 ? "refused by Windows" : "opened", r); if (r >= 0) { Between(i, reader); return r; }
    }
    return ((HRESULT (__stdcall*)(void*, void*))vt[23])(reader, stream);
}
__attribute__((naked)) static void OpenStub() { __asm__("movl -68(%ebp), %eax\n popl %edx\n pushl %eax\n pushl %edx\n jmp _OpenFilm@12"); }
static bool TakeReader() {
    static const DWORD AT = 0x74e68du; static const BYTE want[8] = {0x8b, 0x01, 0xff, 0x50, 0x5c, 0x89, 0x45, 0xb4}; BYTE cur[8]; DWORD old; if (!Rd(AT, cur, 8) || memcmp(cur, want, 8) || !VirtualProtect((void*)AT, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    BYTE put[5] = {0xe8}; *(DWORD*)(put + 1) = (DWORD)&OpenStub - (AT + 5); memcpy((void*)AT, put, 5); VirtualProtect((void*)AT, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)AT, 5); return true;
}
// The menu music goes quiet while a film is heard. The game never writes this wish itself, so the old value can come back later.
static float g_music = 1; static bool g_quiet; static CRITICAL_SECTION g_lock;
static const bool SOUND = false; // the films are silent now, so the menu music just goes on
static void Music(bool quiet) {
    EnterCriticalSection(&g_lock); DWORD s = *(DWORD*)0x2011f90u, f = 0; if (s && Rd(s + 0x144, &s, 4) && s && Rd(s + 0x5e4, &f, 4) && f) {
        float& want = *(float*)(f + 0x18); if (quiet && !g_quiet) { g_music = want; g_quiet = true; } if (quiet) want = 0; else if (g_quiet) { want = g_music; g_quiet = false; }
    } LeaveCriticalSection(&g_lock);
}
// Runs for every film of the game once per picture; acts only on ours.
typedef void (__fastcall *StepFn)(DWORD part, void* edx); static const DWORD STEP_SLOT = 0x196c8a4u, STEP_FN = 0x7da9d0u;
static void __fastcall StepHook(DWORD part, void* edx) {
    const Spent t(0);
    const DWORD player = part - 0x18; int i = -1; for (int k = 0; k < LOOKS; ++k) if (F[k].player == player && F[k].table == *(DWORD*)(player + 0x9c)) i = k;
    if (i >= 0) {
        const bool shown = g_on && Ago(g_menu_at) < 1000, mine = shown && i == g_side; BYTE& self = *(BYTE*)(player + 0x119); float& loud = *(float*)(player + 0xe0); g_film_at = GetTickCount();
        if (F[i].again || !mine) { F[i].again = false; if (Playing(player)) F[i].base = F[i].last = 0; Stop(player); } self = mine; if (mine && g_home) Play(player, i);
        const float goal = mine && g_home && Ago(g_home_at) < 300 ? 1.0f : 0.0f; if (!mine) loud = 0; else if (loud < goal) loud = loud + 0.08f > 1 ? 1 : loud + 0.08f; else if (loud > goal) loud = loud - 0.08f < 0 ? 0 : loud - 0.08f;
        if (SOUND && (mine || !shown)) Music(mine && goal > 0 && Playing(player));
        if (mine) { static int said; if (Playing(player) && said < 6) { static bool was[LOOKS]; if (!was[i]) { was[i] = true; ++said; DWORD d = *(DWORD*)(player + 0x100); Log("menu: film %d plays after %d ms, %dx%d, %d pictures, %d per second\r\n", i, (int)Ago(g_since), *(int*)(d + 0xc), *(int*)(d + 0x10), *(int*)(d + 0x2c), (int)*(float*)(d + 0x18)); } } }
    }
    const bool was = i >= 0 && Playing(player); ((StepFn)STEP_FN)(part, edx); if (i < 0) return; if (Playing(player)) F[i].last = *(float*)(player + 0xd8);
    else if (was) { F[i].base += F[i].last; static int said; if (++said <= 20) Log("menu: film %d stopped by the game at second %d\r\n", i, (int)F[i].base); }
}
static DWORD WINAPI Watch(LPVOID) { for (;; Sleep(250)) if (g_quiet && (Ago(g_film_at) > 700 || Ago(g_menu_at) > 1200)) Music(false); } // a battle starts: the films are gone, the music returns
// ---- choice ----
static const wchar_t KEEP[] = L"wgrd_data\\menu_side.txt";
static void Choose(int side) {
    if (side == g_side) return;
    g_side = side; F[side].again = true; g_since = GetTickCount(); wchar_t p[MAX_PATH]; DWORD n; if (Beside(KEEP, p)) { HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (f != INVALID_HANDLE_VALUE) { WriteFile(f, side ? "nato\r\n" : "ussr\r\n", 6, &n, nullptr); CloseHandle(f); } }
    Log("menu: side %d chosen\r\n", side);
}
// ---- layers ----
static int Kids(DWORD o, DWORD* kid, int most) { int n = 0; for (DWORD c = *(DWORD*)(o + 0x58); c && c != o + 0x54 && n < most; c = *(DWORD*)(c + 4)) kid[n++] = c - 8; return n; } // newest first
static DWORD Father(DWORD o) { DWORD l = *(DWORD*)(o + 8); return l ? l - 0x54 : 0; }
static const char* Class(DWORD o) { DWORD vt = 0, col = 0, td = 0; static char name[80]; return Rd(o, &vt, 4) && Rd(vt - 4, &col, 4) && Rd(col + 12, &td, 4) && Rd(td + 12, name, 79) ? (name[79] = 0, name) : "?"; }
static bool Home(DWORD box) { // no panel is open on the screen: panels live in the neighbour of the screen's own layers
    static const DWORD PANELS = 0x1a09c60u; DWORD own = Father(box), screen = own ? Father(own) : 0, kid[24]; if (!screen) return true;
    const int n = Kids(screen, kid, 24); bool open = false; DWORD what = 0;
    for (int i = 0; i < n; ++i) if (kid[i] != own && *(DWORD*)kid[i] == PANELS && (*(BYTE*)(kid[i] + 0x26) & 1)) { DWORD in[24]; const int m = Kids(kid[i], in, 24); for (int k = 0; k < m; ++k) if (*(BYTE*)(in[k] + 0x26) & 1) { open = true; what = *(DWORD*)in[k]; if (what == PANELS) { DWORD d[4]; if (!Kids(in[k], d, 4)) open = false; } if (open) { what = in[k]; break; } } }
    static int was = -1, said; if (was != open && said < 40) { was = open; ++said; Log("menu: %s %s\r\n", open ? "panel" : "home", open ? Class(what) : ""); }
    return !open;
}
static bool Under(DWORD o) { // the mouse is over a drawn layer
    const float* b = (const float*)(o + 0x14); HWND w = GetForegroundWindow(); DWORD pid = 0; POINT p; GetWindowThreadProcessId(w, &pid);
    return (*(BYTE*)(o + 0x26) & 8) && pid == GetCurrentProcessId() && GetCursorPos(&p) && ScreenToClient(w, &p) && p.x >= b[0] && p.x < b[2] && p.y >= b[1] && p.y < b[3];
}
// The buttons move like the game's own: the light under the mouse fades in and out, a held button is darker, a released one flashes.
// A drawn picture keeps its colour at +0x50. Our button pictures hold colour times opacity, so all four parts are scaled together;
// less opacity with the same colour makes it glow.
static const DWORD PICTURE = 0x19e95ecu;
static struct { float over, on, flash; } g_look[LOOKS]; static int g_held = -1; static bool g_was_down; static DWORD g_look_at;
static float Toward(float v, float goal, float step) { return v < goal ? (v + step > goal ? goal : v + step) : (v - step < goal ? goal : v - step); }
static float Soft(float t) { return t * t * (3 - 2 * t); }
static void Tint(DWORD picture, float part, float dark, float glow) {
    const DWORD c = (DWORD)(255 * part * (1 - dark) + .5f), a = (DWORD)(255 * part * (1 - glow) + .5f); *(volatile DWORD*)(picture + 0x50) = c | c << 8 | c << 16 | a << 24;
}
static void Buttons(const DWORD* k, bool* show) { // k: per side the pictures normal, under the mouse, chosen
    const DWORD now = GetTickCount(); DWORD gone = g_look_at ? now - g_look_at : 0; const bool fresh = !g_look_at || gone > 1000; if (gone > 100) gone = 100; g_look_at = now;
    const bool down = (GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0; bool over[LOOKS]; for (int s = 0; s < LOOKS; ++s) over[s] = Under(k[3 * s]);
    if (down && !g_was_down) { g_held = -1; for (int s = 0; s < LOOKS; ++s) if (over[s]) g_held = s; }
    if (!down && g_was_down && g_held >= 0) { if (over[g_held]) { g_look[g_held].flash = 1; Choose(g_held); } g_held = -1; }
    g_was_down = down;
    for (int s = 0; s < LOOKS; ++s) {
        auto& v = g_look[s]; const float over_to = over[s] ? 1.0f : 0.0f, on_to = g_side == s ? 1.0f : 0.0f; if (fresh) { v.over = over_to; v.on = on_to; v.flash = 0; }
        v.over = Toward(v.over, over_to, gone / (over[s] ? 120.0f : 220.0f)); v.on = Toward(v.on, on_to, gone / 200.0f); v.flash = Toward(v.flash, 0, gone / 320.0f);
        const float on = Soft(v.on), light = Soft(v.over), part[3] = {(1 - on) * (1 - light), (1 - on) * light, on}; const bool held = g_held == s && over[s];
        for (int i = 0; i < 3; ++i) {
            const DWORD picture = k[3 * s + i]; if (*(DWORD*)picture != PICTURE) { show[3 * s + i] = i == (g_side == s ? 2 : over[s] ? 1 : 0); continue; } // unknown kind: plain switching
            show[3 * s + i] = part[i] > .004f; const float glow = .5f * v.flash * v.flash + (i == 2 ? .12f * light : 0); Tint(picture, part[i], held ? .28f : 0, held ? 0 : glow);
        }
    }
}
bool MenuDraw(DWORD o) { // true: one of our boxes, its layers are set
    const float* at = (const float*)(o + 0x84); const float m1 = at[0] * 128; if (at[1] != 5 / 128.0f || !(m1 >= 1 && m1 <= 4) || m1 != (float)(int)m1) return false;
    static const int COUNT[4] = {1, 2, 4, 9}; const int box = (int)m1 - 1; if (box == 3) Frame("main menu"); const Spent t(1); DWORD kid[12], *k = kid; const int n = Kids(o, kid, 12); static bool told[4]; if (!told[box]) { told[box] = true; Log("menu: box %d found, %d layers\r\n", box, n); }
    if (n != COUNT[box]) return false;
    for (int i = 0; i < n / 2; ++i) { DWORD t = k[i]; k[i] = k[n - 1 - i]; k[n - 1 - i] = t; } // as in the mod: first layer first
    bool show[12] = {}; const bool su = g_on && g_side == 0; g_menu_at = GetTickCount();
    if (box == 0) show[0] = su; else if (box == 1) { // the television takes the place of the laptop, which has another outline
        show[0] = show[1] = su; DWORD own = Father(o), all[8]; if (own) for (int i = Kids(own, all, 8); i-- > 0;) if (all[i] != o) { BYTE& f = *(BYTE*)(all[i] + 0x26); if (su) f &= 0xfe; else f |= 1; }
    }
    else if (box == 2) { g_home = Home(o); g_home_at = GetTickCount(); if (!g_since) g_since = g_home_at; if (g_on && g_home) { show[g_side] = F[g_side].player != 0; show[g_side ? 2 : 3] = show[g_side]; } } // the game prepares only a film that is drawn, so it is shown before its first picture
    else {
        show[0] = !su; show[1] = su; show[2] = true; // left light blue or red; the right one is red anyway
        if (g_on) Buttons(k + 3, show + 3);
    }
    for (int i = 0; i < n; ++i) { volatile BYTE* f = (BYTE*)(k[i] + 0x26); if (show[i]) *f |= 1; else *f &= 0xfe; } return true;
}
void MenuInfo(DWORD o, DWORD to) { // after the last box was drawn
    if (*(const float*)(o + 0x84) * 128 != 4 || !g_on || !g_home || Ago(g_home_at) > 1000) return; DWORD kid[12]; if (Kids(o, kid, 12) != 9) return; const DWORD button = kid[5]; // newest first: 8..0, the first button's pictures are 3..5
    for (int i = 3; i <= 5; ++i) if ((*(BYTE*)(kid[i] + 0x26) & 9) == 9) { CheckDraw(to, (const float*)(kid[i] + 0x14)); SoundDraw(to); WeatherOptions(); return; } (void)button;
}
bool MenuStart() {
    wchar_t p[MAX_PATH]; for (auto& f : F) if (!Beside(f.file, p) || GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) { Log("menu: a film is missing\r\n"); return false; }
    char t[64]; if (ReadData(KEEP, t, sizeof t) && t[0] == 'u') g_side = 0; // NATO, until the player chooses the other side
    InitializeCriticalSection(&g_lock); Watched(&g_lock, "menu"); if (!TakeReader()) { Log("menu off: unexpected game version\r\n"); return false; }
    if (!SwapCall(OPEN_AT, OPEN_FN, (void*)&OpenHook) || !Swap(STEP_SLOT, STEP_FN, (void*)&StepHook, "menu films")) return false;
    HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr); if (h) CloseHandle(h); g_on = true; return true;
}

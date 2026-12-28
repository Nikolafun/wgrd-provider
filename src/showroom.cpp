#include "common.h"
// Armory in an open field. The game asks one function where a unit stands in the armory: the hangar for land and air units,
// a lake for ships. For the hangar this answers with a place from the data file, on the same armory map. The camera and the
// pair of units in the fire demonstration use the same function, so they move along. Ships stay where they are.
namespace showroom {
static const DWORD SPOT_FN = 0xd07ea0u, GROUND_FN = 0xbb0ec0u, WORLD = 0x201d31cu;
typedef float* (__cdecl* SpotFn)(float* out, DWORD ship);
static SpotFn g_spot; static float X, Y; static bool g_said; static volatile DWORD g_seen_at;
static float* __cdecl Spot(float* out, DWORD ship) {
    float* r = g_spot(out, ship); if (const DWORD w = *(DWORD*)WORLD; r && w && *(DWORD*)(w + 0x28)) { const float* b = (const float*)(*(DWORD*)(w + 0x28) + 4); if (r[0] > b[0] && r[1] > b[1] && r[0] < b[2] && r[1] < b[3]) g_seen_at = GetTickCount() | 1; } /* the place lies on this map: the armory */ if ((BYTE)ship || !r) return r;
    if (!(r[0] > 2400000 && r[0] < 2600000 && r[1] > 1740000 && r[1] < 1940000)) return r; // not the hangar of the armory map
    float at[3] = {X, Y, r[2]}; DWORD world = *(DWORD*)WORLD; if (!world) return r;
    float z = ((float (__fastcall*)(DWORD, void*, const float*, DWORD))GROUND_FN)(world, nullptr, at, 1);
    if (!(z > 1000 && z < 200000)) { if (!g_said) { g_said = true; Log("showroom: no ground there, hangar kept\r\n"); } return r; }
    if (!g_said) { const float bed = ((float (__fastcall*)(DWORD, void*, const float*, DWORD))GROUND_FN)(world, nullptr, at, 0); Log("showroom: ground %d, with water %d\r\n", (int)bed, (int)z); }
    if (!g_said) { g_said = true; Log("showroom: hangar %d,%d,%d moved to %d,%d,%d\r\n", (int)r[0], (int)r[1], (int)r[2], (int)X, (int)Y, (int)z); }
    r[0] = X; r[1] = Y; r[2] = z; return r;
}
// showroom.txt:  field <x> <y>    game units on the armory map
static bool On() {
    static char text[2048]; if (!ReadData(L"wgrd_data\\showroom.txt", text, sizeof text)) { Log("showroom: no data file\r\n"); return false; }
    char *at = text, *w[3]; int n, x, y, lines = 0;
    while ((n = NextLine(at, w, 3)) >= 0) {
        if (n != 3 || strcmp(w[0], "field") || !Number(w[1], x) || !Number(w[2], y) || x < 100000 || x > 2520000 || y < 100000 || y > 1860000 || ++lines > 1) { Log("showroom: bad data line\r\n"); return false; }
    }
    if (!lines) return false;
    X = (float)x; Y = (float)y;
    static const BYTE want[5] = {0x83, 0xec, 0x0c, 0x53, 0x56}; BYTE cur[5]; DWORD old; // three whole instructions
    if (!Rd(SPOT_FN, cur, 5) || memcmp(cur, want, 5)) { Log("showroom off: unexpected game version\r\n"); return false; }
    BYTE* t = (BYTE*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!t) return false;
    memcpy(t, want, 5); t[5] = 0xe9; *(DWORD*)(t + 6) = SPOT_FN + 5 - ((DWORD)t + 10); g_spot = (SpotFn)t;
    if (!VirtualProtect((void*)SPOT_FN, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(volatile DWORD*)(SPOT_FN + 1) = (DWORD)&Spot - (SPOT_FN + 5); *(volatile BYTE*)SPOT_FN = 0xe9;
    VirtualProtect((void*)SPOT_FN, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)SPOT_FN, 5); return true;
}
}
// Is this the armory? It is a small battle of its own, and it asks for the place of each unit that it shows. For the picture only.
bool InArmory() { static int battle; const int b = Battle(); if (b != battle) { battle = b; if (GetTickCount() - showroom::g_seen_at > 3000) showroom::g_seen_at = 0; } return showroom::g_seen_at != 0; }
bool ShowroomStart() { return showroom::On(); }

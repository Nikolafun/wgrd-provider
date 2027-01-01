#include "common.h"
// Where a unit stands in the armory. The game asks one function: the hangar for land and air units, a lake for ships. This answers with a place from the data file,
// in an open field of the same map or, when the mod has taken another map for the armory, at the places of that map: one for each side and one for ships.
// The camera and the pair of units that are compared use the same function.
namespace showroom {
static const DWORD SPOT_FN = 0xd07ea0u, GROUND_FN = 0xbb0ec0u, WORLD = 0x201d31cu;
typedef float* (__cdecl* SpotFn)(float* out, DWORD ship);
enum { FIELD, BASE, TOWN, SEA, PLACES }; // the field of the game's own armory map; on the mod's map: NATO at the air base, the East in a town, ships
static SpotFn g_spot; static struct { int x, y, size; } P[PLACES]; static bool g_east, g_told[PLACES]; static volatile DWORD g_seen_at;
static int Pick(DWORD world, bool ship) { // which of the places of the data file belongs to the map that is loaded: its size tells
    const float* b = (const float*)(*(DWORD*)(world + 0x28) + 4); const float wide = b[2] - b[0]; static float said; if (wide != said) { said = wide; Log("showroom: armory map %d wide\r\n", (int)wide); }
    auto fits = [&](int i) { const float d = wide - P[i].size; return P[i].size && d > -100000 && d < 100000; };
    if (fits(BASE)) return ship ? fits(SEA) ? SEA : BASE : g_east && fits(TOWN) ? TOWN : BASE;
    return !ship && P[FIELD].size ? FIELD : -1;
}
static float g_last[2]; static volatile DWORD g_last_at; // the place given last
static float* Given(float* r) { g_last[0] = r[0]; g_last[1] = r[1]; g_last_at = GetTickCount() | 1; return r; }
static float* __cdecl Spot(float* out, DWORD ship) {
    float* r = g_spot(out, ship); const DWORD world = *(DWORD*)WORLD; if (!r || !world || !*(DWORD*)(world + 0x28)) return r;
    // the two places of the armory's own scenario, the hangar and the lake; no battle has them
    if (!((BYTE)ship ? r[0] > 740000 && r[0] < 840000 && r[1] > 850000 && r[1] < 950000 : r[0] > 2400000 && r[0] < 2600000 && r[1] > 1740000 && r[1] < 1940000)) return r;
    g_seen_at = GetTickCount() | 1; const int i = Pick(world, (BYTE)ship != 0); if (i < 0) return Given(r); float at[3] = {(float)P[i].x, (float)P[i].y, r[2]};
    const float z = ((float (__fastcall*)(DWORD, void*, const float*, DWORD))GROUND_FN)(world, nullptr, at, 1); const bool ok = z > 1000 && z < 200000;
    if (!g_told[i]) { g_told[i] = true; Log(ok ? "showroom: place %d at %d,%d,%d\r\n" : "showroom: no ground at place %d, %d,%d,%d\r\n", i, P[i].x, P[i].y, (int)z); } if (!ok) return Given(r);
    r[0] = at[0]; r[1] = at[1]; r[2] = z; return Given(r);
}
// The unit that is shown changes. The camera looks at a unit nobody sees, made once for land and once for ships (the keeper's first two numbers). Is the next unit one of the other side,
// the one for land goes to the other place first. This is the picture of one computer: the armory is no battle.
static const DWORD SHOW_FN = 0xd0af80u, COOKIE = 0x1dd1718u; static void (__fastcall* g_show)(DWORD self, void*);
static void __fastcall Show(DWORD self, void*) {
    DWORD part[3] = {}, anchor = ~0u; const DWORD world = *(DWORD*)WORLD;
    if (Rd(self + 0x24, part, 12) && part[1] && world && *(DWORD*)(world + 0x28)) if (const int side = UnitSide(part[1]); side >= 0 && (side == 1) != g_east) {
        g_east = side == 1; const int i = Pick(world, false);
        if ((i == BASE || i == TOWN) && Rd(part[0], &anchor, 4) && anchor != ~0u) { const bool ok = PlaceUnit(anchor, (float)P[i].x, (float)P[i].y); static int said; if (++said <= 6) Log("showroom: view goes to place %d%s\r\n", i, ok ? "" : ", but its unit was not found"); }
    }
    g_show(self, nullptr);
}
static void Sides() {
    BYTE b[8]; if (!Rd(SHOW_FN, b, 8) || b[0] != 0x83 || b[1] != 0xec || b[2] != 0x18 || b[3] != 0xa1 || *(DWORD*)(b + 4) != COOKIE) { Log("showroom: one place for both sides, unexpected game version\r\n"); P[TOWN].size = 0; return; }
    BYTE* t = (BYTE*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); DWORD old; if (!t) return; memcpy(t, b, 8); t[8] = 0xe9; *(DWORD*)(t + 9) = SHOW_FN + 8 - ((DWORD)t + 13); g_show = (void (__fastcall*)(DWORD, void*))t;
    if (!VirtualProtect((void*)SHOW_FN, 5, PAGE_EXECUTE_READWRITE, &old)) return; *(volatile DWORD*)(SHOW_FN + 1) = (DWORD)&Show - (SHOW_FN + 5); *(volatile BYTE*)SHOW_FN = 0xe9; VirtualProtect((void*)SHOW_FN, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)SHOW_FN, 8);
}
// Two units side by side. The game puts them 2 x 1075 units (29 m) apart, too far to compare them. Its two sums take the number from here instead; it is set each time the pair asks for its place.
// The keeper of the pair: the units at +0x10 and +0x14. Kept as an address only, and read with care.
static const DWORD PAIR_CALLS[2] = {0xd0693bu, 0xd069b3u}, PAIR_SUMS[2] = {0xd0695fu, 0xd069d5u}, PAIR_WAY = 0x19821a0u; static volatile DWORD g_keeper; static volatile float g_gap = 1075;
extern "C" void __cdecl PairPlace(DWORD keeper, DWORD a, DWORD b) {
    g_keeper = keeper; float gap = 370; const DWORD two[2] = {a, b}; for (DWORD u : two) { int kind = 0; if (!u || !Rd(u + 0xf8, &kind, 4)) continue; if (kind == 9) gap = 1075; /* ships */ else if (kind == 6 && gap < 760) gap = 760; /* wings and rotors */ }
    g_gap = gap;
}
__attribute__((naked)) static void PairStub() { __asm__("pushal\n pushl -0x30(%ebp)\n pushl %edi\n pushl %esi\n call _PairPlace\n addl $12, %esp\n popal\n pushl $0xd07ea0\n ret"); }
static void Pair() {
    BYTE b[8]; bool ok = true; for (int i = 0; i < 2; ++i) { ok = ok && Rd(PAIR_CALLS[i], b, 5) && b[0] == 0xe8 && PAIR_CALLS[i] + 5 + *(DWORD*)(b + 1) == SPOT_FN; ok = ok && Rd(PAIR_SUMS[i], b, 8) && b[0] == 0xf3 && b[1] == 0x0f && b[2] == (i ? 0x5c : 0x58) && b[3] == 0x05 && *(DWORD*)(b + 4) == PAIR_WAY; }
    if (!ok) { Log("showroom: pair off, unexpected game version\r\n"); return; } for (int i = 0; i < 2; ++i) if (!SwapCall(PAIR_CALLS[i], SPOT_FN, (void*)&PairStub)) return;
    for (DWORD at : PAIR_SUMS) { DWORD old; if (VirtualProtect((void*)(at + 4), 4, PAGE_EXECUTE_READWRITE, &old)) { *(volatile DWORD*)(at + 4) = (DWORD)&g_gap; VirtualProtect((void*)(at + 4), 4, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)at, 8); } }
    Log("showroom: compared units stand close together\r\n");
}
// showroom.txt, game units:  field <x> <y>                 the game's own armory map
//                            base|town|sea <x> <y> <width>  a map of the mod as armory, known by its width; without town both sides stand at the base
static bool On() {
    static char text[2048]; if (!ReadData(L"wgrd_data\\showroom.txt", text, sizeof text)) { Log("showroom: no data file\r\n"); return false; }
    static const char* const NAME[PLACES] = {"field", "base", "town", "sea"}; char *at = text, *w[4]; int n, lines = 0;
    while ((n = NextLine(at, w, 4)) >= 0) {
        int i = 0, x, y, size = 2621440; while (n && i < PLACES && strcmp(w[0], NAME[i])) ++i;
        if (!n || i == PLACES || n != (i ? 4 : 3) || P[i].size || !Number(w[1], x) || !Number(w[2], y) || (i && !Number(w[3], size)) || size < 600000 || size > 4000000 || x < 20000 || x > size - 20000 || y < 20000 || y > size - 20000) { Log("showroom: bad data line\r\n"); return false; }
        P[i] = {x, y, size}; ++lines;
    }
    if (!lines) return false;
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
// The armory has just asked for a place and this is it, or the one of a pair beside it: nobody looks for a free one then (the second of a pair was sent far away, 1 Jan). No battle asks.
bool ArmoryPlace(float x, float y) { using namespace showroom; if (!g_last_at || GetTickCount() - g_last_at > 1500) return false; const float a = x - g_last[0], b = y - g_last[1]; return a > -1200 && a < 1200 && b > -1200 && b < 1200; }
bool Comparing() { DWORD u[2] = {}; const DWORD k = showroom::g_keeper; return k && Rd(k + 0x10, u, 8) && u[0] && u[1]; }
bool ShowroomStart() { showroom::Pair(); if (!showroom::On()) return false; if (showroom::P[showroom::TOWN].size) showroom::Sides(); return true; }

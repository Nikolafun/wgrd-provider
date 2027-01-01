// Loadout menus for the armory. Every combination of options is a prebuilt unit of the mod. Picking an option selects the
// matching unit through the game's own list handler. All units of one menu share one card limit.
// The mod describes its menus itself: each of its units carries a tag inside the NDF property AliasName, for example
//     T-80UM #menu 1 3.2.2 2.0.1
// = menu 1, three lists with 3, 2 and 2 options, this unit is option 2 / 0 / 1. "old" instead of the options marks a unit
// that only counts as a variant in older decks. Combinations may be missing: a list with only one possible option for the
// choices above it is not shown while that is its first option. No unit is known to this DLL; names of families stand only in pairs.h.
// Changes in the running game: three function pointers, two compare spots, four calls of the list and one call to
// the list builder. With no tagged units in the game all of them behave like the original code.
#include "common.h"
static const DWORD UNIT_VT = 0x19a8858u, SELECT_SLOT = 0x1a0c4ccu, SELECT_FN = 0x12bde40u;
static HHOOK g_hook;

// ---- the menus, read from the game's own unit table ----
static const int MENUS = 1088, /* from 1024 on: made here, see pairs.h */ PANELS = 640, MOST = 128, PIECES = 600; // the pictures sit left of the unit card, at x = 356 + a sixteenth of their number
static int g_joint; static bool g_shared[MENUS]; static int Rank(int menu) { int n = 0; for (int m = menu & ~63; m < menu; ++m) n += g_shared[m]; return n; } // which of the coalition's menus with one picture this is: its names are the pieces 6 * rank behind the picture's own ones
// The mod's number of a menu: bits 0 to 7 and 12 to 13 the menu, bits 8 to 11 the coalition.
static int MenuOf(int n) { return n < 0 ? -1 : (n & 255) | (n >> 12) << 8; } static int JointOf(int n) { return n < 0 ? 0 : n >> 8 & 15; }
static int PictureOf(int menu) { if (menu >= 1024) return 112; /* only its frame is used */ if (menu >= 512) return menu - 128; /* 384 to 639 left of the unit */ if (menu >= 256) return menu - 96; /* 160 to 287 left of the unit, 288 to 383 (menus 384 to 479) for transports */ if (g_joint && menu < 128 && g_shared[menu]) return 112 + 2 * (g_joint - 1) + (menu >= 64); /* "which nation's version": one picture for all of them in a coalition, two with a second list */ if (menu > 128 && menu < 144) return menu - 33; if (menu > 144 && menu < 160) return menu - 17; if (menu > 220 && menu < 224) return menu - 165; if (menu > 215 && menu < 220) return menu - 157; return menu >= 224 ? menu - 160 : menu >= 160 && menu < 200 ? menu - 144 : menu < 160 ? menu % 8 : menu % 8 + 8; } // menus that look the same share a panel: 0, 8, 16 .. the first one, 200, 208 .. the ninth; 160 to 199 have one each; from 176 on they are for transports and sit lower; 224 to 255 have one each again: panels 64 to 95, half a step further to the right; 145 to 159 have panels 128 to 142, three quarters of a step; 221 to 223 and 216 to 219 have 56 to 62, for transports
struct List { int row, title, count, top; };
struct Menu { List list[4]; int count, pieces, old; DWORD unit[MOST + 1]; volatile LONG listed; volatile bool ok; };
static Menu M[MENUS]; struct Spot { int menu, option; };
static const int SLOTS = 16384; struct Slot { DWORD unit; Spot at; }; static Slot g_slot[SLOTS]; static int g_slots; // all units of all menus, found by address
static void Keep(DWORD u, int menu, int option) {
    if (!u || g_slots >= SLOTS / 2) return;
    for (DWORD k = u >> 4;; ++k) { Slot& t = g_slot[k % SLOTS]; if (t.unit == u) return; if (!t.unit) { t.at = {menu, option}; t.unit = u; ++g_slots; return; } }
}
static const DWORD UNITS_AT = 0x201f2c0u; static DWORD g_table, g_total, g_version;
// Menus of a coalition. An entry with Menu = 256 * coalition + number counts only while a deck of that coalition (1 NORAD, 2 SOVKOR, 3 Germany and Canada, 4 USSR and East Germany, 5 USA and South Korea, 6 East Germany and Poland, 7 USSR and Poland) is open, and then instead of the usual menu of its unit: a menu
// that shares a unit with a coalition menu is left out as a whole. So a unit of one nation can be an option of the other nation's card there, and stays a card of its own everywhere else.
static int g_joint_built; static DWORD g_gone[256]; static int g_gones; // gone: units of a menu left out here that the coalition's menu does not offer. They are not listed
// The same vehicle in two nations. An entry with Menu = 0x100000, First = number of the vehicle and Second = its place among the nations that have it. Where a list could show several of them, a deck of allied nations, only the first one is listed.
struct Twin { DWORD unit; int group, rank; }; static const int TWINS = 1024, TWIN = 0x100000; static Twin g_twin[TWINS]; static int g_twins;
static bool Tank(DWORD u);
static bool Entry(int i, LoadoutRow& r, const bool* out) {
    if (!LoadoutEntry(i, r)) return false; const int joint = JointOf(r.menu); if (joint != 0 && (joint != g_joint || Tank(r.unit))) return false; /* tanks of an alliance: pairs.h */ r.menu = MenuOf(r.menu); return r.menu >= 0 && r.menu < MENUS && (joint || !out[r.menu]);
}
static bool Tag(DWORD u, char* out, int size) { // the alias text of a unit, as plain characters
    DWORD s = *(DWORD*)(u + 0x68), n, cap; if (!s || !Rd(s + 0x1c, &n, 4) || !Rd(s + 0x20, &cap, 4) || !n || n >= (DWORD)size) return false;
    DWORD p = s + 0xc; if (cap >= 8 && !Rd(s + 0xc, &p, 4)) return false;
    for (DWORD i = 0; i < n; ++i) { wchar_t c; if (!Rd(p + 2 * i, &c, 2)) return false; out[i] = c < 128 ? (char)c : '?'; }
    out[n] = 0; return true;
}
static bool Three(const char*& t, int* v) { // "3.2.2 "
    for (int i = 0; i < 3; ++i) { if (*t < '0' || *t > '9') return false; v[i] = *t++ - '0'; if (i < 2 && *t++ != '.') return false; }
    while (*t == ' ') ++t; return true;
}
#include "pairs.h"
#include "menus.h"
static bool Drawn(int menu) { return menu >= PAIR0 || WordsOf(menu); } // drawn by the add-on, see menus.h
static int PanelOf(int menu) { const int p = PictureOf(menu); return !Drawn(menu) ? p : (p > 31 && p < 64) || (p > 287 && p < 384) ? 32 : 112; } // of the two drawn ones only the frame is used; the lower one is for transports
// Builds the menus once per unit table. Runs on the game's thread, before anything asks for a variant.
static DWORD g_fob[8], g_fob_not[4]; static bool g_fob_on; // see Counts
static void Refresh() {
    static int built;     DWORD version; int rows = LoadoutEntries(version); DWORD p = *(DWORD*)UNITS_AT; if (!p) return;
    DWORD list = *(DWORD*)(p + 0x24), total = *(DWORD*)(p + 0x28); if (!list || !total || (list == g_table && total == g_total && version == g_version && g_joint == g_joint_built && g_allied == built)) return;
    g_table = list; g_total = total; g_version = version; g_joint_built = g_joint; built = g_allied; static Menu fresh[MENUS]; memset(fresh, 0, sizeof fresh); int tagged = 0; bool bad[MENUS] = {};
    // Entries of the mod's NDF data come first. Mods without them use the tags in AliasName.
    static int size[MENUS][3]; memset(size, 0, sizeof size); LoadoutRow r; DWORD kind; bool out[MENUS] = {}; memset(g_shared, 0, sizeof g_shared);
    if (g_joint) for (int i = 0; i < rows; ++i) if (LoadoutEntry(i, r) && JointOf(r.menu) == g_joint && MenuOf(r.menu) < MENUS) { const DWORD unit = r.unit; g_shared[MenuOf(r.menu)] = true; if (Tank(unit)) continue; for (int k = 0; k < rows; ++k) if (LoadoutEntry(k, r) && r.unit == unit && r.menu >= 0 && !JointOf(r.menu) && MenuOf(r.menu) < MENUS) out[MenuOf(r.menu)] = true; }
    g_twins = 0; for (int i = 0; i < rows && g_twins < TWINS; ++i) if (LoadoutEntry(i, r) && r.menu == TWIN) g_twin[g_twins++] = {r.unit, r.at[0], r.at[1]};
    g_gones = 0; if (g_joint) for (int i = 0; i < rows; ++i) if (LoadoutEntry(i, r) && r.menu >= 0 && !JointOf(r.menu) && MenuOf(r.menu) < MENUS && out[MenuOf(r.menu)]) {
        const DWORD unit = r.unit; bool kept = false; for (int k = 0; k < rows && !kept; ++k) kept = LoadoutEntry(k, r) && JointOf(r.menu) == g_joint && r.unit == unit; if (!kept && g_gones < 256) g_gone[g_gones++] = unit; }
    for (int i = 0; i < rows; ++i) if (Entry(i, r, out) && r.at[0] != 255) for (int k = 0; k < 3; ++k) if (r.at[k] >= size[r.menu][k]) size[r.menu][k] = r.at[k] + 1;
    for (int i = 0; i < rows; ++i) {
        if (LoadoutEntry(i, r) && !Entry(i, r, out)) continue; // of another coalition, or replaced here
        if (!Entry(i, r, out) || !Rd(r.unit, &kind, 4) || kind != UNIT_VT || r.menu < 0 || r.menu >= MENUS) { Log("loadouts: entry %d has no valid unit or menu\r\n", i); continue; }
        Menu& e = fresh[r.menu]; const int* dim = size[r.menu]; ++tagged;
        for (int k = 0; k < 3; ++k) { e.list[k + 1].count = dim[k]; if (dim[k] < 1 || dim[k] > 8) bad[r.menu] = true; } // a list with one option has no pieces and is never shown
        e.count = dim[0] * dim[1] * dim[2]; if (bad[r.menu] || e.count > MOST) { bad[r.menu] = true; continue; }
        if (r.at[0] == 255) { e.old = 1; e.unit[MOST] = r.unit; continue; }
        if (r.at[0] < 0 || r.at[1] < 0 || r.at[2] < 0) { bad[r.menu] = true; continue; }
        DWORD& slot = e.unit[r.at[0] + dim[0] * (r.at[1] + dim[1] * r.at[2])]; if (slot) bad[r.menu] = true; slot = r.unit;
    }
    for (DWORD i = 0; !rows && i < total; ++i) {
        DWORD u, vt; char text[96]; if (!Rd(list + 4 * i, &u, 4) || !u || !Rd(u, &vt, 4) || vt != UNIT_VT || !Tag(u, text, sizeof text)) continue;
        const char* t = strstr(text, "#menu "); if (!t) continue;
        t += 6; int m = *t - '0', dim[3], at[3]; ++tagged;
        if (m < 0 || m >= MENUS || *++t != ' ') { Log("loadouts: bad tag \"%s\"\r\n", text); continue; }
        ++t; Menu& e = fresh[m];
        if (!Three(t, dim)) { bad[m] = true; continue; }
        for (int k = 0; k < 3; ++k) { int& c = e.list[k + 1].count; if ((c && c != dim[k]) || dim[k] < 1 || dim[k] > 8) bad[m] = true; c = dim[k]; }
        e.count = dim[0] * dim[1] * dim[2]; if (e.count > MOST) { bad[m] = true; continue; }
        if (!strcmp(t, "old")) { e.old = 1; e.unit[MOST] = u; continue; }
        if (!Three(t, at) || at[0] >= dim[0] || at[1] >= dim[1] || at[2] >= dim[2]) { bad[m] = true; continue; }
        DWORD& slot = e.unit[at[0] + dim[0] * (at[1] + dim[1] * at[2])]; if (slot) bad[m] = true; slot = u;
    }
    FindPairs(fresh, bad, list, total);
    memset(g_slot, 0, sizeof g_slot); g_slots = 0;
    for (int m = 0; m < MENUS; ++m) {
        Menu& e = fresh[m]; if (!e.count) { M[m].ok = false; continue; }
        int found = 0, row = 1; for (int k = 0; k < e.count; ++k) found += e.unit[k] != 0;
        for (int i = 1; i <= 3; ++i) { e.list[i].row = row; if (e.list[i].count > 1) row += 3 * e.list[i].count; } { int rows = 0; for (int i = 1; i <= 3; ++i) if (e.list[i].count > 1) rows = i; for (int i = 1; i <= 3; ++i) e.list[i].top = 56 + 26 * rows; } // an open list hangs under the last row
        for (int i = 1; i <= 3; ++i) { e.list[i].title = row; if (e.list[i].count > 1) row += 1 + 3 * e.list[i].count; }
        e.pieces = row; bool ok = !bad[m] && found >= 2 && e.unit[0] && row <= PIECES; e.ok = false; M[m] = e; MemoryBarrier(); M[m].ok = ok; if (ok) { for (int k = 0; k < e.count; ++k) Keep(e.unit[k], m, k); if (e.old) Keep(e.unit[MOST], m, MOST); }
        static int said[MENUS]; const int now = 1 + ok + 2 * e.count + 256 * row; if (said[m] == now) continue; said[m] = now; // once, not again for every kind of deck
        Log("menu %d: %d.%d.%d, %d of %d units%s, %d pieces, %s\r\n", m, e.list[1].count, e.list[2].count, e.list[3].count, found, e.count, e.old ? " + old" : "", row, ok ? "on" : "OFF: tags do not fit together");
    }
    g_fob_on = FobPlanes(g_fob, g_fob_not) > 0;
    Log("loadouts: %d units in the game, %d in menus, from %s\r\n", total, tagged, rows ? "NDF entries" : "unit tags");
}
// Which menu and option is this unit? false for every other unit.
static bool Find(DWORD u, Spot& s) {
    if (!u) return false;
    for (DWORD k = u >> 4;; ++k) { const Slot& t = g_slot[k % SLOTS]; if (!t.unit) return false; if (t.unit == u) { s = t.at; return true; } } // the table is never full
}
static int MenuOf(DWORD u) { Spot s; return Find(u, s) ? s.menu : -1; }
static bool OnePart(DWORD a, DWORD b) { Spot s, t; return Find(a, s) && Find(b, t) && s.menu == t.menu; } // the tanks of a shared card, too: two cards for K1A1 and M1A1(HA) together, not two for each

// Replaces the game's "does this deck card contain this unit" test, which it uses only to count cards against
// the unit's card limit. All units of one menu share one limit, the highest one among them, and each unit keeps its own limit inside it: after two M-80A (3) there is still room for the one M-96 (1).
// The game counts the cards and compares with the limit of the unit asked for, so the first cards of the others that leave this one its room are not counted. That needs the start of the list of cards.
static const DWORD SAME_FN = 0xbcc220u; static const DWORD* g_first_card;
static bool Holds(const DWORD* card, DWORD unit) { return card[0] == unit || card[1] == unit || card[2] == unit; }
static bool Partner(const DWORD* card, DWORD unit) { return OnePart(unit, card[0]); } // transports never share: three M-80A leave the M-80A1 its own three cards
static int Packs(DWORD unit) { return (int)*(DWORD*)(unit + 0x90); }
static int Most(int menu) { int most = 0; for (int k = 0; k <= MOST; ++k) if (const DWORD u = M[menu].unit[k]) if (Packs(u) > most) most = Packs(u); return most; }
// The supply base and the planes that are one share the base's limit; a plane keeps its own limit inside it. 1: the plane, 2: the building
static int Fob(DWORD u) { if (!g_fob_on || !u) return 0; for (DWORD p : g_fob) if (p == u) return 1; DWORD v = 0; if (!Rd(u, &v, 4) || v != 0x19a8cc8u || *(DWORD*)(u + 0xa8) != 3) return 0; for (DWORD b : g_fob_not) if (b == u) return 0; return 2; }
static bool Counts(const DWORD* card, DWORD unit, const DWORD* first) {
    if (!unit) return false; if (Holds(card, unit)) return true;
    Refresh(); if (const int a = Fob(unit), b = a ? Fob(card[0]) : 0; a && b) {
        const int spare = a == 1 && b == 2 ? Packs(card[0]) - Packs(unit) : 0; if (spare <= 0 || !first || card < first || card - first > 4 * 200 || (card - first) % 4) return true;
        int before = 0; for (const DWORD* c = first; c < card; c += 4) before += !Holds(c, unit) && Fob(c[0]); return before >= spare; }
    const int m = MenuOf(unit); if (m < 0 || !Partner(card, unit)) return false;
    const int spare = Most(m) - Packs(unit); if (spare <= 0 || !first || card < first || card - first > 4 * 200 || (card - first) % 4) return true;
    int before = 0; for (const DWORD* c = first; c < card; c += 4) before += !Holds(c, unit) && Partner(c, unit); return before >= spare;
}
static bool __fastcall SameUnit(const DWORD* card, void*, DWORD unit) { return Counts(card, unit, g_first_card); }
extern "C" bool __cdecl SameInList(const DWORD* card, DWORD unit, const DWORD* first) { return Counts(card, unit, first); }
__attribute__((naked)) static void ListStub() { // the check of a whole deck: the cards it has kept so far are at [ebp - 0xac]
    __asm__("movl 4(%esp), %eax\n pushl -0xac(%ebp)\n pushl %eax\n pushl %ecx\n call _SameInList\n addl $12, %esp\n ret $4");
}
static bool __fastcall MayAdd(DWORD deck, void*, DWORD card) { // may this card go into the open deck?
    const DWORD* const was = g_first_card; g_first_card = *(const DWORD**)(deck + 0x28); const bool r = ((bool (__fastcall*)(DWORD, void*, DWORD))0xbeee20u)(deck, nullptr, card); g_first_card = was; return r;
}

static bool ShareLimit() {
    static const BYTE want[32] = {0x8b,0x44,0x24,0x04,0x85,0xc0,0x75,0x05,0x32,0xc0,0xc2,0x04,0x00,0x39,0x01,0x74,0x0a,0x39,0x41,0x04,0x74,0x05,0x39,0x41,0x08,0x75,0xed,0xb0,0x01,0xc2,0x04,0x00};
    BYTE cur[32]; DWORD old; if (!Rd(SAME_FN, cur, 32) || memcmp(cur, want, 32)) { Log("shared limit off: unexpected game version\r\n"); return false; }
    if (!VirtualProtect((void*)SAME_FN, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(volatile DWORD*)(SAME_FN + 1) = (DWORD)&SameUnit - (SAME_FN + 5); *(volatile BYTE*)SAME_FN = 0xe9;
    VirtualProtect((void*)SAME_FN, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)SAME_FN, 5);
    BYTE c[5]; const DWORD at[3] = {0xbebf34u, 0xbebf45u, 0xbebf56u}; bool ok = Rd(0x134e41fu, c, 5) && c[0] == 0xe8 && 0x134e41fu + 5 + *(DWORD*)(c + 1) == 0xbeee20u; for (DWORD x : at) ok = ok && Rd(x, c, 5) && c[0] == 0xe8 && x + 5 + *(DWORD*)(c + 1) == SAME_FN;
    if (ok) { for (DWORD x : at) SwapCall(x, SAME_FN, (void*)&ListStub); SwapCall(0x134e41fu, 0xbeee20u, (void*)&MayAdd); } Log("shared limit on%s\r\n", ok ? "" : ", one number for all"); return true;
}

// The "1/2" number in the unit list has its own loop over the deck. eax = deck card, edx = unit, esi = count.
extern "C" bool __cdecl SameForCounter(const DWORD* card, DWORD unit, const DWORD* first) { return Counts(card, unit, first); }
__attribute__((naked)) static void CounterStub() {
    __asm__("pushal\n pushl -0x78(%ebp)\n pushl %edx\n pushl %eax\n call _SameForCounter\n addl $12, %esp\n cmpb $1, %al\n popal\n ret");
}
static bool ShareCounter() {
    static const DWORD AT = 0x12bfbd2u; static const BYTE want[14] = {0x39,0x10,0x74,0x0a,0x39,0x50,0x04,0x74,0x05,0x39,0x50,0x08,0x75,0x01};
    BYTE cur[14], put[14] = {0xe8,0,0,0,0,0x75,0x08,0x90,0x90,0x90,0x90,0x90,0x90,0x90}; DWORD old;
    if (!Rd(AT, cur, 14) || memcmp(cur, want, 14)) { Log("shared counter off: unexpected game version\r\n"); return false; }
    *(DWORD*)(put + 1) = (DWORD)&CounterStub - (AT + 5);
    if (!VirtualProtect((void*)AT, 14, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy((void*)AT, put, 14); VirtualProtect((void*)AT, 14, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)AT, 14); Log("shared counter on\r\n"); return true;
}

// The armory asks this function whether a unit belongs in the list. The variants stay normal units for the rest of
// the game, so they can be bought in battle; only the armory list leaves out all but the chosen one.
static const DWORD FILTER_FN = 0xbeb9c0u; static const DWORD FILTER_CALLS[4] = {0x12bea8au, 0x12bebe6u, 0x12bfba6u, 0x12bfe45u};
typedef bool (__cdecl *FilterFn)(DWORD unit, DWORD a, DWORD b, DWORD c, DWORD d, DWORD e);
// The list is sorted by the units it goes through, so a variant would sit wherever its own price or upgrade chain puts it. The
// list therefore only goes through the first unit of a menu, and the chosen one is put in its place. The list works on its
// own copies of the unit rows, so the place can be written.
static int FirstOf(const Menu& e) { for (int i = 0; i < e.count; ++i) if (e.unit[i]) return i; return MOST; }
static bool Carries(DWORD unit, DWORD transport) { // the game's own rule: the transport or one it is an upgrade of is on the unit's list
    DWORD base, key, first, n, t; if (!Rd(0x2026170u, &base, 4) || !base || !Rd(base + 0x19c, &key, 4)) return false;
    DWORD m = ((DWORD (__fastcall*)(DWORD, void*, DWORD*))0xafc450u)(unit, nullptr, &key); if (!m || !Rd(m + 0x34, &first, 4) || !Rd(m + 0x38, &n, 4) || n > 500) return false;
    for (int up = 0; transport && up < 12; ++up) { for (DWORD i = 0; i < n; ++i) if (Rd(first + 4 * i, &t, 4) && t == transport) return true; if (!Rd(transport + 0xa4, &transport, 4)) break; }
    return false;
}
extern "C" bool __cdecl PlaceInList(DWORD* place, const DWORD* rider, DWORD a, DWORD b, DWORD c, DWORD d, DWORD e) {
    Refresh(); Spot s; DWORD u = *place; for (int i = 0; i < g_gones; ++i) if (g_gone[i] == u) return false;
    if (Find(u, s)) {
        const Menu& m = M[s.menu]; int now = m.listed, first = FirstOf(m);
        if (rider) { // what this infantry can ride in
            first = -1; for (int i = 0; i < m.count && first < 0; ++i) if (m.unit[i] && Carries(*rider, m.unit[i])) first = i;
            if (first < 0) return false;
            if (now < 0 || now >= m.count || !m.unit[now] || !Carries(*rider, m.unit[now])) now = first;
        }
        if (s.option != first) return false;
        if (now >= 0 && now < m.count && m.unit[now]) u = m.unit[now];
        if (!((FilterFn)FILTER_FN)(u, a, b, c, d, e)) { // a card of two nations while the list shows only one of them, or versions for different decks: the first version that fits
            if (rider) return false; int k = 0; for (; k < m.count; ++k) if (m.unit[k] && ((FilterFn)FILTER_FN)(m.unit[k], a, b, c, d, e)) break; if (k == m.count) return false; u = m.unit[k];
        }
        *place = u; return true;
    }
    if (!((FilterFn)FILTER_FN)(u, a, b, c, d, e)) return false;
    if (!rider) for (int i = 0; i < g_twins; ++i) if (g_twin[i].unit == u) { for (int k = 0; k < g_twins; ++k) if (g_twin[k].group == g_twin[i].group && g_twin[k].rank < g_twin[i].rank && g_twin[k].unit && ((FilterFn)FILTER_FN)(g_twin[k].unit, a, b, c, d, e)) return false; break; }
    return true;
}
// The calls push the unit and five more values; esi or edi is the place it was read from.
#define THUNK(name, place, rider) __attribute__((naked)) static void name() { __asm__("movl %esp, %eax\n pushl 24(%eax)\n pushl 20(%eax)\n pushl 16(%eax)\n pushl 12(%eax)\n pushl 8(%eax)\n pushl " rider "\n pushl " place "\n call _PlaceInList\n addl $28, %esp\n ret"); }
THUNK(PlaceEsi, "%esi", "$0") THUNK(PlaceEdi, "%edi", "$0") THUNK(PlaceRide, "%esi", "%edi")
bool SwapCall(DWORD at, DWORD want, void* hook) { // retargets one checked call instruction
    BYTE cur[5]; DWORD old; if (!Rd(at, cur, 5) || cur[0] != 0xe8 || at + 5 + *(DWORD*)(cur + 1) != want) return false;
    if (!VirtualProtect((void*)at, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(DWORD*)(at + 1) = (DWORD)hook - (at + 5); VirtualProtect((void*)at, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)at, 5); return true;
}
// The usual list of infantry goes through the transports in a loop of its own that never asks the filter: each transport of the
// squad's list and all its upgrades. There the last of the game's own questions about a pair (0x12cdc60) is the place to leave
// variants out. Of one menu only the first version that this squad can ride and this deck allows is kept, and the chosen one is
// put in its place. ebx is the list, with the deck at +0x110; edi is the place of the transport.
static const DWORD PAIR_CALL = 0x12bef37u, PAIR_FN = 0x12cdc60u;
// The game takes it for granted that an upgrade of a transport is a transport, too, and reads its passenger space without asking whether there is one.
// What cannot carry anybody is not offered instead. 0xb1c6d0 names the kind of the passenger space, 0xafc450 looks for it in a unit.
static const DWORD RIDE_FN = 0x12cdd60u, RIDE_CALLS[] = {0x12bec81u, 0x12bef1eu, 0x12bf21du, 0x12bfc1cu, 0x12bfec3u, 0x12c01a3u};
static bool __cdecl CanRide(DWORD filter, DWORD squad, DWORD t, BYTE* other, DWORD deck) {
    if (t) { DWORD kind = 0; ((void (__cdecl*)(DWORD*))0xb1c6d0u)(&kind); if (!((DWORD (__thiscall*)(DWORD, DWORD*))0xafc450u)(t, &kind)) return false; }
    return ((bool (__cdecl*)(DWORD, DWORD, DWORD, BYTE*, DWORD))RIDE_FN)(filter, squad, t, other, deck);
}
static bool PairFits(DWORD grid, DWORD squad, DWORD t) { // the questions the loop asked before, in its order
    typedef bool (__cdecl *OneFn)(DWORD); typedef DWORD (__cdecl *ThreeFn)(DWORD, DWORD, DWORD); typedef bool (__cdecl *FourFn)(DWORD, DWORD, DWORD, DWORD);
    const DWORD deck = *(DWORD*)(grid + 0x110); BYTE other[4] = {}; if (!Carries(squad, t)) return false;
    if (deck ? !((FourFn)0xbce340u)(deck, squad, t, 0) : ((OneFn)0xcbf9e0u)(t) || !((ThreeFn)0xbccda0u)(squad, t, 0)) return false;
    return CanRide(grid + 0x104, squad, t, other, deck);
}
extern "C" bool __cdecl RideInList(DWORD grid, DWORD* place, DWORD search, DWORD squad, DWORD t, DWORD zero) {
    Refresh(); Spot s; for (int i = 0; i < g_gones; ++i) if (g_gone[i] == t) return false;
    if (Find(t, s)) {
        const Menu& m = M[s.menu]; int first = -1; for (int i = 0; i < m.count && first < 0; ++i) if (m.unit[i] && (m.unit[i] == t || PairFits(grid, squad, m.unit[i]))) first = i;
        if (s.option != first) return false;
        const int now = m.listed; if (now >= 0 && now < m.count && m.unit[now] && PairFits(grid, squad, m.unit[now])) *place = t = m.unit[now];
    }
    return ((bool (__cdecl*)(DWORD, DWORD, DWORD, DWORD))PAIR_FN)(search, squad, t, zero);
}
__attribute__((naked)) static void RidePair() { __asm__("movl %esp, %eax\n pushl 16(%eax)\n pushl 12(%eax)\n pushl 8(%eax)\n pushl 4(%eax)\n pushl %edi\n pushl %ebx\n call _RideInList\n addl $24, %esp\n ret"); }
static bool HideVariants() {
    BYTE cur[5];
    for (DWORD at : FILTER_CALLS) if (!Rd(at, cur, 5) || cur[0] != 0xe8 || at + 5 + *(DWORD*)(cur + 1) != FILTER_FN) { Log("variant hiding off: unexpected game version\r\n"); return false; }
    // the first call only picks the rows; every unit of a row is asked again later
    if (!SwapCall(FILTER_CALLS[1], FILTER_FN, (void*)&PlaceEsi) || !SwapCall(FILTER_CALLS[2], FILTER_FN, (void*)&PlaceEdi) || !SwapCall(FILTER_CALLS[3], FILTER_FN, (void*)&PlaceRide)) return false;
    for (DWORD at : RIDE_CALLS) if (!SwapCall(at, RIDE_FN, (void*)&CanRide)) Log("transports: place %x not known\r\n", at);
    Log("variant hiding on%s\r\n", SwapCall(PAIR_CALL, PAIR_FN, (void*)&RidePair) ? "" : ", not for transports: unexpected game version"); return true;
}

// ---- the deck screen ----
// g_screen is the screen's list handler part, 0x84 bytes into the screen object.
typedef DWORD (__fastcall *SelectFn)(void* self, void* edx, DWORD unit, DWORD extra, DWORD rank, DWORD zero);
static const DWORD SCREEN_VT = 0x1a0c44cu, SCREEN_SLOT = SCREEN_VT + 8, SCREEN_FN = 0x12c3d10u, PART = 0x84;
static volatile DWORD g_screen, g_thread, g_drawn; static volatile bool g_rebuild;
// The armory is a class of its own with the same parts at other places: its list handler lies 0x78 bytes in, the unit 0x9c behind that, the grid at 0xdc. g_viewer: the screen that was drawn last is the armory.
static const DWORD VIEW_LIST = 0x1a0c3f8u, VIEW_SELECT = 0x12bdde0u, VIEW_SLOT = 0x1a0c3b0u, VIEW_FN = 0x12c3b40u, VIEW_PART = 0x78; static volatile bool g_viewer;
static bool ScreenAlive() { DWORD v; return g_screen && Rd(g_screen, &v, 4) && v == (g_viewer ? VIEW_LIST : SELECT_SLOT); }
static DWORD Selected(int w = 0) { DWORD v = 0; Rd(g_screen + (g_viewer ? 0x9c : 0x98) + 4 * w, &v, 4); return v; } // the unit, or with 1 its transport
static DWORD __fastcall SelectHook(void* self, void* edx, DWORD unit, DWORD extra, DWORD rank, DWORD zero) {
    g_screen = (DWORD)self; g_viewer = false; g_thread = GetCurrentThreadId(); return ((SelectFn)SELECT_FN)(self, edx, unit, extra, rank, zero);
}
static DWORD __fastcall ViewSelect(void* self, void* edx, DWORD unit, DWORD extra, DWORD rank, DWORD zero) {
    g_screen = (DWORD)self; g_viewer = true; g_thread = GetCurrentThreadId(); return ((SelectFn)VIEW_SELECT)(self, edx, unit, extra, rank, zero);
}
static bool ViewInstall() { // the armory's own handler; without it the menus stay a thing of the deck screen
    DWORD cur[2] = {}, old; if (!Rd(VIEW_LIST, cur, 8) || cur[0] != VIEW_SELECT || cur[1] != VIEW_SELECT || !VirtualProtect((void*)VIEW_LIST, 8, PAGE_READWRITE, &old)) { Log("armory: unexpected game version, no menus there\r\n"); return false; }
    ((volatile DWORD*)VIEW_LIST)[0] = (DWORD)&ViewSelect; ((volatile DWORD*)VIEW_LIST)[1] = (DWORD)&ViewSelect; VirtualProtect((void*)VIEW_LIST, 8, old, &old); return true;
}
static bool Install() {
    DWORD cur[2] = {}, old; if (!Rd(SELECT_SLOT, cur, 8) || cur[0] != SELECT_FN || cur[1] != SELECT_FN) { Log("unexpected game version, nothing changed\r\n"); return false; }
    if (!VirtualProtect((void*)SELECT_SLOT, 8, PAGE_READWRITE, &old)) return false;
    ((volatile DWORD*)SELECT_SLOT)[0] = (DWORD)&SelectHook; ((volatile DWORD*)SELECT_SLOT)[1] = (DWORD)&SelectHook;
    VirtualProtect((void*)SELECT_SLOT, 8, old, &old); Log("list handler connected\r\n"); return true;
}
// The open deck: a list of cards {unit, transport, transport, veterancy} and a counter that the screen watches.
struct Card { DWORD unit, transport[2], rank; };
struct Deck { DWORD manager; Card* card; int count; };
static bool OpenDeck(Deck& d) {
    typedef DWORD (__fastcall *GetFn)(DWORD); DWORD data, n, first; if (g_viewer) return false; // no deck in the armory
    d.manager = ((GetFn)0x70ac20u)(*(DWORD*)(g_screen + 0x10)); if (!d.manager || !Rd(d.manager + 4, &data, 4) || !data) return false;
    if (!Rd(data + 0x28, &first, 4) || !Rd(data + 0x2c, &n, 4) || n > 200 || (n && !first)) return false;
    d.card = (Card*)first; d.count = (int)n; return true;
}
// Not every loadout comes with every veterancy (MaxDeployableAmount: five numbers, 0 = not offered). The card keeps its veterancy if it can, else the nearest one, the lower one first.
static DWORD Rank(DWORD unit, DWORD rank) {
    DWORD list = 0, n = 0; int v[5]; if (!Rd(unit + 0xf0, &list, 4) || !Rd(unit + 0xf4, &n, 4) || n != 5 || !list || !Rd(list, v, 20) || rank > 4 || v[rank] > 0) return rank;
    for (int by = 1; by < 5; ++by) { if ((int)rank - by >= 0 && v[rank - by] > 0) return rank - by; if (rank + by < 5 && v[rank + by] > 0) return rank + by; } return rank;
}
// Puts the picked loadout into the deck when the card limit is used up. With a free card nothing in the deck changes:
// the player can then add the new loadout as a second card.
static void SwapCard(int menu, int from, int to) {
    Deck d; if (!OpenDeck(d) || *(BYTE*)(d.manager + 0x14)) return; // 0x14: deck cannot be edited
    int used = 0, hit = -1; bool exact = false; const Menu& e = M[menu];
    for (int i = 0; i < d.count; ++i) if (OnePart(d.card[i].unit, e.unit[to])) { ++used; if (!exact) { hit = i; exact = from >= 0 && d.card[i].unit == e.unit[from]; } }
    int own = 0; for (int i = 0; i < d.count; ++i) own += Holds((const DWORD*)&d.card[i], e.unit[to]); const int most = Most(menu);
    if (hit < 0 || own >= Packs(e.unit[to]) || used < most) { Log("deck: %d card(s), not changed\r\n", used); return; }
    d.card[hit].unit = e.unit[to]; const DWORD rank = Rank(e.unit[to], d.card[hit].rank); const bool other = rank != d.card[hit].rank; d.card[hit].rank = rank; ++*(DWORD*)(d.manager + 0x10); Log("deck: card %d changed%s\r\n", hit, other ? ", with another veterancy" : "");
}
// The same for the transport of the selected unit.
static void SwapRide(int menu, int from, int to) {
    Deck d; if (!OpenDeck(d) || *(BYTE*)(d.manager + 0x14)) return;
    const Menu& e = M[menu]; const DWORD unit = Selected(); const int mine = MenuOf(unit); int units = 0, rides = 0, hit = -1; if (from < 0 || !unit) return;
    for (int i = 0; i < d.count; ++i) {
        const Card& c = d.card[i]; if (c.unit == unit || (mine >= 0 && OnePart(c.unit, unit))) ++units;
        if (MenuOf(c.transport[0]) == menu) { ++rides; if (c.unit == unit && c.transport[0] == e.unit[from]) hit = i; }
    }
    int own = 0; for (int i = 0; i < d.count; ++i) own += Holds((const DWORD*)&d.card[i], e.unit[to]);
    int same = 0; for (int i = 0; i < d.count; ++i) same += d.card[i].unit == unit;
    if (hit < 0 || own >= Packs(e.unit[to]) || (same < Packs(unit) && units < (mine >= 0 ? Most(mine) : Packs(unit)))) { Log("deck: %d and %d card(s), not changed\r\n", units, rides); return; }
    d.card[hit].transport[0] = e.unit[to]; ++*(DWORD*)(d.manager + 0x10); Log("deck: transport of card %d changed\r\n", hit);
}
#include "signs.h"
#include "columns.h"
#include "keys.h"
#include "drag.h"
static DWORD g_picked_at; static UINT g_msg; static bool Chosen(Spot& s, int w);
static LRESULT CALLBACK OnMessage(int code, WPARAM w, LPARAM l) {
    MSG* m = (MSG*)l; if (code == HC_ACTION && w == PM_REMOVE) { WeatherPump(); if (*(DWORD*)0x201d31cu) DestructRuins(2); }
    if (code == HC_ACTION && w == PM_REMOVE && (SoundKey(*m) || RulerKey(*m) || KeyPressed(*m))) m->message = WM_NULL;
    if (code == HC_ACTION && w == PM_REMOVE && g_drop_msg && m->message == g_drop_msg && m->hwnd == nullptr) DropCard();
    if (code == HC_ACTION && w == PM_REMOVE && (m->message == WM_MOUSEWHEEL || m->message == WM_LBUTTONDOWN)) { POINT p; if (GetCursorPos(&p) && ScreenToClient(m->hwnd, &p) && (m->message == WM_LBUTTONDOWN ? TurnClick(p) : Turn(p, (short)HIWORD(m->wParam) < 0 ? 1 : -1))) m->message = WM_NULL; }
    if (code == HC_ACTION && w == PM_REMOVE && m->message == g_msg && m->hwnd == nullptr) {
        int menu = (int)m->lParam, k = (int)m->wParam, w = -1; Spot now; DWORD vt;
        if (ScreenAlive() && g_thread == GetCurrentThreadId()) for (int i = 1; i >= 0; --i) { Spot t; if (Chosen(t, i) && t.menu == menu) { now = t; w = i; } }
        if (w < 0 || k < 0 || k >= M[menu].count || !M[menu].unit[k]) Log("pick ignored: the deck screen shows something else\r\n");
        else if (!Rd(M[menu].unit[k], &vt, 4) || vt != UNIT_VT) Log("pick ignored: unit missing\r\n");
        else if (k != now.option && (!w || Carries(Selected(), M[menu].unit[k]))) {
            Log("menu %d: option %d -> %d%s\r\n", menu, now.option, k, w ? ", transport" : ""); if (w) SwapRide(menu, now.option, k); else SwapCard(menu, now.option, k);
            M[menu].listed = k; g_rebuild = true; g_picked_at = GetTickCount();
            const DWORD unit = w ? Selected() : M[menu].unit[k]; DWORD ride = w ? M[menu].unit[k] : Selected(1); if (ride && !Carries(unit, ride)) ride = 0;
            ((SelectFn)(g_viewer ? VIEW_SELECT : SELECT_FN))((void*)g_screen, nullptr, unit, ride, 0, 0); // the third value is the second transport, which no unit with a menu has
        }
    }
    return CallNextHookEx(g_hook, code, w, l);
}
// The game's list builder selects the first unit of the new list. After our rebuilds the selection stays where it was.
static const DWORD BUILD_AT = 0x12c3d7eu, BUILD_FN = 0x12bf630u; static bool g_can_rebuild;
typedef DWORD (__fastcall *BuildFn)(DWORD self, void* edx, DWORD a, DWORD b, DWORD category, DWORD update);
static bool g_ours;
// A rebuild throws the whole tile grid away, and the new one starts at the top. This puts the old scroll position back.
static float g_scroll[2]; static int g_scroll_frames; static bool g_scroll_ok; static DWORD g_category; // while a new list still grows (g_scroll_frames), its own place is not the player's and is not kept
static DWORD ScrollView(DWORD screen) { // scroll container of the grid, 0 when it is not there
    DWORD grid = 0, view = 0, bar = 0, vt = 0; if (!Rd(screen + (g_viewer ? 0xdc : 0xd4), &grid, 4) || !grid || !Rd(grid + 0xdc, &view, 4) || !view || !Rd(view, &vt, 4) || vt != 0x19fb330u) return 0;
    return Rd(view + 0x6c, &bar, 4) && bar ? view : 0;
}
// A new grid also presses its first tile by itself when it is drawn for the first time (0x12d16d6). The flag says "already done".
static void NoFirstPress(DWORD screen) {
    DWORD grid = 0, rows = 0; BYTE done; if (Rd(screen + (g_viewer ? 0xdc : 0xd4), &grid, 4) && grid && Rd(grid + 0x120, &rows, 4) && rows && Rd(rows + 0x4c, &done, 1) && !done) *(BYTE*)(rows + 0x4c) = 1;
}
static void PressSelected(DWORD screen) { // the game's own "show this unit in the list and press its tile"
    typedef void (__fastcall *PressFn)(DWORD grid, void* edx, DWORD unit, DWORD transport, DWORD transport2);
    const DWORD* sel = (DWORD*)(screen + (g_viewer ? 0x114 : 0x11c)); if (ScrollView(screen) && sel[0]) ((PressFn)0x12d0200u)(*(DWORD*)(screen + (g_viewer ? 0xdc : 0xd4)), nullptr, sel[0], sel[1], sel[2]);
}
static void SetScroll(DWORD screen) {
    typedef void (__fastcall *ScrollFn)(DWORD view, void* edx, const float* to);
    DWORD view = ScrollView(screen); if (!view) return;
    ((ScrollFn)0x10d0c50u)(view, nullptr, g_scroll);
}
static DWORD __fastcall BuildHook(DWORD self, void* edx, DWORD a, DWORD b, DWORD category, DWORD update) {
    if (!g_ours && g_picked_at && GetTickCount() - g_picked_at < 700 && category == g_category) g_ours = true; /* the game builds the list again by itself when the deck changed */ g_category = category;
    DWORD view = g_ours ? ScrollView(self) : 0; if (view && !g_scroll_frames) { memcpy(g_scroll, (void*)(*(DWORD*)(view + 0x6c) + 0x2a0), 8); g_scroll_ok = true; }
    DWORD keep[3]; memcpy(keep, (void*)(self + 0x11c), 12); DWORD r = ((BuildFn)BUILD_FN)(self, edx, a, b, category, update);
    if (g_ours && keep[0]) { memcpy((void*)(self + 0x11c), keep, 12); *(BYTE*)(self + 0x135) = 1; NoFirstPress(self); g_scroll_frames = 3; }
    if (view) SetScroll(self);
    g_ours = false; return r;
}
// The same for the list of the armory; it is built at two places of the armory's own draw function.
static const DWORD VIEW_BUILD = 0x12be740u, VIEW_BUILDS[2] = {0x12c3c03u, 0x12c3c8du}; static bool g_view_rebuild;
static void __fastcall ViewBuild(DWORD self) {
    const bool ours = g_ours; g_ours = false; DWORD view = ours ? ScrollView(self) : 0; if (view && !g_scroll_frames) { memcpy(g_scroll, (void*)(*(DWORD*)(view + 0x6c) + 0x2a0), 8); g_scroll_ok = true; }
    DWORD keep[3]; memcpy(keep, (void*)(self + 0x114), 12); ((void (__fastcall*)(DWORD))VIEW_BUILD)(self); if (!ours) return;
    if (keep[0]) { memcpy((void*)(self + 0x114), keep, 12); *(BYTE*)(self + 0x139) = 1; NoFirstPress(self); g_scroll_frames = 3; } if (view) SetScroll(self);
}
typedef DWORD (__fastcall *DrawFn)(void* self, void* edx, DWORD context);
static int PanelAt(DWORD p, int& w); static DWORD g_box[PANELS][4], g_kind; // each panel exists once for each of the game's screens
static void Known(int m, DWORD o) { g_kind = *(DWORD*)o; for (DWORD& b : g_box[m]) if (b == o) return; for (DWORD& b : g_box[m]) if (!b) { b = o; return; } g_box[m][GetTickCount() & 3] = o; }
static void Wake() { // the panels of the chosen unit and of its transport come back; ScreenHook runs with every picture of the deck screen
    for (int w = 0; w < 2; ++w) { Spot s; if (!Chosen(s, w)) continue; const int m = PanelOf(s.menu); if (m < 0 || m >= PANELS) continue;
        for (DWORD& at : g_box[m]) if (const DWORD o = at) { BYTE b[0x90]; int k = 0; if (!Rd(o, b, sizeof b) || *(DWORD*)b != g_kind || (PanelAt(o + 0x84, k) != m && PanelAt(o + 0x1c, k) != m)) at = 0; else if (!(b[0x26] & 1)) *(BYTE*)(o + 0x26) |= 1; } }
}
static DWORD __fastcall ScreenHook(void* self, void* edx, DWORD context) {
    static DWORD seen[MENUS][3]; DWORD screen = (DWORD)self + PART; bool first = screen != g_screen || !g_drawn || GetTickCount() - g_drawn > 1000;
    g_screen = screen; g_viewer = false; g_thread = GetCurrentThreadId(); g_drawn = GetTickCount(); { Deck of; const bool deck_ = OpenDeck(of); const int joint = deck_ ? DeckCoalition(*(DWORD*)(of.manager + 4)) : 0, allied = deck_ ? DeckAlliance(*(DWORD*)(of.manager + 4)) : 0; if (joint != g_joint || allied != g_allied) { g_joint = joint; g_allied = allied; g_rebuild = true; first = true; Log("loadouts: menus of coalition %d\r\n", joint); } } Refresh(); Frame("armory"); Wake(); const Spent spent(2);
    Deck d; static DWORD deck; bool open = OpenDeck(d); if (open && d.manager != deck) { deck = d.manager; first = true; }
    if (open) {
        static struct { DWORD now[3]; int last; } C[MENUS]; for (auto& c : C) c = {{0, 0, d.manager}, -1}; // how many cards of each menu, and which ones
        for (int i = 0; i < 2 * d.count; ++i) { Spot s; const Card& of = d.card[i / 2]; if (Find(i & 1 ? of.transport[0] : of.unit, s)) { auto& c = C[s.menu]; ++c.now[0]; c.now[1] = c.now[1] * 65 + s.option + 1; if (s.option < M[s.menu].count) c.last = s.option; } }
        for (int m = 0; m < MENUS; ++m) if (M[m].ok) {
            if (first && C[m].last >= 0 && M[m].listed != C[m].last) { M[m].listed = C[m].last; g_rebuild = true; } // list what the deck holds
            if (!first && memcmp(C[m].now, seen[m], sizeof seen[m])) g_rebuild = true; // a card was added or removed: the plain refresh would not bring a missing tile back
            memcpy(seen[m], C[m].now, sizeof seen[m]);
        }
    }
    if (g_rebuild && g_can_rebuild) { g_rebuild = false; g_ours = true; *(BYTE*)((DWORD)self + 0x136) = 1; }
    DWORD r = ((DrawFn)SCREEN_FN)(self, edx, context); g_ours = false;
    if (g_scroll_frames > 0) { if (g_scroll_ok) SetScroll((DWORD)self); if (!--g_scroll_frames) { PressSelected((DWORD)self); if (g_scroll_ok) SetScroll((DWORD)self); g_scroll_ok = false; } } // pressing moves the list to the tile, so its place is set once more; the grid gets its final height while it is drawn
    return r;
}

// The armory. Its row of alliances at the top is not shown: the armory goes nation by nation, and each unit of an alliance is a unit of one of its nations. The game keeps the row and what is chosen in it, so its filter works as before.
static DWORD __fastcall ViewHook(void* self, void* edx, DWORD context) {
    const DWORD at = (DWORD)self; g_screen = at + VIEW_PART; g_viewer = true; g_thread = GetCurrentThreadId(); g_drawn = GetTickCount(); if (g_joint || g_allied) { g_joint = g_allied = 0; g_rebuild = true; } Refresh(); Frame("armory"); Wake(); const Spent spent(2);
    { DWORD row = 0; if (Rd(at + 0xc4, &row, 4) && row) { BYTE* f = (BYTE*)(row + 0x26); if (*f & 1) *f &= 0xfe; } }
    if (g_rebuild && g_view_rebuild) { g_rebuild = false; g_ours = true; *(BYTE*)(at + 0x13a) = 1; }
    const DWORD r = ((DrawFn)VIEW_FN)(self, edx, context); g_ours = false;
    if (g_scroll_frames > 0) { if (g_scroll_ok) SetScroll(at); if (!--g_scroll_frames) { PressSelected(at); if (g_scroll_ok) SetScroll(at); g_scroll_ok = false; } } return r;
}

// ---- the menu picture ----
// It is drawn by the game's container class. This hook runs on the game's own thread each time a container
// of that class is drawn; it only acts on ours, which it recognises by the unique position.
static const DWORD BOX_VT = 0x19e9234u, DRAW_SLOT = BOX_VT + 8, DRAW_FN = 0x10c4b90u;
// Two menus can be on the screen: the one of the selected unit and, below it, the one of its transport.
struct View {
    volatile LONG open, pressed, last; volatile DWORD closed; // open list: 1, 2, 3; pressed place + 1; list that just closed, and when
    volatile float left, top, unit; // where the game really put the menu, in window pixels: corner of the box and size of one panel unit
    int over, hit; DWORD hit_at; int shown; volatile DWORD drawn; // place under the mouse, pressed place, time of the press
};
static View g_view[2] = {{0, 0, 0, 0, 0, 0, 0, -1, -1, 0, -1, 0}, {0, 0, 0, 0, 0, 0, 0, -1, -1, 0, -1, 0}};
static int PanelAt(DWORD p, int& w) { // number of the panel; w: 1 for the lower ones, which belong to the transport
    const float* f = (const float*)p; const int m = (int)((f[0] - 356) * 16); if (m < 0 || m >= 32) return -1; if (f[1] == 456.5f) { const int part = (int)((f[0] - 356) * 128) & 7; w = 0; return f[0] == 356 + m / 16.0f + part / 128.0f ? 384 + part * 32 + m : -1; } { const int part = (int)((f[0] - 356) * 128) & 7; if (f[0] == 356 + m / 16.0f + part / 128.0f) { if (part & 1) { w = 0; return f[1] == 455.5f ? 160 + part / 2 * 32 + m : -1; } if (part && f[1] == 513.5f) { w = 1; return 288 + (part / 2 - 1) * 32 + m; } } }
    if (f[0] == 356 + m / 16.0f + 1 / 32.0f) { w = 0; return f[1] == 455.5f ? m + 64 : -1; } if (f[0] == 356 + m / 16.0f + 1 / 64.0f) { w = 0; return f[1] == 455.5f ? m + 96 : -1; } if (f[0] == 356 + m / 16.0f + 3 / 64.0f) { w = 0; return f[1] == 455.5f ? m + 128 : -1; } if (f[0] != 356 + m / 16.0f) return -1;
    if (f[1] == 513.5f) { w = 1; return m + 32; }
    w = 0; return f[1] == 455.5f || f[1] == 368.5f ? m : -1;
}
static bool Chosen(Spot& s, int w) { // selected menu and option, false when no variant is selected on a visible deck screen
    if (!ScreenAlive() || !g_drawn || GetTickCount() - g_drawn > 200) return false;
    if (g_viewer && Comparing()) return false; // the menu would cover the second unit's values
    if (!Find(Selected(w), s)) return false;
    if (s.option == MOST) s.option = 0;
    return true;
}
static int Option(const Menu& e, int k, int list) { return list == 1 ? k % e.list[1].count : list == 2 ? k / e.list[1].count % e.list[2].count : k / (e.list[1].count * e.list[2].count); }
static bool Choice(const Menu& e, int k, int list) { // more than one option of this list exists for the choices in the lists above it
    int seen = -1;
    for (int i = 0; i < e.count; ++i) {
        bool same = e.unit[i] != 0; for (int l = 1; l < list; ++l) same = same && Option(e, i, l) == Option(e, k, l);
        if (!same) continue;
        int o = Option(e, i, list); if (seen >= 0 && o != seen) return true;
        seen = o;
    }
    return false;
}
static bool Shown(const Menu& e, int k, int list) { // a list with a choice; also one that the lists above it hold at something else than its first option, so that the player sees what he got. A pick there changes the lists above
    return e.list[list].count > 1 && (Option(e, k, list) > 0 || Choice(e, k, list));
}
static int Pick(const Menu& e, int k, int list, int option) { // the unit with this option that is closest to unit k, earlier lists first
    int best = -1, most = -1;
    for (int i = 0; i < e.count; ++i) if (e.unit[i] && Option(e, i, list) == option && (list == 1 || &e < M + PAIR0 || Option(e, i, 1) == Option(e, k, 1))) { // the lists of a tank on a shared card are its own
        int same = 0; for (int l = 1; l <= 3; ++l) if (l != list && Option(e, i, l) == Option(e, k, l)) same += 8 >> l;
        if (same > most) { most = same; best = i; }
    }
    return best;
}
// Looks of a clickable place, like the game's own buttons: normal, under the mouse, just pressed.
static int Place(const Menu& e, int k, double x, double y, int open) { // clickable place at panel position x, y, or -1
    if (x >= 0 && x < 538 && y >= 24 && y < e.list[1].top - 32) { int row = (int)((y - 24) / 26); return Shown(e, k, row + 1) ? row : -1; }
    if (!open || x < 107 || x >= 538 || y < e.list[open].top) return -1;
    int i = (int)((y - e.list[open].top) / 45), at = 3; if (i >= e.list[open].count || (&e >= M + PAIR0 && Pick(e, k, open, i) < 0)) return -1;
    for (int l = 1; l < open; ++l) at += e.list[l].count;
    return at + i;
}
static bool Mouse(const View& v, double& x, double& y) { // mouse in panel units, only while the game is the active window
    HWND w = GetForegroundWindow(); DWORD pid = 0; POINT p; GetWindowThreadProcessId(w, &pid);
    if (v.unit <= 0 || pid != GetCurrentProcessId() || !GetCursorPos(&p) || !ScreenToClient(w, &p)) return false;
    x = (p.x - v.left) / v.unit; y = (p.y - v.top) / v.unit; return true;
}
static bool ButtonDown() { return (GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0; }
static void Track(View& v, const Menu& e, int k, int open, bool reset) {
    double x, y; v.over = Mouse(v, x, y) ? Place(e, k, x, y, open) : -1;
    LONG hit = InterlockedExchange(&v.pressed, 0); if (reset) { v.hit = -1; hit = 0; }
    if (hit > 0) { v.hit = hit - 1; v.hit_at = GetTickCount(); }
    if (v.hit >= 0 && !ButtonDown() && GetTickCount() - v.hit_at > 120) v.hit = -1;
}
// Order of the pieces in the panel: background; per list its rows: normal, highlighted, pressed; then per list: title, options, marked options, highlighted options.
static bool Visible(const View& v, const Menu& e, int i, int k, int open) {
    if (i == 0) return true;
    int place = 3;
    for (int list = 1; list <= 3; place += e.list[list++].count) {
        const List& l = e.list[list]; const int now = Option(e, k, list), n = l.count; if (n < 2) continue;
        if (i >= l.row && i < l.row + 3 * n) { int look = v.hit == list - 1 ? 2 : v.over == list - 1 || open == list; return (i - l.row) % n == now && (i - l.row) / n == look && Shown(e, k, list); }
        if (i == l.title) return open == list;
        int j = i - l.title - 1; if (j < 0 || j >= 3 * n) continue;
        const int o = j % n, look = o == now || v.hit == place + o ? 1 : v.over == place + o ? 2 : 0; if (open != list || j / n != look) return false; if (&v == &g_view[1]) { const int u = Pick(e, k, list, o); if (u >= 0 && !Carries(Selected(), e.unit[u])) return false; } /* a transport that this unit cannot take is not offered */ return true;
    }
    return false;
}
// The names in a picture that several menus of a coalition share, six for each: chosen name of the first and the second option, then each option light and dark.
static bool Named(const View& v, const Menu& e, int j, int k, int open) {
    const int now = Option(e, k, 1); if (j < 2) return j == now && v.hit != 0 && Shown(e, k, 1);
    const int o = (j - 2) / 2; return open == 1 && (o == now || v.hit == 3 + o) == ((j - 2) % 2 == 1);
}
// A drawn menu: the same look, places and texts as in the prepared pictures. A shared card of an alliance has the tanks as its first list; below it stand the lists of the chosen tank's own menu.
static void MenuPaint(DWORD to, const View& v, const Menu& e, int k, int open, bool ride) {
    if (v.unit <= 0) return; const float u = v.unit, X = v.left, Y = v.top; const int menu = (int)(&e - M); const bool pair = menu >= PAIR0; const DWORD ROW = 0xe407090f, LIST = 0xea030b07, HOVER = 0xe12c4231, WHITE = 0xffffffff, LINE = 0x6e4a6650, LIME = 0x7fff75, GREEN = 0x9fd099, ORANGE = 0xffa845, DARK = 0, BROWN = 0xbe6000;
    auto box = [&](float x0, float y0, float x1, float y1, DWORD c) { Bar(to, X + x0 * u, Y + y0 * u, X + x1 * u, Y + y1 * u, c); }; auto frame = [&](float x0, float y0, float x1, float y1, float w, DWORD c) { box(x0, y0, x1, y0 + w, c); box(x0, y1 - w, x1, y1, c); box(x0, y0 + w, x0 + w, y1 - w, c); box(x1 - w, y0 + w, x1, y1 - w, c); };
    auto say = [&](float x, float y, const char* t, float high, int side, DWORD c, float room = 0) { Type(to, X + x * u, Y + y * u, t, high * u, side, c, room * u); }; auto show = [&](int p, float x, float y, float w, float h, DWORD c) { Picture(to, p, X + x * u, Y + y * u, w * u, h * u, u, c); };
    auto land = [&](int i) { WORD c = 0; Rd(e.unit[i] + 0x88, &c, 2); return Plain(CountryOf(c)); };
    const int own = pair ? g_own[menu - PAIR0][Option(e, k, 1) % 3] : menu; const Words_* w = own >= 0 ? WordsOf(own) : nullptr; int at[4] = {-1, 0, 1, 2}; // which list of the text belongs to which list here
    if (pair) { at[1] = -1; int l = 2; for (int i = 0; w && i < w->lists && l < 4; ++i) if (w->list[i].count > 1) at[l++] = i; while (l < 4) at[l++] = -1; }
    auto line = [&](int list, int o) -> const Line_* { return w && at[list] >= 0 && at[list] < w->lists && o < w->list[at[list]].count ? &w->list[at[list]].line[o] : nullptr; };
    auto price = [&](int list, int o, char* t) { // what the option costs more or less than the unit that is chosen now, with its other lists as they are
        t[0] = 0; if (pair && list == 1) { const int q = o == Option(e, k, 1) ? k : o; if (e.unit[q]) wsprintfA(t, "%d", Price(e.unit[q])); return; } if (!e.unit[k] || o == Option(e, k, list)) return; const int step = list == 1 ? 1 : list == 2 ? e.list[1].count : e.list[1].count * e.list[2].count; int b = k + (o - Option(e, k, list)) * step;
        if (b < 0 || b >= e.count || !e.unit[b]) { b = -1; for (int i = 0; i < e.count && b < 0; ++i) if (e.unit[i] && Option(e, i, list) == o && (!pair || Option(e, i, 1) == Option(e, k, 1))) b = i; } if (b >= 0) { const int d = Price(e.unit[b]) - Price(e.unit[k]); wsprintfA(t, "%s%d", d < 0 ? "" : "+", d); } };
    char name[64], t[64];
    for (int list = 1; list <= 3; ++list) {
        if (!Shown(e, k, list)) continue; const float y = 24.0f + 26 * (list - 1); const bool hit = v.hit == list - 1, hot = !hit && (v.over == list - 1 || open == list); box(0, y, 538, y + 26, hit ? WHITE : hot ? HOVER : ROW); if (hot) frame(0, y, 538, y + 26, 1.5f, WHITE); else if (!hit) box(0, y, 538, y + 1, 0x594a6650);
        const int o = Option(e, k, list); const Line_* l = line(list, o); price(list, o, t);
        if (pair && list == 1) { Called(e.unit[k], name, sizeof name); show(999, 6, y + 3, 46, 20, hit ? DARK : 0xffffff); say(60, y + 13, land(k), 15, 0, hit ? DARK : GREEN, 150); say(482, y + 13, name, 16, 1, hit ? DARK : LIME, 270); }
        else if (l) { lstrcpynA(name, w->list[at[list]].title, sizeof name); for (char* c = name; *c; ++c) if (*c >= 'a' && *c <= 'z') *c -= 32; show(l->picture, 6, y + 3, 46, 20, hit ? DARK : 0xffffff); say(60, y + 13, name, 15, 0, hit ? DARK : GREEN, 170); say(482, y + 13, l->name, 16, 1, hit ? DARK : LIME, 240); }
        say(528, y + 13, t, 16, 1, hit ? BROWN : ORANGE);
    }
    if (!open || !Shown(e, k, open)) return; const float top = (float)e.list[open].top; box(107, top - 28, 538, top, 0xf0122217); frame(107, top - 28, 538, top, 1, LINE); say(322, top - 14, pair && open == 1 ? "Tank" : w && at[open] >= 0 && at[open] < w->lists ? w->list[at[open]].title : "", 18, 2, GREEN);
    int place = 3; for (int l = 1; l < open; ++l) place += e.list[l].count;
    for (int i = 0; i < e.list[open].count; ++i) {
        const int q = Pick(e, k, open, i); if (q < 0 && pair) continue; if (ride && q >= 0 && !Carries(Selected(), e.unit[q])) continue; // a transport that this unit cannot take is not offered
        const float y = top + 45 * i; const bool on = i == Option(e, k, open) || v.hit == place + i, over = !on && v.over == place + i; box(107, y, 538, y + 45, on ? WHITE : over ? HOVER : LIST); if (over) frame(107, y, 538, y + 45, 1.5f, WHITE); else frame(107, y, 538, y + 45, .5f, LINE);
        if (pair && open == 1) { Called(e.unit[q], name, sizeof name); show(999, 113, y + 5, 68, 35, on ? DARK : 0xffffff); say(189, y + 15, name, 18, 0, on ? DARK : LIME, 270); say(189, y + 33, land(q), 14, 0, on ? 0x3c4632 : GREEN, 330); }
        else if (const Line_* l = line(open, i)) { show(l->picture, 113, y + 5, 68, 35, on ? DARK : 0xffffff); say(189, y + 15, l->name, 18, 0, on ? DARK : LIME, 280); say(189, y + 33, l->text, 14, 0, on ? 0x3c4632 : GREEN, 290); }
        price(open, i, t); say(525, y + 22, t, 20, 1, on ? BROWN : ORANGE);
    }
}
static DWORD __fastcall DrawHook(void* self, void* edx, DWORD context) {
    RainDraw(context);
    if (MenuDraw((DWORD)self)) { const DWORD r = ((DrawFn)DRAW_FN)(self, edx, context); MenuInfo((DWORD)self, context); return r; }
    { bool draw; if (FlagPanel((DWORD)self, draw)) return draw ? ((DrawFn)DRAW_FN)(self, edx, context) : 0; }
    { bool draw; if (GroupPanel((DWORD)self, draw)) return draw ? ((DrawFn)DRAW_FN)(self, edx, context) : 0; }
    DWORD o = (DWORD)self; int w = 0, m = PanelAt(o + 0x84, w); if (m < 0) m = PanelAt(o + 0x1c, w);
    if (m >= 0) {
        static bool told[2][PANELS]; View& v = g_view[w]; Spot s; bool any = Chosen(s, w); DWORD kid[PIECES + 1]; int n = 0;
        for (DWORD c = *(DWORD*)(o + 0x58); c && c != o + 0x54 && n <= PIECES; c = *(DWORD*)(c + 4)) kid[n++] = c - 8;
        if (!told[w][m]) { told[w][m] = true; Log("panel %d%s found, %d pieces\r\n", m, w ? " for a transport" : "", n); }
        Known(m, o); // a panel that is not asked for is taken out: the game would arrange its many pictures again after each click
        if (!any) { v.open = 0; v.shown = -1; } if (!any || PanelOf(s.menu) != m) { *(BYTE*)(o + 0x26) &= 0xfe; return 0; }
        if (w && g_view[0].open) { Spot t; if (Chosen(t, 0)) { v.open = 0; return 0; } } // the open list of the unit covers this place
        const Menu& e = M[s.menu]; const bool drawn = Drawn(s.menu), named = !drawn && m >= 112 && m < 128; const int names = named ? e.pieces + 6 * Rank(s.menu) : 0; if (drawn ? n < 1 : named ? n < names + 6 : n != e.pieces) { static int said = -1; if (said != s.menu) { said = s.menu; Log("menu %d: its picture %d has %d pieces, not %d\r\n", s.menu, m, n, e.pieces); } return 0; }
        bool reset = v.shown != s.menu; if (reset) { v.shown = s.menu; v.open = 0; v.last = 0; }
        if (*(BYTE*)(o + 0x26) & 8) { // layout done
            const float* box = (const float*)(o + 0x14); const float* bg = (const float*)(kid[n - 1] + 0x14); float unit = (bg[2] - bg[0]) / 538.0f;
            if ((*(BYTE*)(kid[n - 1] + 0x26) & 8) && unit > 0.2f && unit < 5.0f) { v.left = box[0]; v.top = box[1]; v.unit = unit; }
        }
        v.drawn = GetTickCount();
        int open = v.open; if (!open && v.last && GetTickCount() - v.closed < 160) open = v.last; // a picked list stays for the flash
        Track(v, e, s.option, open, reset);
        for (int i = 0; i < n; ++i) { volatile BYTE* f = (BYTE*)(kid[n - 1 - i] + 0x26); if (i < e.pieces ? Visible(v, e, i, s.option, open) : named && i >= names && i < names + 6 && Named(v, e, i - names, s.option, open)) *f |= 1; else *f &= 0xfe; } // newest piece is first in the list
        if (drawn) { for (int i = 1; i < n; ++i) *(volatile BYTE*)(kid[n - 1 - i] + 0x26) &= 0xfe; const DWORD r = ((DrawFn)DRAW_FN)(self, edx, context); MenuPaint(context, v, e, s.option, open, w == 1); return r; }
    }
    return ((DrawFn)DRAW_FN)(self, edx, context);
}
// A click at window position p. Returns true and the new option for a pick. Opens and closes the lists.
static bool ClickIn(int w, POINT p, Spot& s) {
    View& v = g_view[w]; if (!Chosen(s, w) || v.unit <= 0 || GetTickCount() - v.drawn > 300) return false;
    const Menu& e = M[s.menu]; const double x = (p.x - v.left) / v.unit, y = (p.y - v.top) / v.unit;
    LONG place = Place(e, s.option, x, y, v.open); if (place >= 0) InterlockedExchange(&v.pressed, place + 1);
    if (x >= 0 && x < 538 && y >= 0 && y < e.list[1].top - 32) { // the menu itself, one row per list
        int row = (int)((y - 24) / 26); LONG was = v.open;
        v.open = y < 24 || row > 2 || !Shown(e, s.option, row + 1) ? 0 : was == row + 1 ? 0 : row + 1; return false;
    }
    LONG open = v.open; v.last = 0; v.open = 0;
    if (!open || x < 107 || x >= 538) return false;
    const int top = e.list[open].top;
    if (y < top) { if (y >= top - 28) v.open = open; return false; }
    int i = (int)((y - top) / 45); if (i >= e.list[open].count) return false;
    i = Pick(e, s.option, open, i); if (i < 0) return false;
    s.option = i; v.closed = GetTickCount(); v.last = open; return true;
}
static bool Click(POINT p, Spot& s) { const bool covered = g_view[0].open != 0; Spot t; if (ClickIn(0, p, s)) return true; if (covered || !ClickIn(1, p, t)) return false; s = t; return true; }
static DWORD WINAPI Watch(LPVOID) {
    bool was = false, installed = false; g_msg = RegisterWindowMessageW(L"WgrdLoadoutPick");
    for (;; Sleep(10)) {
        bool down = ButtonDown();
        if (down && !was) {
            HWND w = GetForegroundWindow(); DWORD pid = 0, tid = GetWindowThreadProcessId(w, &pid); POINT p; RECT r; Spot s;
            if (pid == GetCurrentProcessId() && GetCursorPos(&p) && ScreenToClient(w, &p) && GetClientRect(w, &r)) {
                if (!installed) { installed = true; g_hook = SetWindowsHookExW(WH_GETMESSAGE, OnMessage, nullptr, tid); }
                GroupClick(p); if (Click(p, s)) PostThreadMessageW(tid, g_msg, s.option, s.menu);
            }
        }
        was = down;
    }
}
// ---- the mark on cards of units that have a menu ----
// A small gear in the lower right corner of the card's picture. The game draws the card first; the gear is a few of its own
// filled rectangles on top, with the card's own painter, so it scrolls, is cut off and fades together with the card.
static const DWORD CARD_SLOT = 0x1a0d6a8u, CARD_DRAW = 0x1175a70u; 
struct Gear { DWORD painter, to; int x, y; BYTE alpha; };
static void Fill(const Gear& g, int x0, int y0, int x1, int y1, DWORD rgb, int alpha) { // pixels from the middle
    const float at[4] = {(float)(g.x + x0), (float)(g.y + y0), (float)(g.x + x1), (float)(g.y + y1)}; const BYTE color[4] = {(BYTE)rgb, (BYTE)(rgb >> 8), (BYTE)(rgb >> 16), (BYTE)(alpha * g.alpha / 255)}; // blue first
    ((void (__fastcall*)(DWORD, void*, DWORD, const float*, const BYTE*, int))0x10df610u)(g.painter, nullptr, g.to, at, color, -1);
}
static DWORD __fastcall CardHook(void* self, void* edx, DWORD to) {
    DWORD o = (DWORD)self, r = ((DWORD (__fastcall*)(void*, void*, DWORD))CARD_DRAW)(self, edx, to); Spot s; const Spent spent(3);
    const bool menu = Find(*(DWORD*)(o + 0xf0), s) || Find(*(DWORD*)(o + 0xf4), s), drop = CanDrop(*(DWORD*)(o + 0xf0)); if ((!menu && !drop) || !(*(BYTE*)(o + 0x26) & 8)) return r;
    const float *box = (const float*)(o + 0x14), *pic = (const float*)(o + 0x674); // the whole card, and its picture
    if (!(pic[2] - pic[0] > 40 && pic[2] - pic[0] < 1000 && pic[3] - pic[1] > 20) || pic[2] > box[2] + 4 || pic[3] > box[3] + 4) return r;
    DWORD style = *(DWORD*)(o + 0xc8), v = 0, fade = *(DWORD*)(o + 0x6c); if (!style || !Rd(style + 4, &v, 4) || !v || !Rd(v + 0xc, &v, 4) || !v || !Rd(v + 0x10, &v, 4) || !v || !fade) return r;
    float alpha = ((float (__fastcall*)(DWORD, void*))**(DWORD**)fade)(fade, nullptr); if (!(alpha > 0.02f)) return r; if (alpha > 1) alpha = 1;
    int u = (int)((pic[2] - pic[0]) / 88 + 0.5f); if (u < 1) u = 1; // one step of the drawing, two pixels on a card of 178
    const int h = 6 * u; Gear g = {v, to, (int)pic[2] - h - u, (int)pic[3] - h - u, (BYTE)(alpha * 255)}; const DWORD DARK = 0x101408, GREEN = 0x7fff75;
    if (drop) { // a small parachute: this one may jump out of a cargo plane. Left of the gear, or in its place
        const DWORD WHITE = 0xeef0e4; Gear c = g; if (menu) c.x -= 2 * h + u; Fill(c, -h, -h, h, h, DARK, 215); Fill(c, -2 * u, -5 * u, 2 * u, -4 * u, WHITE, 255); Fill(c, -4 * u, -4 * u, 4 * u, -3 * u, WHITE, 255); Fill(c, -5 * u, -3 * u, 5 * u, -u, WHITE, 255);
        for (int k = -1; k < 2; k += 2) for (int i = 0; i < 4; ++i) Fill(c, k * (5 - i) * u - (k > 0 ? u : 0), (i - 1) * u, k * (5 - i) * u + (k > 0 ? 0 : u), i * u, WHITE, 170); // its lines
        Fill(c, -u, 2 * u, u, 5 * u, WHITE, 255); static bool told; if (!told) { told = true; Log("mark: first parachute\r\n"); } if (!menu) return r;
    }
    Fill(g, -h, -h, h, h, DARK, 215);
    Fill(g, -u, -5 * u, u, 5 * u, GREEN, 255); Fill(g, -5 * u, -u, 5 * u, u, GREEN, 255); // four teeth, then four between them
    for (int k = 0; k < 4; ++k) { const int x = k & 1 ? 1 : -1, y = k & 2 ? 1 : -1; Fill(g, x > 0 ? 2 * u : -4 * u, y > 0 ? 2 * u : -4 * u, x > 0 ? 4 * u : -2 * u, y > 0 ? 4 * u : -2 * u, GREEN, 255); }
    Fill(g, -2 * u, -3 * u, 2 * u, 3 * u, GREEN, 255); Fill(g, -3 * u, -2 * u, 3 * u, 2 * u, GREEN, 255); Fill(g, -u, -u, u, u, DARK, 255);
    static bool said; if (!said) { said = true; Log("mark: first one on menu %d, picture %d,%d to %d,%d\r\n", s.menu, (int)pic[0], (int)pic[1], (int)pic[2], (int)pic[3]); }
    return r;
}
bool LoadoutsStart() {
    if (!Install()) return false;
    Columns(); ShareLimit(); ShareCounter(); HideVariants(); Swap(DRAW_SLOT, DRAW_FN, (void*)&DrawHook, "menu control"); Swap(SCREEN_SLOT, SCREEN_FN, (void*)&ScreenHook, "screen check"); Swap(CARD_SLOT, CARD_DRAW, (void*)&CardHook, "marks on cards"); Swap(LINE_SLOT, LINE_FN, (void*)&LineDraw, "cards of the deck change places"); Swap(BINDER_SLOT, BINDER_FN, (void*)&Binder, "keys of the player");
    Rows_();
    g_can_rebuild = SwapCall(BUILD_AT, BUILD_FN, (void*)&BuildHook); Log("list rebuild %s\r\n", g_can_rebuild ? "on" : "off: unexpected game version");
    if (ViewInstall() && Swap(VIEW_SLOT, VIEW_FN, (void*)&ViewHook, "menus in the armory")) { g_view_rebuild = SwapCall(VIEW_BUILDS[0], VIEW_BUILD, (void*)&ViewBuild); if (g_view_rebuild) g_view_rebuild = SwapCall(VIEW_BUILDS[1], VIEW_BUILD, (void*)&ViewBuild); if (!g_view_rebuild) Log("armory: the list is not made again\r\n"); }
    HANDLE t = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr); if (!t) return false; CloseHandle(t); return true;
}

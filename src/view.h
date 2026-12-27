// Part of command.cpp: which view of the battle does the player use? The mouse over the map tells it. From the view comes the list of selected units (Selected in routes.h).
static volatile DWORD g_view, g_view_world;
typedef void (__fastcall *PickFn)(DWORD policy, void* edx, DWORD ev); static const DWORD PICK[2][2] = {{0x1a02d6cu, 0x1207ad0u}, {0x1a02d98u, 0x12079b0u}}; // what the mouse does over the map while no order waits for a place: selecting units
static void Look_(DWORD policy) { // the same way to the view as in 0x1207b36
    DWORD a, b, c, f; if (!Rd(policy + 0x18, &a, 4) || !Rd(a + 0xc, &b, 4) || !Rd(b, &c, 4) || !Rd(c + 4, &f, 4) || f < 0x401000u || f > 0x1900000u) return; const DWORD v = ((DWORD (__fastcall*)(DWORD, void*))f)(b, nullptr); if (v) { g_view = v; g_view_world = *(DWORD*)WORLD; }
}
static void Before(); static void __fastcall Pick0(DWORD policy, void* edx, DWORD ev) { Look_(policy); Before(); ((PickFn)PICK[0][1])(policy, edx, ev); }
static void __fastcall Pick1(DWORD policy, void* edx, DWORD ev) { Look_(policy); Before(); ((PickFn)PICK[1][1])(policy, edx, ev); }
static void See(DWORD policy) { g_view = *(DWORD*)(policy + 0x10); g_view_world = *(DWORD*)WORLD; Before(); } // the mouse moves over the map
static void Viewing() { Swap(PICK[0][0], PICK[0][1], (void*)&Pick0, "selecting"); Swap(PICK[1][0], PICK[1][1], (void*)&Pick1, "selecting, box"); }
// Tab with several units selected: one after the other gets the orders alone, Shift + Tab goes back, after the last one all of them again. The game has this already for a click on one kind of unit in
// the panel (0x11dc9f0): a selection inside the selection (s + 0x30), used by every order and marked in the panel. The game drops it after an order and at other times, so Hold_ puts it back before
// every picture and before every mouse event over the map: the picked unit stays picked until Tab is pressed again, another card is clicked or something else is selected.
static DWORD g_ring_[256]; static int g_ring_n, g_ring_at = -1; static DWORD g_tab_all;
static DWORD SelectionOf(DWORD view) { return view ? ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(view, nullptr) : 0; }
static DWORD Sum(const Ids& l) { DWORD sum = l.count; for (DWORD i = 0; i < l.count; ++i) sum += l.at[i] * 2654435761u; return sum; } // the same units, in any order
static void Assign(DWORD list, const DWORD* from, int n) { *(DWORD*)(list + 0xc) = 0; DWORD spare = 0; ((void (__fastcall*)(DWORD, void*, const DWORD*, const DWORD*, DWORD))0x1317ed0u)(list, nullptr, from, from + n, (DWORD)&spare); } // as the game copies such a list (0x1319580)
static void Give_(DWORD s, const DWORD* ids, int n) { // the selection inside the selection: in the game's list and in the copy that orders and panels read
    ((void (__fastcall*)(DWORD, void*))0x1318cf0u)(s, nullptr); for (int i = 0; i < n; ++i) ((void (__fastcall*)(DWORD, void*, DWORD))0x13193d0u)(s, nullptr, ids[i]); Assign(s + 0x30, ids, n);
}
static bool Hold_(DWORD s) { // interface thread. True: one unit is picked
    if (g_ring_at < 0 || g_ring_at >= g_ring_n || !s || g_view_world != *(DWORD*)WORLD) return false; const Ids &all = *(const Ids*)(s + 0x10), &part = *(const Ids*)(s + 0x30);
    if (!all.at || all.count < 2 || all.count > 256 || Sum(all) != g_tab_all) { g_ring_at = -1; g_ring_n = 0; g_tab_all = 0; if (part.count == 1) Give_(s, nullptr, 0); return false; } // another selection, or one of them is gone
    if (part.count > 1) { g_ring_at = -1; return false; } // a click on a kind of units in the panel
    if (part.count == 1 && part.at && part.at[0] != g_ring_[g_ring_at]) { for (int i = 0; i < g_ring_n; ++i) if (g_ring_[i] == part.at[0]) { g_ring_at = i; return true; } g_ring_at = -1; return false; } // a click on one card: go on from there
    if (part.count != 1) { static int said; if (++said <= 10) Log("tab: the game dropped the pick, put back\r\n"); Give_(s, g_ring_ + g_ring_at, 1); } return part.count == 1;
}
static void Before() { if (g_view && g_ring_at >= 0) Hold_(SelectionOf(g_view)); }
static bool TabKey_(bool back) { // interface thread; false: nothing to go through, the key is the game's
    if (!g_view || g_view_world != *(DWORD*)WORLD || !*(DWORD*)WORLD) return false; const DWORD s = SelectionOf(g_view); if (!s) return false;
    const Ids &all = *(const Ids*)(s + 0x10), &part = *(const Ids*)(s + 0x30); if (!all.at || all.count < 2 || all.count > 256) return false; const DWORD sum = Sum(all);
    const bool group = part.at && part.count > 1 && part.count < all.count; bool fresh = sum != g_tab_all || !g_ring_n; if (group) { fresh = fresh || (int)part.count != g_ring_n; for (DWORD i = 0; !fresh && i < part.count; ++i) { bool in = false; for (int k = 0; k < g_ring_n; ++k) in |= g_ring_[k] == part.at[i]; fresh = !in; } }
    if (fresh) { const Ids& from = group ? part : all; g_ring_n = 0; for (DWORD i = 0; i < from.count; ++i) g_ring_[g_ring_n++] = from.at[i]; g_ring_at = -1; g_tab_all = sum; }
    if (g_ring_n < 2) return false; g_ring_at += back ? -1 : 1; if (g_ring_at >= g_ring_n) g_ring_at = -1; if (g_ring_at < -1) g_ring_at = g_ring_n - 1;
    if (g_ring_at >= 0) Give_(s, g_ring_ + g_ring_at, 1); else Give_(s, g_ring_, g_ring_n < (int)all.count ? g_ring_n : 0); // back to the whole group
    static int said; if (++said <= 30) Log("tab: %d of %d, %d selected, %d picked, the game has %d\r\n", g_ring_at + 1, g_ring_n, (int)all.count, (int)part.count, *(int*)(*(DWORD*)(s + 8) + 0x58)); return true;
}
// While Tab has picked one unit, the panel of the group stays (the game marks the picked card in it) and the unit's own panel with the weapons stands below it. The game shows only one of the two: with every
// picture their parent (0x11f8ce0, called by its draw function 0x11f9e90) takes the group (+0xb8) or the unit (+0xb4). While a unit is picked the game does not choose at all, both are made here as it makes them
// (0x11f8f70, 0x11f7490): the group with all selected units, the unit with a list of one. As soon as nothing is picked any more, both go and the game makes its own again. The selection stays as it is.
static const DWORD CHOICE_SLOT = 0x1a0185cu + 8, CHOICE_FN = 0x11f9e90u; static DWORD g_tab_unit, g_tab_list[2]; // the panel keeps the address of the list
static const Ids* TabUnit(DWORD view) { // the whole selection while a single unit of it is picked
    const DWORD s = SelectionOf(view); if (!s || !g_view || s != SelectionOf(g_view) || !Hold_(s)) return nullptr; g_tab_unit = g_ring_[g_ring_at]; return (const Ids*)(s + 0x10);
}
typedef void (__fastcall *Part)(DWORD, void*); typedef void (__fastcall *Part1)(DWORD, void*, DWORD); static const float RAISE = 190; // height of the unit's panel with the gap below it, in the units of the interface
static float* Sizes(DWORD part) { return (float*)(part + 0x6c); } // 4, 5: width and height, 6, 7: shift, 12..15: which point of the part lies on which point of its parent, 0..1
static DWORD Room(DWORD bytes) { return ((DWORD (__cdecl*)(DWORD, DWORD, DWORD, DWORD))0x528c00u)(1, bytes, 1, *(DWORD*)0x1d6b084u); }
// The group panel makes a card for every unit it gets and reads two entries of the interface for it without a question (0x11d2a07, 0x11d2a46): a unit that lacks one of them crashes the game. So the same questions first.
static bool HasCard(DWORD view, DWORD id) {
    const DWORD map = *(DWORD*)(view + 0x2c), keys = *(DWORD*)0x2026170u; if (!map || !keys) return false; const DWORD o = ((DWORD (__fastcall*)(DWORD, void*, DWORD))0x131b350u)(map, nullptr, id); if (!o || !*(DWORD*)(o + 4)) return false;
    return ((DWORD (__fastcall*)(DWORD, void*, DWORD))0x131b2e0u)(o, nullptr, *(DWORD*)(keys + 0x1ac)) != 0;
}
static void __fastcall ChoiceDraw(DWORD self, void* edx, DWORD context) {
    static DWORD mine; static bool late; /* the group panel made here; its frame is not in the list of parts yet */ DWORD &unit = *(DWORD*)(self + 0xb4), &group = *(DWORD*)(self + 0xb8); const DWORD screen = *(DWORD*)(self + 0xb0); const bool both = unit && group; static int said;
    const DWORD view = ((DWORD (__fastcall*)(DWORD, void*))0x93db30u)(screen, nullptr); const Ids* all = TabUnit(view); static DWORD cards[256]; DWORD n = 0; bool in = false;
    if (all) { for (DWORD i = 0; i < all->count && n < 256; ++i) if (HasCard(view, all->at[i])) { in |= all->at[i] == g_tab_unit; cards[n++] = all->at[i]; } if (n < all->count) { static int told; if (++told <= 10) Log("tab: %d of %d units have a card%s\r\n", (int)n, (int)all->count, in ? "" : ", not the picked one"); } if (n < 2 || !in) all = nullptr; } // then the game shows what it wants
    if (!all) { if (both) { unit = group = 0; ((Part)0x10c3720u)(self, nullptr); } ((Part1)CHOICE_FN)(self, edx, context); return; }
    if (!both || group != mine) {
        const DWORD had = group ? 2 : unit ? 1 : 0, a_ = Room(0x114), b_ = a_ ? Room(0x1a8) : 0; if (!b_) { ((Part1)CHOICE_FN)(self, edx, context); return; }
        unit = group = 0; const DWORD g = ((DWORD (__fastcall*)(DWORD, void*, DWORD))0x11d2d80u)(a_, nullptr, screen); ((Part1)0x11ec240u)(self, nullptr, g); group = mine = g; // it empties the parent first and puts a frame around the panel
        const DWORD u = ((DWORD (__fastcall*)(DWORD, void*, DWORD, DWORD))0x11d3680u)(b_, nullptr, screen, 1), last = *(DWORD*)(self + 0x54), first = *(DWORD*)(self + 0x58); const bool now = first && first != self + 0x54; late = !now; float *a = Sizes(self), *p = Sizes(u);
        a[5] += RAISE; if (now) { const DWORD frame = first - 8; float* f = Sizes(frame); f[7] -= RAISE * f[15]; ((Part1)0x10c11a0u)(frame, nullptr, 0); } p[7] -= 20; // 20: the gap that the game leaves below it
        ((void (__fastcall*)(DWORD, void*, DWORD, int))0x10c3270u)(self, nullptr, u, -1); unit = u; ((Part1)0x10c11a0u)(self, nullptr, 0); ((Part1)0x12059b0u)(screen, nullptr, 1);
        if (++said <= 10) Log("tab: group and unit panel, before %d, frame %s, last %d, parent %d x %d, unit %d x %d\r\n", had, now ? "there" : "comes later", last != first, (int)a[4], (int)a[5], (int)p[4], (int)p[5]);
    }
    else if (late) { const DWORD first = *(DWORD*)(self + 0x58); if (first && first != self + 0x54) { late = false; float* f = Sizes(first - 8); f[7] -= RAISE * f[15]; ((Part1)0x10c11a0u)(first - 8, nullptr, 0); } }
    const DWORD whole[2] = {(DWORD)cards, n}; ((Part1)0x11ddc90u)(group, nullptr, (DWORD)whole); g_tab_list[0] = (DWORD)&g_tab_unit; g_tab_list[1] = 1; ((Part1)0x11de550u)(unit, nullptr, (DWORD)g_tab_list); // the group copies its list
    ((Part1)0x10c4b90u)(self, nullptr, context);
}

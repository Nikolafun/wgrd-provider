// Part of command.cpp: which view of the battle does the player use? The mouse over the map tells it. From the view comes the list of selected units (Selected in routes.h).
static volatile DWORD g_view, g_view_world;
typedef void (__fastcall *PickFn)(DWORD policy, void* edx, DWORD ev); static const DWORD PICK[2][2] = {{0x1a02d6cu, 0x1207ad0u}, {0x1a02d98u, 0x12079b0u}}; // what the mouse does over the map while no order waits for a place: selecting units
static void Look_(DWORD policy) { // the same way to the view as in 0x1207b36
    DWORD a, b, c, f; if (!Rd(policy + 0x18, &a, 4) || !Rd(a + 0xc, &b, 4) || !Rd(b, &c, 4) || !Rd(c + 4, &f, 4) || f < 0x401000u || f > 0x1900000u) return; const DWORD v = ((DWORD (__fastcall*)(DWORD, void*))f)(b, nullptr); if (v) { g_view = v; g_view_world = *(DWORD*)WORLD; }
}
static void __fastcall Pick0(DWORD policy, void* edx, DWORD ev) { Look_(policy); ((PickFn)PICK[0][1])(policy, edx, ev); }
static void __fastcall Pick1(DWORD policy, void* edx, DWORD ev) { Look_(policy); ((PickFn)PICK[1][1])(policy, edx, ev); }
static void See(DWORD policy) { g_view = *(DWORD*)(policy + 0x10); g_view_world = *(DWORD*)WORLD; } // the mouse moves over the map
static void Viewing() { Swap(PICK[0][0], PICK[0][1], (void*)&Pick0, "selecting"); Swap(PICK[1][0], PICK[1][1], (void*)&Pick1, "selecting, box"); }
// Tab with several units selected: one after the other gets the orders alone, Shift + Tab goes back, after the last one all of them again. The game has this already for a click on one kind of unit in
// the panel (0x11dc9f0): a selection inside the selection, used by every order and dropped after it. The step goes on after that order: Tab, order, Tab, order gives each unit its own.
static DWORD g_ring_[256]; static int g_ring_n, g_ring_at; static DWORD g_tab_all;
static bool TabKey_(bool back) { // interface thread; false: nothing to go through, the key is the game's
    if (!g_view || g_view_world != *(DWORD*)WORLD || !*(DWORD*)WORLD) return false; const DWORD s = ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(g_view, nullptr); if (!s) return false;
    const Ids &all = *(const Ids*)(s + 0x10), &part = *(const Ids*)(s + 0x30); if (!all.at || all.count < 2 || all.count > 256) return false;
    DWORD sum = all.count; for (DWORD i = 0; i < all.count; ++i) sum += all.at[i] * 2654435761u; // the same units, in any order
    const bool group = part.at && part.count > 1 && part.count < all.count; bool fresh = sum != g_tab_all || !g_ring_n; if (group) { fresh = fresh || (int)part.count != g_ring_n; for (DWORD i = 0; !fresh && i < part.count; ++i) { bool in = false; for (int k = 0; k < g_ring_n; ++k) in |= g_ring_[k] == part.at[i]; fresh = !in; } }
    if (fresh) { const Ids& from = group ? part : all; g_ring_n = 0; for (DWORD i = 0; i < from.count; ++i) g_ring_[g_ring_n++] = from.at[i]; g_ring_at = -1; g_tab_all = sum; }
    if (g_ring_n < 2) return false; g_ring_at += back ? -1 : 1; if (g_ring_at >= g_ring_n) g_ring_at = -1; if (g_ring_at < -1) g_ring_at = g_ring_n - 1;
    ((void (__fastcall*)(DWORD, void*))0x1318cf0u)(s, nullptr); auto add = [&](DWORD id) { ((void (__fastcall*)(DWORD, void*, DWORD))0x13193d0u)(s, nullptr, id); };
    if (g_ring_at >= 0) add(g_ring_[g_ring_at]); else if (g_ring_n < (int)all.count) for (int i = 0; i < g_ring_n; ++i) add(g_ring_[i]); // back to the whole group
static int said; if (++said <= 20) Log("tab: %d of %d, %d selected, %d picked\r\n", g_ring_at + 1, g_ring_n, (int)all.count, (int)part.count); return true;
}
// While Tab has picked one unit, the panel of the group stays (the game marks the picked card in it) and the unit's own panel with the weapons stands below it. The game shows only one of the two: with every
// picture their parent (0x11f8ce0, called by its draw function 0x11f9e90) takes the group (+0xb8) or the unit (+0xb4). While a unit is picked the game does not choose at all, both are made here as it makes them
// (0x11f8f70, 0x11f7490): the group with all selected units, the unit with a list of one. As soon as nothing is picked any more, both go and the game makes its own again. The selection stays as it is.
static const DWORD CHOICE_SLOT = 0x1a0185cu + 8, CHOICE_FN = 0x11f9e90u; static DWORD g_tab_unit, g_tab_list[2]; // the panel keeps the address of the list
static const Ids* TabUnit(DWORD view) { // is a single unit picked now? Not any more after an order, the game drops the pick then. Returns the whole selection
    if (!view || !g_view || g_view_world != *(DWORD*)WORLD || g_ring_at < 0 || g_ring_at >= g_ring_n) return nullptr; auto of = [](DWORD v) { return ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(v, nullptr); }; const DWORD s = of(view); if (!s) return nullptr;
    static int said; if (s != of(g_view)) { if (++said <= 5) Log("tab: the panel looks at another selection, %08x and %08x\r\n", view, g_view); return nullptr; }
    const Ids &all = *(const Ids*)(s + 0x10), &part = *(const Ids*)(s + 0x30); if (!all.at || all.count < 2 || all.count > 256 || !part.at || part.count != 1 || part.at[0] != g_ring_[g_ring_at]) return nullptr;
    for (DWORD i = 0; i < all.count; ++i) if (all.at[i] == part.at[0]) { g_tab_unit = part.at[0]; return &all; } return nullptr; // still alive and selected
}
typedef void (__fastcall *Part)(DWORD, void*); typedef void (__fastcall *Part1)(DWORD, void*, DWORD); static const float RAISE = 190; // height of the unit's panel with the gap below it, in the units of the interface
static float* Sizes(DWORD part) { return (float*)(part + 0x6c); } // 4, 5: width and height, 6, 7: shift, 12..15: which point of the part lies on which point of its parent, 0..1
static DWORD Room(DWORD bytes) { return ((DWORD (__cdecl*)(DWORD, DWORD, DWORD, DWORD))0x528c00u)(1, bytes, 1, *(DWORD*)0x1d6b084u); }
static void __fastcall ChoiceDraw(DWORD self, void* edx, DWORD context) {
    static DWORD mine; static bool late; /* the group panel made here; its frame is not in the list of parts yet */ DWORD &unit = *(DWORD*)(self + 0xb4), &group = *(DWORD*)(self + 0xb8); const DWORD screen = *(DWORD*)(self + 0xb0); const bool both = unit && group; static int said;
    const Ids* all = TabUnit(((DWORD (__fastcall*)(DWORD, void*))0x93db30u)(screen, nullptr));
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
    const DWORD whole[2] = {(DWORD)all->at, all->count}; ((Part1)0x11ddc90u)(group, nullptr, (DWORD)whole); g_tab_list[0] = (DWORD)&g_tab_unit; g_tab_list[1] = 1; ((Part1)0x11de550u)(unit, nullptr, (DWORD)g_tab_list); // the group copies its list
    ((Part1)0x10c4b90u)(self, nullptr, context);
}

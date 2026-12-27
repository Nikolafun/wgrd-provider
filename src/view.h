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
static DWORD g_ring_[256]; static int g_ring_n, g_ring_at; static DWORD g_tab_all, g_tab_time; static int g_tab_shown, g_tab_of;
static bool TabKey_(bool back) { // interface thread; false: nothing to go through, the key is the game's
    if (!g_view || g_view_world != *(DWORD*)WORLD || !*(DWORD*)WORLD) return false; const DWORD s = ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(g_view, nullptr); if (!s) return false;
    const Ids &all = *(const Ids*)(s + 0x10), &part = *(const Ids*)(s + 0x30); if (!all.at || all.count < 2 || all.count > 256) return false;
    DWORD sum = all.count; for (DWORD i = 0; i < all.count; ++i) sum += all.at[i] * 2654435761u; // the same units, in any order
    const bool group = part.at && part.count > 1 && part.count < all.count; bool fresh = sum != g_tab_all || !g_ring_n; if (group) { fresh = fresh || (int)part.count != g_ring_n; for (DWORD i = 0; !fresh && i < part.count; ++i) { bool in = false; for (int k = 0; k < g_ring_n; ++k) in |= g_ring_[k] == part.at[i]; fresh = !in; } }
    if (fresh) { const Ids& from = group ? part : all; g_ring_n = 0; for (DWORD i = 0; i < from.count; ++i) g_ring_[g_ring_n++] = from.at[i]; g_ring_at = -1; g_tab_all = sum; }
    if (g_ring_n < 2) return false; g_ring_at += back ? -1 : 1; if (g_ring_at >= g_ring_n) g_ring_at = -1; if (g_ring_at < -1) g_ring_at = g_ring_n - 1;
    ((void (__fastcall*)(DWORD, void*))0x1318cf0u)(s, nullptr); auto add = [&](DWORD id) { ((void (__fastcall*)(DWORD, void*, DWORD))0x13193d0u)(s, nullptr, id); };
    if (g_ring_at >= 0) add(g_ring_[g_ring_at]); else if (g_ring_n < (int)all.count) for (int i = 0; i < g_ring_n; ++i) add(g_ring_[i]); // back to the whole group
    g_tab_shown = g_ring_at + 1; g_tab_of = g_ring_n; g_tab_time = GetTickCount(); static int said; if (++said <= 20) Log("tab: %d of %d, %d selected\r\n", g_tab_shown, g_tab_of, (int)all.count); return true;
}
static void TabHint(DWORD label, DWORD to) { // a short line at the mouse: which one it is
    static DWORD first, at; const DWORD t = GetTickCount(); if (label != first) { if (t - at < 120) return; first = label; } at = t; if (!g_tab_time || t - g_tab_time > 1500 || g_view_world != *(DWORD*)WORLD) return;
    HWND w = GetForegroundWindow(); DWORD pid = 0; POINT p; RECT r; GetWindowThreadProcessId(w, &pid); if (pid != GetCurrentProcessId() || !GetCursorPos(&p) || !ScreenToClient(w, &p) || !GetClientRect(w, &r) || r.bottom < 300) return;
    char text[48]; if (g_tab_shown) wsprintfA(text, "UNIT %d OF %d", g_tab_shown, g_tab_of); else wsprintfA(text, "ALL %d UNITS", g_tab_of); const float dot = r.bottom / 720.0f < 1 ? 1 : r.bottom / 720.0f, wide = lstrlenA(text) * 6 * dot; Words(to, p.x - wide / 2, p.y - r.bottom * 0.05f, dot, text, 0xffffa845);
}
// While Tab has picked one unit, its panel with the weapons stands at the bottom as usual and the panel of the group above it. The game shows only one of the two: with every picture their parent (0x11f8ce0, called
// by its draw function 0x11f9e90) takes the group (+0xb8) or the unit (+0xb4). Here the parent gets both: the group is kept up by the game itself, the unit is a second child made as in 0x11f7490, with a list of one.
// As soon as nothing is picked any more, both go and the game makes its own again. The selection stays as it is.
static const DWORD CHOICE_SLOT = 0x1a0185cu + 8, CHOICE_FN = 0x11f9e90u; static DWORD g_tab_unit, g_tab_list[2]; // the panel keeps the address of the list
static bool TabUnit(DWORD view) { // is a single unit picked now? Not any more after an order, the game drops the pick then
    if (!view || view != g_view || g_view_world != *(DWORD*)WORLD || g_ring_at < 0 || g_ring_at >= g_ring_n) return false; const DWORD s = ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(view, nullptr); if (!s) return false;
    const Ids &all = *(const Ids*)(s + 0x10), &part = *(const Ids*)(s + 0x30); if (!all.at || all.count < 2 || !part.at || part.count != 1 || part.at[0] != g_ring_[g_ring_at]) return false;
    for (DWORD i = 0; i < all.count; ++i) if (all.at[i] == part.at[0]) { g_tab_unit = part.at[0]; return true; } return false; // still alive and selected
}
typedef void (__fastcall *Part)(DWORD, void*); typedef void (__fastcall *Part1)(DWORD, void*, DWORD); static const float RAISE = 190; // height of the unit's panel with the gap below it, in the units of the interface
static float* Sizes(DWORD part) { return (float*)(part + 0x6c); } // 4, 5: width and height, 6, 7: shift, 12..15: which point of the part lies on which point of its parent, 0..1
static void TabShow(DWORD panel) { g_tab_list[0] = (DWORD)&g_tab_unit; g_tab_list[1] = 1; ((Part1)0x11de550u)(panel, nullptr, (DWORD)g_tab_list); }
static void __fastcall ChoiceDraw(DWORD self, void* edx, DWORD context) {
    DWORD &unit = *(DWORD*)(self + 0xb4), &group = *(DWORD*)(self + 0xb8); const bool both = unit && group; static int said;
    if (!TabUnit(((DWORD (__fastcall*)(DWORD, void*))0x93db30u)(*(DWORD*)(self + 0xb0), nullptr))) { if (both) { unit = group = 0; ((Part)0x10c3720u)(self, nullptr); } ((Part1)CHOICE_FN)(self, edx, context); return; }
    if (both) { const DWORD u = unit, g = group; unit = 0; ((Part)0x11f8ce0u)(self, nullptr); if (group == g && !unit) { unit = u; TabShow(u); } } // otherwise the selection has changed, the next picture sees to it
    else if (unit) TabShow(unit); // the game shows one panel for all, they are of one kind
    else {
        ((Part)0x11f8ce0u)(self, nullptr); const DWORD first = *(DWORD*)(self + 0x58);
        if (group && !unit && first && first != self + 0x54) if (const DWORD room = ((DWORD (__cdecl*)(DWORD, DWORD, DWORD, DWORD))0x528c00u)(1, 0x1a8, 1, *(DWORD*)0x1d6b084u)) {
            const DWORD frame = first - 8, u = ((DWORD (__fastcall*)(DWORD, void*, DWORD, DWORD))0x11d3680u)(room, nullptr, *(DWORD*)(self + 0xb0), 1); float *a = Sizes(self), *f = Sizes(frame), *p = Sizes(u);
            a[5] += RAISE; f[7] -= RAISE * f[15]; p[7] -= 20; // 20: the gap that the game leaves below it
            ((void (__fastcall*)(DWORD, void*, DWORD, int))0x10c3270u)(self, nullptr, u, -1); unit = u; TabShow(u); ((Part1)0x10c11a0u)(frame, nullptr, 0); ((Part1)0x10c11a0u)(self, nullptr, 0);
            if (++said <= 10) Log("tab: unit panel below the group, parent %d x %d, group %d x %d at %d%%, unit %d x %d\r\n", (int)a[4], (int)a[5], (int)f[4], (int)f[5], (int)(f[15] * 100), (int)p[4], (int)p[5]);
        }
    }
    ((Part1)0x10c4b90u)(self, nullptr, context);
}

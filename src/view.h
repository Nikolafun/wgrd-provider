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
// While Tab has picked one unit, the panel of that unit with its weapons stands where the panel of the group was. The game chooses between the two with every picture (0x11f8ce0, called by the draw function of
// their parent 0x11f9e90): more than one kind of unit selected, the group; otherwise the unit. Here the same steps as its own way to the unit (0x11f8fd3), with a list of one. The selection stays as it is.
static const DWORD CHOICE_SLOT = 0x1a0185cu + 8, CHOICE_FN = 0x11f9e90u; static DWORD g_tab_unit, g_tab_list[2]; // the panel keeps the address of the list
static bool TabUnit(DWORD view) { // is a single unit picked now? Not any more after an order, the game drops the pick then
    if (!view || view != g_view || g_view_world != *(DWORD*)WORLD || g_ring_at < 0 || g_ring_at >= g_ring_n) return false; const DWORD s = ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(view, nullptr); if (!s) return false;
    const Ids &all = *(const Ids*)(s + 0x10), &part = *(const Ids*)(s + 0x30); if (!all.at || all.count < 2 || !part.at || part.count != 1 || part.at[0] != g_ring_[g_ring_at]) return false;
    for (DWORD i = 0; i < all.count; ++i) if (all.at[i] == part.at[0]) { g_tab_unit = part.at[0]; return true; } return false; // still alive and selected
}
static void __fastcall ChoiceDraw(DWORD self, void* edx, DWORD context) {
    typedef void (__fastcall *Fn)(DWORD, void*); typedef void (__fastcall *Fn1)(DWORD, void*, DWORD);
    if (!TabUnit(((DWORD (__fastcall*)(DWORD, void*))0x93db30u)(*(DWORD*)(self + 0xb0), nullptr))) { ((Fn1)CHOICE_FN)(self, edx, context); return; }
    if (*(DWORD*)(self + 0xb8)) { *(DWORD*)(self + 0xb8) = 0; ((Fn)0x10c3720u)(self, nullptr); } // the panel of the group goes
    ((Fn)0x11f7490u)(self, nullptr); if (const DWORD panel = *(DWORD*)(self + 0xb4)) { g_tab_list[0] = (DWORD)&g_tab_unit; g_tab_list[1] = 1; ((Fn1)0x11de550u)(panel, nullptr, (DWORD)g_tab_list); }
    ((Fn1)0x10c4b90u)(self, nullptr, context); static bool said; if (!said) { said = true; Log("tab: panel of a single unit\r\n"); }
}

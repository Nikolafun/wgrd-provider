// Part of command.cpp: which view of the battle does the player use? The mouse over the map tells it. From the view comes the list of selected units (Selected in routes.h).
static volatile DWORD g_view, g_view_world;
typedef void (__fastcall *PickFn)(DWORD policy, void* edx, DWORD ev); static const DWORD PICK[2][2] = {{0x1a02d6cu, 0x1207ad0u}, {0x1a02d98u, 0x12079b0u}}; // what the mouse does over the map while no order waits for a place: selecting units
static void Look_(DWORD policy) { // the same way to the view as in 0x1207b36
    DWORD a, b, c, f; if (!Rd(policy + 0x18, &a, 4) || !Rd(a + 0xc, &b, 4) || !Rd(b, &c, 4) || !Rd(c + 4, &f, 4) || f < 0x401000u || f > 0x1900000u) return; const DWORD v = ((DWORD (__fastcall*)(DWORD, void*))f)(b, nullptr); if (v) { g_view = v; g_view_world = *(DWORD*)WORLD; }
}
static void Before(); static void __fastcall Pick0(DWORD policy, void* edx, DWORD ev) { Look_(policy); Before(); ((PickFn)PICK[0][1])(policy, edx, ev); }
static void __fastcall Pick1(DWORD policy, void* edx, DWORD ev) { Look_(policy); Before(); ((PickFn)PICK[1][1])(policy, edx, ev); }
static void See(DWORD policy) { g_view = *(DWORD*)(policy + 0x10); g_view_world = *(DWORD*)WORLD; Before(); } // the mouse moves over the map
static void __fastcall Copied(DWORD self, void* edx);
static void Viewing() { Swap(PICK[0][0], PICK[0][1], (void*)&Pick0, "selecting"); Swap(PICK[1][0], PICK[1][1], (void*)&Pick1, "selecting, box"); Swap(0x1987510u, 0x9b0ab0u, (void*)&Copied, "copying the selection"); }
// Tab with several units selected: one card after the other gets the orders alone, Shift + Tab goes back, after the last one all of them again. The game knows a selection inside the selection (s + 0x30):
// orders take it when it is not empty, else the whole selection (0x1318dc0, 0x1207499), and the panel marks the cards in it. A card is a company, all vehicles that were bought together, marked only when all
// its units are picked (0x11e39d5), so one step is one card. A selection of one company only has no cards: there one step is one vehicle. The game empties the inner list whenever it copies the selection
// (0x9b0ab0), so Copied puts it back at once: the pick stays until Tab is pressed again or something else is selected. All this is the selection of this player only; orders travel as the game's own.
static DWORD g_ring_[256], g_ring_card[256]; static int g_ring_from[257], g_ring_n, g_ring_at = -1; static DWORD g_tab_all; // the units step by step, the company of each step, where each step begins
static DWORD g_row[256]; static int g_row_n; // the cards as the game's own panel had them last, from left to right
static DWORD SelectionOf(DWORD view) { return view ? ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(view, nullptr) : 0; }
static DWORD Sum(const DWORD* at, DWORD count) { DWORD sum = count; for (DWORD i = 0; i < count; ++i) sum += at[i] * 2654435761u; return sum; } // the same units, in any order
static DWORD Sum(const Ids& l) { return Sum(l.at, l.count); }
static void Assign(DWORD list, const DWORD* from, int n) { *(DWORD*)(list + 0xc) = 0; DWORD spare = 0; ((void (__fastcall*)(DWORD, void*, const DWORD*, const DWORD*, DWORD))0x1317ed0u)(list, nullptr, from, from + n, (DWORD)&spare); } // as the game copies such a list (0x1319580)
// Only the inner list is written. 0x1318cf0 and 0x13193d0 must not be used for it: they change the selection itself (list +0x54 of s + 8), the group would be gone with the next picture.
static void Give_(DWORD s, const DWORD* ids, int n) { static const DWORD none = 0; Assign(s + 0x30, n ? ids : &none, n); }
static DWORD Entry(DWORD view, DWORD id, DWORD key) { // what the interface knows of a unit or a company under one of its keys
    const DWORD map = *(DWORD*)(view + 0x2c), keys = *(DWORD*)0x2026170u; if (!map || !keys) return 0; const DWORD o = ((DWORD (__fastcall*)(DWORD, void*, DWORD))0x131b350u)(map, nullptr, id); if (!o || !*(DWORD*)(o + 4)) return 0;
    return ((DWORD (__fastcall*)(DWORD, void*, DWORD))0x131b2e0u)(o, nullptr, *(DWORD*)(keys + key));
}
static DWORD CompanyOf(DWORD view, DWORD id) { const DWORD e = Entry(view, id, 0x138); return e ? *(DWORD*)(e + 0x18) : id; } // as in 0x11f2080
static bool HasCard(DWORD view, DWORD company) { return Entry(view, company, 0x1ac) != 0; } // the panel reads this entry without a question (0x11d2a46): a card for something that lacks it crashes the game
static int CompaniesOf(DWORD view, const Ids& from, DWORD* to) { // without doubles, in the order of the game's row
    static DWORD found[256]; int n = 0, k = 0; for (DWORD i = 0; i < from.count && n < 256; ++i) { const DWORD c = CompanyOf(view, from.at[i]); int j = 0; while (j < n && found[j] != c) ++j; if (j == n) found[n++] = c; }
    for (int r = 0; r < g_row_n; ++r) for (int j = 0; j < n; ++j) if (found[j] && found[j] == g_row[r]) { to[k++] = found[j]; found[j] = 0; } for (int j = 0; j < n; ++j) if (found[j]) to[k++] = found[j]; return k;
}
static int StepLength(int i) { return g_ring_from[i + 1] - g_ring_from[i]; }
static int StepOf(const Ids& part) { const DWORD sum = Sum(part); for (int i = 0; i < g_ring_n; ++i) if (StepLength(i) == (int)part.count && Sum(g_ring_ + g_ring_from[i], part.count) == sum) return i; return -1; }
static bool Hold_(DWORD s) { // interface thread. True: one card is picked
    if (g_ring_at < 0 || g_ring_at >= g_ring_n || !s || g_view_world != *(DWORD*)WORLD) return false; const Ids &all = *(const Ids*)(s + 0x10), &part = *(const Ids*)(s + 0x30);
    if (!all.at || all.count < 2 || all.count > 256 || Sum(all) != g_tab_all) { static int said; if (++said <= 10) Log("tab: another selection, %d units\r\n", (int)all.count); const bool ours = part.at && StepOf(part) >= 0; g_ring_at = -1; g_ring_n = 0; g_tab_all = 0; if (ours) Give_(s, nullptr, 0); return false; } // another selection, or one of them is gone
    if (part.count && part.at) { const int i = StepOf(part); g_ring_at = i; return i >= 0; } // a click on another card: go on from there; on a kind of cards: no longer ours
    static int said; if (++said <= 10) Log("tab: the game dropped the pick, put back\r\n"); Give_(s, g_ring_ + g_ring_from[g_ring_at], StepLength(g_ring_at)); return part.count != 0;
}
static void Before() { if (g_view && g_ring_at >= 0) Hold_(SelectionOf(g_view)); }
static DWORD g_tab_thread; static void __fastcall Copied(DWORD self, void* edx) { ((void (__fastcall*)(DWORD, void*))0x9b0ab0u)(self, edx); if (g_ring_at >= 0 && GetCurrentThreadId() == g_tab_thread) Before(); }
static void Ring(DWORD view, const Ids& from) {
    static DWORD card[256]; const int n = CompaniesOf(view, from, card); g_ring_n = 0; g_ring_from[0] = 0; int k = 0;
    if (n < 2) { for (DWORD i = 0; i < from.count; ++i) { g_ring_card[g_ring_n] = n ? card[0] : 0; g_ring_[k++] = from.at[i]; g_ring_from[++g_ring_n] = k; } return; }
    for (int c = 0; c < n; ++c) { for (DWORD i = 0; i < from.count; ++i) if (CompanyOf(view, from.at[i]) == card[c]) g_ring_[k++] = from.at[i]; g_ring_card[g_ring_n] = card[c]; g_ring_from[++g_ring_n] = k; }
}
static bool TabKey_(bool back) { // interface thread; false: nothing to go through, the key is the game's
    g_tab_thread = GetCurrentThreadId();
    if (!g_view || g_view_world != *(DWORD*)WORLD || !*(DWORD*)WORLD) return false; const DWORD s = SelectionOf(g_view); if (!s) return false;
    const Ids &all = *(const Ids*)(s + 0x10), &part = *(const Ids*)(s + 0x30); if (!all.at || all.count < 2 || all.count > 256) return false; const DWORD sum = Sum(all); static DWORD base; // which units the ring was made of
    const bool some = part.at && part.count && part.count < all.count; const int at = some && g_ring_n && sum == g_tab_all ? StepOf(part) : -1;
    if (at >= 0) g_ring_at = at; // a card of the ring is picked, by Tab or by a click
    else { // all cards of the group, always; from a kind of cards that is picked on with its first one
        const DWORD b = Sum(all); if (sum != g_tab_all || !g_ring_n || b != base) { Ring(g_view, all); base = b; g_tab_all = sum; } g_ring_at = -1;
        if (some) { int i = StepOf(part); if (i < 0) { for (int k = 0; k < g_ring_n && i < 0; ++k) for (DWORD j = 0; j < part.count; ++j) if (part.at[j] == g_ring_[g_ring_from[k]]) i = k; if (i >= 0 && !back) --i; } g_ring_at = i; } }
    if (g_ring_n < 2) { g_ring_n = 0; return false; } g_ring_at += back ? -1 : 1; if (g_ring_at >= g_ring_n) g_ring_at = -1; if (g_ring_at < -1) g_ring_at = g_ring_n - 1;
    const int whole = g_ring_from[g_ring_n]; if (g_ring_at >= 0) Give_(s, g_ring_ + g_ring_from[g_ring_at], StepLength(g_ring_at)); else Give_(s, g_ring_, whole < (int)all.count ? whole : 0); // back to the whole group
    // While the game waits for a place to fire at, it goes on with the units that had the orders when that began: its lines came from all of them. Beginning it anew takes the picked ones (0x1358d50, as the key for it does). Only for this order: others would be given at once.
    const DWORD orders = ((DWORD (__fastcall*)(DWORD, void*))0x51a500u)(g_view, nullptr); DWORD type; if (orders && Rd(orders + 0xc, &type, 4) && type == FIRE) { ((void (__fastcall*)(DWORD, void*, DWORD))0x1358d50u)(orders, nullptr, FIRE); static int told; if (++told <= 10) Log("tab: fire at a place, now with the picked units\r\n"); }
    static int said; if (++said <= 60) Log("tab: card %d of %d (company %u, %d units), %d selected, %d picked, the game has %d\r\n", g_ring_at + 1, g_ring_n, (unsigned)(g_ring_at >= 0 ? g_ring_card[g_ring_at] : 0), g_ring_at >= 0 ? StepLength(g_ring_at) : 0, (int)all.count, (int)part.count, *(int*)(*(DWORD*)(s + 8) + 0x58)); return true;
}
// While Tab has picked one unit, the panel of the group stays (the game marks the picked card in it) and the unit's own panel with the weapons stands below it. The game shows only one of the two: with every
// picture their parent (0x11f8ce0, called by its draw function 0x11f9e90) takes the group (+0xb8) or the unit (+0xb4). While a unit is picked the game does not choose at all, both are made here as it makes them
// (0x11f8f70, 0x11f7490): the group with the companies of all selected units, the unit with the units of the picked card. As soon as nothing is picked any more, both go and the game makes its own again. The selection stays as it is.
static const DWORD CHOICE_SLOT = 0x1a0185cu + 8, CHOICE_FN = 0x11f9e90u; static DWORD g_tab_list[2]; // the panel keeps the address of the list
static const Ids* TabUnit(DWORD view) { // the whole selection while a single card of it is picked
    const DWORD s = SelectionOf(view); if (!s || !g_view || s != SelectionOf(g_view) || !Hold_(s)) return nullptr; return (const Ids*)(s + 0x10);
}
typedef void (__fastcall *Part)(DWORD, void*); typedef void (__fastcall *Part1)(DWORD, void*, DWORD); static float g_raise; // how far the group goes up, in the units of the interface (the screen is 1200 high)
static float Raise(int cards) { int rows = (cards + 4) / 5; if (rows > 4) rows = 4; return rows * 49.2f - 68.4f; } // the game's room for the group holds four rows of five cards and is filled from the top; the last row used then stands 5 above the panel of the unit
static float* Sizes(DWORD part) { return (float*)(part + 0x6c); } // 4, 5: width and height, 6, 7: shift, 12..15: which point of the part lies on which point of its parent, 0..1
static DWORD Room(DWORD bytes) { return ((DWORD (__cdecl*)(DWORD, DWORD, DWORD, DWORD))0x528c00u)(1, bytes, 1, *(DWORD*)0x1d6b084u); }
static void __fastcall ChoiceDraw(DWORD self, void* edx, DWORD context) {
    static DWORD mine; static bool late; /* the group panel made here; its frame is not in the list of parts yet */ DWORD &unit = *(DWORD*)(self + 0xb4), &group = *(DWORD*)(self + 0xb8); const DWORD screen = *(DWORD*)(self + 0xb0); const bool both = unit && group; static int said;
    const DWORD view = ((DWORD (__fastcall*)(DWORD, void*))0x93db30u)(screen, nullptr); const Ids* all = TabUnit(view); static DWORD cards[256]; static int cards_n; bool in = false;
    if (!all && group && !both) { const int n = *(int*)(group + 0xd0); const DWORD* at = *(const DWORD**)(group + 0xcc); if (at && n > 0 && n <= 256) { memcpy(g_row, at, n * 4); g_row_n = n; } } // the order of the game's own row
    if (all) { static DWORD c[256]; const int n = CompaniesOf(view, *all, c); cards_n = 0; for (int i = 0; i < n; ++i) if (HasCard(view, c[i])) { in |= c[i] == g_ring_card[g_ring_at]; cards[cards_n++] = c[i]; } static int told; if (n > 1 && (cards_n < n || !in) && ++told <= 10) Log("tab: %d of %d companies have a card%s\r\n", cards_n, n, in ? "" : ", not the picked one"); if (cards_n < 2 || !in) all = nullptr; } // then the game shows what it wants
    if (!all) { if (both) { unit = group = 0; ((Part)0x10c3720u)(self, nullptr); } ((Part1)CHOICE_FN)(self, edx, context); return; }
    if (!both || group != mine) {
        const DWORD had = group ? 2 : unit ? 1 : 0, a_ = Room(0x114), b_ = a_ ? Room(0x1a8) : 0; if (!b_) { ((Part1)CHOICE_FN)(self, edx, context); return; }
        unit = group = 0; const DWORD g = ((DWORD (__fastcall*)(DWORD, void*, DWORD))0x11d2d80u)(a_, nullptr, screen); ((Part1)0x11ec240u)(self, nullptr, g); group = mine = g; // it empties the parent first and puts a frame around the panel
        const DWORD u = ((DWORD (__fastcall*)(DWORD, void*, DWORD, DWORD))0x11d3680u)(b_, nullptr, screen, 1), last = *(DWORD*)(self + 0x54), first = *(DWORD*)(self + 0x58); const bool now = first && first != self + 0x54; late = !now; float *a = Sizes(self), *p = Sizes(u);
        g_raise = Raise(cards_n); a[5] += g_raise; if (now) { const DWORD frame = first - 8; float* f = Sizes(frame); f[7] -= g_raise * f[15]; ((Part1)0x10c11a0u)(frame, nullptr, 0); } p[7] -= 20; // 20: the gap that the game leaves below it
        ((void (__fastcall*)(DWORD, void*, DWORD, int))0x10c3270u)(self, nullptr, u, -1); unit = u; ((Part1)0x10c11a0u)(self, nullptr, 0); ((Part1)0x12059b0u)(screen, nullptr, 1);
        if (++said <= 10) Log("tab: group and unit panel, before %d, frame %s, last %d, parent %d x %d, unit %d x %d\r\n", had, now ? "there" : "comes later", last != first, (int)a[4], (int)a[5], (int)p[4], (int)p[5]);
    }
    else if (late) { const DWORD first = *(DWORD*)(self + 0x58); if (first && first != self + 0x54) { late = false; float* f = Sizes(first - 8); f[7] -= g_raise * f[15]; ((Part1)0x10c11a0u)(first - 8, nullptr, 0); } }
    const DWORD whole[2] = {(DWORD)cards, (DWORD)cards_n}; ((Part1)0x11ddc90u)(group, nullptr, (DWORD)whole); static DWORD now_[256]; const int len = StepLength(g_ring_at); memcpy(now_, g_ring_ + g_ring_from[g_ring_at], len * 4); g_tab_list[0] = (DWORD)now_; g_tab_list[1] = len; ((Part1)0x11de550u)(unit, nullptr, (DWORD)g_tab_list); // the group copies its list
    ((Part1)0x10c4b90u)(self, nullptr, context);
}

// The unit card has three columns for weapons. A unit with more of them gets the others by turning the mouse wheel over the card (or with a click on the arrows).
// The game builds the whole card anew for every unit: it makes a list of the weapons and fills the columns with the first three. This file moves the list on before
// that, and asks for the same card again after a turn of the wheel. Included by loadouts.cpp; only the interface's own thread comes here.
struct WeaponCard { DWORD panel, unit; int count, first; DWORD drawn; }; static WeaponCard g_cards[6]; static const DWORD CARD_PANEL = 0x1a01750u;
static WeaponCard* CardOf(DWORD panel, bool make) {
    WeaponCard* old = g_cards; for (auto& c : g_cards) { if (c.panel == panel) return &c; if (GetTickCount() - c.drawn > GetTickCount() - old->drawn) old = &c; } if (!make) return nullptr; *old = {panel, 0, 0, 0, GetTickCount()}; return old;
}
// The signs of a unit need a row of their own. The card is a list from top to bottom (weapons, armor, table) whose height the game measures itself, so an empty box put in front of the
// weapons moves everything below it and lets the card grow. It is made and freed like the game's own parts; units without signs get none.
static DWORD g_building; static const DWORD ROWS_AT = 0x11ececdu, ROWS_ADD = 0x10cb2e0u, EMPTY_BOX = 0x19ddfe0u; static const float ROW_HIGH = 22; // of 1200 units of the screen's height
static void __fastcall AddWeapons(DWORD list, void*, DWORD weapons) {
    const auto add = (void (__fastcall*)(DWORD, void*, DWORD))ROWS_ADD; const DWORD panel = g_building; g_building = 0; static TraitSign s[10];
    if (panel && *(DWORD*)(panel + 0xbc) == list && *(DWORD*)(panel + 0xc8) == weapons && UnitTraits(*(DWORD*)(panel + 0xb8), s, 10) > 0)
        if (const DWORD o = (DWORD)((void* (__cdecl*)(DWORD, DWORD, DWORD, DWORD))0x528c00u)(1, 0xb0, 1, *(DWORD*)0x1d6b084u)) {
            ((void (__fastcall*)(DWORD))0x10bc9f0u)(o); ((void (__fastcall*)(DWORD))0x10c75f0u)(o + 0x6c); *(DWORD*)(o + 0xac) = *(DWORD*)(panel + 0xac); *(DWORD*)o = EMPTY_BOX; *(DWORD*)(o + 0x68) = 0x19de020u;
            *(float*)(o + 0x6c + 0x14) = ROW_HIGH; *(float*)(o + 0x6c + 0x20) = 1; add(list, nullptr, o);
        }
    add(list, nullptr, weapons);
}
static float RowShift(DWORD panel) { // how far the empty row moved the weapons down, in pixels; 0: this card has none
    DWORD list = 0, weapons = 0, items = 0, n = 0, item = 0, first = 0, vt = 0; float a[4], b[4];
    if (!Rd(panel + 0xbc, &list, 4) || !list || !Rd(panel + 0xc8, &weapons, 4) || !weapons || !Rd(list + 0xc4, &items, 4) || !items || !Rd(list + 0xc8, &n, 4) || n < 2 || !Rd(items, &item, 4) || !item || !Rd(item + 0x68, &first, 4) || !first || first == weapons) return 0;
    if (!Rd(first, &vt, 4) || vt != EMPTY_BOX || !Rd(first + 0x14, a, 16) || !Rd(weapons + 0x14, b, 16)) return 0; const float d = b[1] - a[1]; return d > 0 && d < 120 ? d : 0;
}
static float RowMiddle(DWORD panel, float k, float other) { // half way between the name and the pictures of the weapons; other: without a row of their own
    DWORD head = 0, weapons = 0; float a[4], b[4]; if (!RowShift(panel) || !Rd(panel + 0xc4, &head, 4) || !head || !Rd(panel + 0xc8, &weapons, 4) || !weapons || !Rd(head + 0x14, a, 16) || !Rd(weapons + 0x14, b, 16)) return other;
    const float gap = b[1] - a[3]; return gap > 15 * k && gap < 80 * k ? a[3] + gap * .5f : other;
}
static void CardBoxes(DWORD panel, DWORD unit, float row, float shift) { // a few lines for the log: the real places of the card's parts
    static DWORD seen[6]; static int n; if (n >= 6) return; for (int i = 0; i < n; ++i) if (seen[i] == unit) return; seen[n++] = unit;
    int v[5][4] = {}; const DWORD parts[5] = {0, 0xc4, 0xc8, 0xcc, 0xd0}; for (int i = 0; i < 5; ++i) { DWORD o = panel; float b[4]; if (parts[i] && (!Rd(panel + parts[i], &o, 4) || !o)) continue; if (Rd(o + 0x14, b, 16)) for (int k = 0; k < 4; ++k) v[i][k] = (int)b[k]; }
    Log("card: box %d,%d-%d,%d header %d-%d weapons %d-%d armor %d-%d table %d-%d, signs at %d, moved by %d\r\n", v[0][0], v[0][1], v[0][2], v[0][3], v[1][1], v[1][3], v[2][1], v[2][3], v[3][1], v[3][3], v[4][1], v[4][3], (int)row, (int)shift);
}
extern "C" void __cdecl MoveColumns(DWORD frame, DWORD panel) {
    g_building = panel;
    DWORD* list = *(DWORD**)(frame - 0xb0); const int n = *(int*)(frame - 0xac); const DWORD unit = *(DWORD*)(panel + 0xb8); WeaponCard* c = CardOf(panel, true); if (c->unit != unit) { c->unit = unit; c->first = 0; } c->count = n;
    if (n <= 3 || n > 8) { c->first = 0; return; } if (c->first > n - 3) c->first = n - 3; for (int i = 0; i < 3; ++i) list[i] = list[i + c->first];
}
__attribute__((naked)) static void ColumnsStub() { __asm__("pushal\n pushl %edi\n pushl %ebp\n call _MoveColumns\n addl $8, %esp\n popal\n xorl %ecx, %ecx\n movl %ecx, -0x44(%ebp)\n ret"); }
static bool Turn(POINT p, int by) { // true: a card with more weapons lies under the mouse
    for (auto& c : g_cards) {
        DWORD vt = 0, up = 0; float b[4]; BYTE f = 0; if (!c.panel || c.count <= 3 || GetTickCount() - c.drawn > 300 || !Rd(c.panel, &vt, 4) || vt != CARD_PANEL || !Rd(c.panel + 0x14, b, 16) || !Rd(c.panel + 0x26, &f, 1) || !(f & 8)) continue;
        if (p.x < b[0] || p.x >= b[2] || p.y < b[1] || p.y >= b[3]) continue; const int to = c.first + by < 0 ? 0 : c.first + by > c.count - 3 ? c.count - 3 : c.first + by; if (to == c.first) return true;
        if (!Rd(c.panel + 8, &up, 4) || !up) return true; c.first = to; const DWORD panel = c.panel, unit = c.unit;
        ((void (__fastcall*)(DWORD, void*, DWORD, DWORD, DWORD))0x11ec740u)(panel, nullptr, unit, 0, 1); ((void (__fastcall*)(DWORD, void*, DWORD))0x10c11a0u)(up - 0x54, nullptr, 0); return true;
    }
    return false;
}
// The row of traits: signs between the name and the pictures of the weapons. While the mouse is on one its description hangs below the row, drawn here because the game's own box knows no colors.
static void TraitPaint(DWORD o, DWORD to) {
    struct Traits_ { DWORD unit, used; int n; TraitSign s[10]; }; static Traits_ kept[4]; const DWORD u = *(DWORD*)(o + 0xb8); if (!u || !(*(BYTE*)(o + 0x26) & 8)) return; // four: cards that are compared lie side by side
    Traits_* c = nullptr; const DWORD now = GetTickCount(); for (auto& q : kept) if (q.unit == u) c = &q; if (!c) { c = kept; for (auto& q : kept) if (now - q.used > now - c->used) c = &q; c->unit = u; c->n = UnitTraits(u, c->s, 10); } c->used = now; if (c->n <= 0) return;
    const float* b = (const float*)(o + 0x14); const float w = b[2] - b[0], k = w / 582; if (!(w > 200 && w < 3000)) return; const int size = (int)(19 * k + .5f); const float step = 27 * k, down = RowShift(o), y = RowMiddle(o, k, b[1] + w * 0.142f - 19 * k), x = b[0] + 14 * k, half = size * .5f; CardBoxes(o, u, y, down);
    HWND h = GetForegroundWindow(); DWORD pid = 0; POINT p; GetWindowThreadProcessId(h, &pid); int over = -1; if (pid == GetCurrentProcessId() && GetCursorPos(&p) && ScreenToClient(h, &p) && p.y >= y - half - 2 * k && p.y < y + half + 2 * k && p.x >= x) { over = (int)((p.x - x) / step); if (over >= c->n) over = -1; }
    for (int i = 0; i < c->n; ++i) { const float l = x + i * step; Bar(to, l, y - half - 1.5f * k, l + 24 * k, y + half + 1.5f * k, i == over ? 0xf02c4231 : 0xb0101810); if (const Text_* t = Sign(c->s[i].sign, size)) Paint(to, t, (int)(l + 12 * k - half + .5f), (int)(y - half + .5f), c->s[i].color); }
    if (over < 0) return; const TraitSign& s = c->s[over]; const float high = 14 * k, line = 19 * k, edge = k < 1 ? 1 : k; const auto wide = [&](const char* t) { const Text_* q = *t ? Letters(t, (int)(high + .5f)) : nullptr; return q ? (float)q->wide : 0.0f; };
    char label[16][32]; float tab = 0, most = wide(s.title); for (int i = 0; i < s.lines; ++i) { label[i][0] = 0; if (*s.line[i].label) { wsprintfA(label[i], "%s:", s.line[i].label); const float q = wide(label[i]) + 16 * k; if (q > tab) tab = q; } }
    bool before = false; for (int i = 0; i < s.lines; ++i) { before = before || label[i][0]; const float q = (before ? tab : 0) + wide(s.line[i].text); if (q > most) most = q; }
    float left = x + over * step, right = left + most + 24 * k; const float limit = b[2] - 12 * k; if (right > limit) { left -= right - limit; right = limit; } if (left < b[0] + 12 * k) left = b[0] + 12 * k; const float top = y + half + 5 * k, low = top + (s.lines + 1) * line + 14 * k;
    Bar(to, left - edge, top - edge, right + edge, low + edge, 0xffffffff); Bar(to, left, top, right, low, 0xff0a100c); Type(to, left + 12 * k, top + 7 * k + line * .5f, s.title, high, 0, s.color); before = false;
    for (int i = 0; i < s.lines; ++i) { const float at = top + 7 * k + line * (i + 1.5f); float from = left + 12 * k; before = before || label[i][0]; if (label[i][0]) Type(to, from, at, label[i], high, 0, s.line[i].color); if (before) from += tab; Type(to, from, at, s.line[i].text, high, 0, 0xffffff, right - from - 8 * k); }
}
static const DWORD PANEL_SLOT = CARD_PANEL + 8, PANEL_DRAW = 0x11f9ec0u; static float g_arrow[2][4]; static DWORD g_arrow_at;
static void __fastcall PanelHook(DWORD o, void* edx, DWORD to) { // small arrows at the edges of the weapon pictures: there is more
    ((void (__fastcall*)(DWORD, void*, DWORD))PANEL_DRAW)(o, edx, to); TraitPaint(o, to); WeaponCard* c = CardOf(o, false); if (!c) return; c->drawn = GetTickCount(); if (c->count <= 3 || !(*(BYTE*)(o + 0x26) & 8)) return;
    DWORD v = *(DWORD*)(o + 0xb4); if (!v || !Rd(v + 4, &v, 4) || !v || !Rd(v + 0xc, &v, 4) || !v || !Rd(v + 0x10, &v, 4) || !v) return; const float* b = (const float*)(o + 0x14); const float w = b[2] - b[0], u = w / 290; if (!(w > 100 && w < 3000)) return;
    g_arrow_at = GetTickCount(); const float y = b[1] + w * 0.142f + RowShift(o); // the row of the weapon pictures
    for (int side = 0; side < 2; ++side) {
        const bool more = side ? c->first < c->count - 3 : c->first > 0; const float x = side ? b[2] - 8 * u : b[0] + 8 * u; float a[4] = {x - 7 * u, y - 10 * u, x + 7 * u, y + 10 * u}; if (!more) { g_arrow[side][0] = g_arrow[side][2] = 0; continue; } memcpy(g_arrow[side], a, 16);
        const BYTE back[4] = {18, 26, 14, 225}, green[4] = {0x75, 0xff, 0x7f, 255}; auto fill = (void (__fastcall*)(DWORD, void*, DWORD, const float*, const BYTE*, int))0x10df610u; fill(v, nullptr, to, a, back, -1);
        for (int k = 0; k < 6; ++k) { const float h = (6 - k) * u * 1.1f, l = side ? x - 3 * u + k * u : x + 2 * u - k * u, r[4] = {l, y - h, l + u, y + h}; fill(v, nullptr, to, r, green, -1); }
    }
}
static bool TurnClick(POINT p) { if (GetTickCount() - g_arrow_at < 300) for (int s = 0; s < 2; ++s) { const float* a = g_arrow[s]; if (p.x >= a[0] && p.x < a[2] && p.y >= a[1] && p.y < a[3]) return Turn(p, s ? 1 : -1); } return false; }
static void Columns() {
    static const BYTE want[5] = {0x33, 0xc9, 0x89, 0x4d, 0xbc}, room[5] = {0xb8, 0x1c, 0, 0, 0}; BYTE cur[5], put[5] = {0xe8}; DWORD old; const DWORD AT = 0x11eccc1u, ROOM = 0x11ecb6cu;
    if (!Rd(AT, cur, 5) || memcmp(cur, want, 5) || !Rd(ROOM, cur, 5) || memcmp(cur, room, 5) || !Swap(PANEL_SLOT, PANEL_DRAW, (void*)&PanelHook, "weapon columns")) { Log("weapon columns off: unexpected game version\r\n"); return; }
    if (VirtualProtect((void*)ROOM, 5, PAGE_EXECUTE_READWRITE, &old)) { *(BYTE*)(ROOM + 1) = 0x5c; VirtualProtect((void*)ROOM, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)ROOM, 5); } else return; // space for more than four weapons
    *(DWORD*)(put + 1) = (DWORD)&ColumnsStub - (AT + 5); if (VirtualProtect((void*)AT, 5, PAGE_EXECUTE_READWRITE, &old)) { memcpy((void*)AT, put, 5); VirtualProtect((void*)AT, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)AT, 5); }
    if (!SwapCall(ROWS_AT, ROWS_ADD, (void*)&AddWeapons)) Log("card: no row of its own for the signs, unexpected game version\r\n");
}

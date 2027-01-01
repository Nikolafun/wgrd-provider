// The unit card has three columns for weapons. A unit with more of them gets the others by turning the mouse wheel over the card (or with a click on the arrows).
// The game builds the whole card anew for every unit: it makes a list of the weapons and fills the columns with the first three. This file moves the list on before
// that, and asks for the same card again after a turn of the wheel. Included by loadouts.cpp; only the interface's own thread comes here.
struct WeaponCard { DWORD panel, unit; int count, first; DWORD drawn; }; static WeaponCard g_cards[6]; static const DWORD CARD_PANEL = 0x1a01750u;
static WeaponCard* CardOf(DWORD panel, bool make) {
    WeaponCard* old = g_cards; for (auto& c : g_cards) { if (c.panel == panel) return &c; if (GetTickCount() - c.drawn > GetTickCount() - old->drawn) old = &c; } if (!make) return nullptr; *old = {panel, 0, 0, 0, GetTickCount()}; return old;
}
extern "C" void __cdecl MoveColumns(DWORD frame, DWORD panel) {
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
// The line of the trait: between the name and the pictures of the weapons. While the mouse is on the word its description hangs below it, drawn here because the game's own box knows no colors.
static void TraitPaint(DWORD o, DWORD to) {
    static DWORD unit; static char word[40]; static TraitLine l[12]; static int n; const DWORD u = *(DWORD*)(o + 0xb8); if (!(*(BYTE*)(o + 0x26) & 8)) return; if (u != unit) { unit = u; n = UnitTrait(u, word, l, 12); } if (n <= 0) return;
    const float* b = (const float*)(o + 0x14); const float w = b[2] - b[0], k = w / 582; if (!(w > 200 && w < 3000)) return; const float high = 14 * k, y = b[1] + w * 0.142f - 19 * k, x = b[0] + 20 * k; const Text_* t = Letters(word, (int)(high + .5f)); if (!t) return;
    const float box[4] = {x - 9 * k, y - 9 * k, x + t->wide + 9 * k, y + 9 * k}; { static int said; DWORD c = 0; float q[4] = {}; if (++said <= 3) { Rd(o + 0xc8, &c, 4); Rd(c + 0x14, q, 16); Log("card: box %d %d %d %d, columns %d %d %d %d, trait at %d\r\n", (int)b[0], (int)b[1], (int)b[2], (int)b[3], (int)q[0], (int)q[1], (int)q[2], (int)q[3], (int)y); } } HWND h = GetForegroundWindow(); DWORD pid = 0; POINT p; GetWindowThreadProcessId(h, &pid); const bool over = pid == GetCurrentProcessId() && GetCursorPos(&p) && ScreenToClient(h, &p) && p.x >= box[0] && p.x < box[2] && p.y >= box[1] && p.y < box[3];
    Bar(to, box[0], box[1], box[2], box[3], over ? 0xf02c4231 : 0xd0101810); Type(to, x, y, word, high, 0, 0xffd23c); if (!over) return;
    const float line = 19 * k, left = b[0] + 24 * k, right = b[2] - 24 * k, top = box[3] + 4 * k, low = top + n * line + 14 * k, edge = k < 1 ? 1 : k; Bar(to, left - edge, top - edge, right + edge, low + edge, 0xffffffff); Bar(to, left, top, right, low, 0xff0a100c);
    for (int i = 0; i < n; ++i) { const float at = top + 7 * k + line * (i + .5f); float from = left + 12 * k; if (*l[i].label) { char s[32]; wsprintfA(s, "%s:", l[i].label); Type(to, from, at, s, high, 0, l[i].color); } if (i) from += 138 * k; Type(to, from, at, l[i].text, high, 0, 0xffffff, right - from - 10 * k); }
}
static const DWORD PANEL_SLOT = CARD_PANEL + 8, PANEL_DRAW = 0x11f9ec0u; static float g_arrow[2][4]; static DWORD g_arrow_at;
static void __fastcall PanelHook(DWORD o, void* edx, DWORD to) { // small arrows at the edges of the weapon pictures: there is more
    ((void (__fastcall*)(DWORD, void*, DWORD))PANEL_DRAW)(o, edx, to); TraitPaint(o, to); WeaponCard* c = CardOf(o, false); if (!c) return; c->drawn = GetTickCount(); if (c->count <= 3 || !(*(BYTE*)(o + 0x26) & 8)) return;
    DWORD v = *(DWORD*)(o + 0xb4); if (!v || !Rd(v + 4, &v, 4) || !v || !Rd(v + 0xc, &v, 4) || !v || !Rd(v + 0x10, &v, 4) || !v) return; const float* b = (const float*)(o + 0x14); const float w = b[2] - b[0], u = w / 290; if (!(w > 100 && w < 3000)) return;
    g_arrow_at = GetTickCount(); const float y = b[1] + w * 0.142f; // the row of the weapon pictures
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
}

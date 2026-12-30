// Tanks of an alliance. In a deck of one nation every tank has its own card. In a deck of an alliance the tanks of the partner nations that cost about the same (the same class, that is under 50, 50 to 80, 85 to 130, 135 to 155, or from 160 on, and up to ten points apart, five for the cheap ones, five more for tanks of one family) share one card:
// a PT-91 with a T-72B of 1989, a Ch'onma-ho V with a T-72B. Nothing is prepared for it in the mod: the pairs are found here when such a deck is opened, from nation, kind and price of the units, and the menu is drawn with the
// game's own filled rectangles instead of pictures. The tanks stay different units, but the card counts for all of them together, as with every other menu. Included by loadouts.cpp.
static void Called(DWORD u, char* to, int most);
static int Kind(DWORD u) { // tanks of one family go together first; light tanks only with light ones
    static const struct { const char* name; int kind; } K[] = {{"PT-91", 1}, {"T-72", 1}, {"T-90", 1}, {"CH'ONMA", 1}, {"M-84", 1}, {"M-91", 1}, {"T-80", 2}, {"T-64", 2}, {"T-55", 3}, {"T-54", 3}, {"T-62", 3}, {"TYPE 59", 3}, {"ZTZ-59", 3}, {"ZTZ-69", 3}, {"LEOPARD 1", 4}, {"LEOPARD C", 4}, {"LEOPARD AS", 4}, {"LEOPARD 2", 5}, {"M48", 6}, {"M60", 6}, {"SUPER M60", 6}, {"MAG'ACH", 6}, {"M1", 7}, {"K1", 7}, {"CENTURION", 8}, {"STRV 10", 8}, {"SH'OT", 8}, {"OLIFANT", 8}, {"T-34", 9},
        {"PT-", -1}, {"BMP", -1}, {"SCORPION", -1}, {"M551", -1}, {"AMX-13", -1}, {"AMX-10", -1}, {"ROOIKAT", -1}, {"ZTS", -1}, {"SINHUNG", -1}, {"M41", -1}};
    char t[64]; Called(u, t, sizeof t); const char* n = !strncmp(t, "KPZ ", 4) ? t + 4 : t; for (auto& k : K) if (!strncmp(n, k.name, strlen(k.name))) return k.kind; return 0;
}
static bool Alone(DWORD u) { char t[64]; Called(u, t, sizeof t); return !strncmp(t, "STRV 121", 8); } // tanks that keep a card of their own in every alliance
static bool Apart(DWORD a, DWORD b) { // two tanks that never share one, whatever they cost: the M1A2 and a Leopard 2 in the decks of the USA and West Germany
    char s[64], t[64]; Called(a, s, sizeof s); Called(b, t, sizeof t); auto is = [](const char* n, const char* k) { return !strncmp(!strncmp(n, "KPZ ", 4) ? n + 4 : n, k, strlen(k)); }; return (is(s, "M1A2") && is(t, "LEOPARD 2")) || (is(t, "M1A2") && is(s, "LEOPARD 2"));
}
static const int PAIR0 = 1024, PAIRS = 64, WIDE = 8; static int g_allied, g_pairs; static short g_own[PAIRS][3]; // the usual menu of each tank of such a card, -1: none. The first list of the card is the tank, the others are the lists of that menu
static bool Tank(DWORD u) { DWORD v[2]; return u && Rd(u, v, 4) && v[0] == UNIT_VT && Rd(u + 0xa8, v, 4) && v[0] == 9; }
static int Price(DWORD u) { DWORD v[2]; int p; return Rd(u + 0xdc, v, 8) && v[1] == 5 && v[0] && Rd(v[0], &p, 4) && p > 0 && p < 2000 ? p : 0; }
static int Nation(DWORD u) { WORD c; return Rd(u + 0x88, &c, 2) ? AllianceMember(g_allied, c) : -1; }
static bool OnePart(DWORD a, DWORD b); // both units share their cards
struct Card_ { DWORD unit; int menu, nation, price, kind; bool used; int cost[WIDE], costs; }; // cost: of all its versions
static int Band(int price) { return (price >= 50) + (price >= 85) + (price >= 135) + (price >= 160); } // light, medium, heavy and so on: tanks of different bands never share a card
// Rows. The list of the deck screen climbs from each unit to the first one of its row (UpgradeRequire, +0xa4) and then asks a table for all units that follow that one. The game fills that table once, when it starts, so changing
// +0xa4 is not enough: the answer is replaced, too (Follow). While a deck of an alliance is open the tanks stand like this: tanks that share a card bring their rows together, a tank left alone goes to the partner's row of the same
// family, and every row is sorted by price, the cheapest first. A row never gets longer than ROW cards that way. The old values come back with the next kind of deck.
static const int ROW = 6, TANKS = 512; static struct { DWORD unit, was; } g_moved[TANKS]; static int g_moves; static DWORD g_line[TANKS]; static struct Row_ { DWORD root; DWORD answer[5]; } g_row[TANKS]; static int g_rows_;
static const DWORD FOLLOW_AT = 0x12bfb08u, FOLLOW_FN = 0xb9ce00u; // the only call that makes the rows of the deck screen
static DWORD Root(DWORD u) { DWORD up; for (int i = 0; i < 16 && Rd(u + 0xa4, &up, 4) && up; ++i) u = up; return u; }
static void Unjoin() { DWORD v; g_rows_ = 0; while (g_moves) { --g_moves; if (Rd(g_moved[g_moves].unit, &v, 4) && v == UNIT_VT) *(DWORD*)(g_moved[g_moves].unit + 0xa4) = g_moved[g_moves].was; } }
static DWORD __fastcall Follow(DWORD unit) { for (int i = 0; i < g_rows_; ++i) if (g_row[i].root == unit) return (DWORD)g_row[i].answer; return ((DWORD (__fastcall*)(DWORD))FOLLOW_FN)(unit); }
static bool g_follow; static void Rows_() { g_follow = SwapCall(FOLLOW_AT, FOLLOW_FN, (void*)&Follow); Log("rows of alliances %s\r\n", g_follow ? "on" : "off: unexpected game version"); }
static void Join(const Card_* c, int n, const Menu* fresh, DWORD list, DWORD total) {
    static struct T_ { DWORD unit, root; int price, kind, nation, row; bool shown; } s[TANKS]; int m = 0; if (!g_follow) return;
    for (DWORD i = 0; i < total && m < TANKS; ++i) { DWORD u; if (Rd(list + 4 * i, &u, 4) && Tank(u) && Nation(u) >= 0) { s[m] = {u, Root(u), Price(u), Kind(u), Nation(u), m, Alone(u)}; for (int k = 0; k < m; ++k) if (s[k].root == s[m].root) { s[m].row = s[k].row; break; } ++m; } }
    auto at = [&](DWORD u) { for (int i = 0; i < m; ++i) if (s[i].unit == u) return i; return -1; };
    for (int i = 0; i < n; ++i) { const int k = at(c[i].unit); if (k >= 0 && !c[i].used) s[k].shown = true; }
    for (int p = PAIR0; p < PAIR0 + g_pairs; ++p) { const int k = at(fresh[p].unit[0]); if (k >= 0) s[k].shown = true; }
    auto cards = [&](int row) { int q = 0; for (int i = 0; i < m; ++i) q += s[i].row == row && s[i].shown; return q; };
    auto bring = [&](int a, int b) { if (a < 0 || b < 0 || s[a].row == s[b].row || cards(s[a].row) + cards(s[b].row) > ROW) return; const int from = s[b].row, to = s[a].row; for (int i = 0; i < m; ++i) if (s[i].row == from) s[i].row = to; };
    static bool done[PAIRS]; memset(done, 0, sizeof done); // shared cards, the cheap ones first
    for (;;) { int best = -1; for (int p = 0; p < g_pairs; ++p) if (!done[p] && (best < 0 || Price(fresh[PAIR0 + p].unit[0]) < Price(fresh[PAIR0 + best].unit[0]))) best = p; if (best < 0) break; done[best] = true; const Menu& e = fresh[PAIR0 + best]; const int x = at(e.unit[0]); for (int k = 1; k < e.list[1].count; ++k) { const int y = at(e.unit[k]); if (x >= 0 && y >= 0 && (s[x].kind == s[y].kind || !s[x].kind || !s[y].kind)) bring(x, y); } } // not a T-34 with a T-55: two families keep their rows
    for (int i = 0; i < m; ++i) { // a tank alone in its row
        if (!s[i].shown || s[i].kind <= 0 || cards(s[i].row) > 1) continue; int best = -1, most = 0;
        for (int k = 0; k < m; ++k) if (s[k].shown && s[k].row != s[i].row && s[k].kind == s[i].kind && s[k].nation != s[i].nation) { const int others = cards(s[k].row); if (others < ROW && (others > most || (others == most && best >= 0 && s[k].price > s[best].price))) { most = others; best = k; } }
        if (best >= 0 && 2 * s[i].price > s[best].price) bring(best, i);
    }
    int used = 0; for (int r = 0; r < m; ++r) {
        int first = used; for (int i = 0; i < m; ++i) if (s[i].row == r) { int k = used++; while (k > first && s[at(g_line[k - 1])].price > s[i].price) { g_line[k] = g_line[k - 1]; --k; } g_line[k] = s[i].unit; }
        if (used == first) continue; const DWORD root = g_line[first]; Row_& w = g_row[g_rows_++]; memset(&w, 0, sizeof w); w.root = root; w.answer[2] = (DWORD)(g_line + first + 1); w.answer[1] = w.answer[3] = (DWORD)(used - first - 1);
        for (int k = first; k < used; ++k) { DWORD* const up = (DWORD*)(g_line[k] + 0xa4); g_moved[g_moves++] = {g_line[k], *up}; *up = k == first ? 0 : root; }
        static int told; if (cards(r) > 1 && ++told <= 60) { Log("rows:"); for (int k = first; k < used; ++k) if (s[at(g_line[k])].shown) { char t[64]; Called(g_line[k], t, sizeof t); Log(" %s %d,", t, Price(g_line[k])); } Log("\r\n"); }
    }
}
// The USA and West Germany together get one card of the M1A2 and one of the Leopard 2A5, each of its own. The limit (+0x90) of these tanks is lowered while such a deck is open and comes back with the next kind of deck.
static struct { DWORD unit, was; } g_single[16]; static int g_singled;
static void Single(DWORD list, DWORD total) {
    DWORD v; while (g_singled) { --g_singled; if (Rd(g_single[g_singled].unit, &v, 4) && v == UNIT_VT) *(DWORD*)(g_single[g_singled].unit + 0x90) = g_single[g_singled].was; } if (!g_allied) return;
    DWORD hit[16]; int n = 0; bool kind[2] = {}; for (DWORD i = 0; i < total && n < 16; ++i) { DWORD u; if (!Rd(list + 4 * i, &u, 4) || !Tank(u) || Nation(u) < 0) continue; char t[64]; Called(u, t, sizeof t); const char* q = !strncmp(t, "KPZ ", 4) ? t + 4 : t; const bool a = !strncmp(q, "M1A2", 4), b = !strncmp(q, "LEOPARD 2A5", 11); if (a || b) { hit[n++] = u; kind[b] = true; } }
    if (kind[0] && kind[1]) for (int i = 0; i < n; ++i) { DWORD& most = *(DWORD*)(hit[i] + 0x90); g_single[g_singled++] = {hit[i], most}; if (most > 1) most = 1; }
}
static void FindPairs(Menu* fresh, const bool* bad, DWORD list, DWORD total) {
    Single(list, total); g_pairs = 0; Unjoin(); if (!g_allied) return; static Card_ c[512]; int n = 0;
    for (DWORD i = 0; i < total && n < 512; ++i) {
        DWORD u, at; BYTE seen; if (!Rd(list + 4 * i, &u, 4) || !Tank(u) || !Rd(u + 0xb4, &at, 4) || !at || !Rd(at, &seen, 1) || !seen) continue; const int nation = Nation(u), price = Price(u); if (nation < 0 || !price || Alone(u)) continue;
        bool skip = false; for (int k = 0; k < g_gones; ++k) skip = skip || g_gone[k] == u;
        for (int a = 0; a < g_twins && !skip; ++a) if (g_twin[a].unit == u) for (int b = 0; b < g_twins && !skip; ++b) skip = b != a && g_twin[b].group == g_twin[a].group && Nation(g_twin[b].unit) >= 0; // the same vehicle in both nations is one card already
        int menu = -1; for (int m = 0; m < PAIR0 && !skip && menu < 0; ++m) if (fresh[m].count) for (int k = 0; k < fresh[m].count; ++k) if (fresh[m].unit[k] == u) { menu = m; skip = bad[m] || k != 0; for (int q = 0; q < fresh[m].count; ++q) skip = skip || (fresh[m].unit[q] && (!Tank(fresh[m].unit[q]) || Nation(fresh[m].unit[q]) != nation)); break; }
        if (!skip) { Card_& q = c[n++]; q = {u, menu, nation, price, Kind(u), false, {price}, 1}; for (int k = 1; menu >= 0 && k < fresh[menu].count; ++k) if (const int p = Price(fresh[menu].unit[k])) if (q.costs < WIDE) q.cost[q.costs++] = p; }
    }
    auto near_ = [&](int a, int b) { // how well two tanks fit, less is better; -1: not at all
        const bool same = c[a].kind && c[a].kind == c[b].kind; int best = -1; if ((c[a].kind < 0) != (c[b].kind < 0)) return -1; if (Apart(c[a].unit, c[b].unit)) return -1;
        const int far_ = c[a].price > c[b].price ? c[a].price - c[b].price : c[b].price - c[a].price; if (far_ > 15) return -1; // the usual versions must be near, too: no Ariete (155) with a Leopard 2A4 (130) because there is one with better shells
        for (int i = 0; i < c[a].costs; ++i) for (int k = 0; k < c[b].costs; ++k) { const int x = c[a].cost[i], y = c[b].cost[k], d = (x > y ? x - y : y - x) + (i || k ? 3 : 0); if (Band(x) == Band(y) && d <= (x < 50 ? 5 : 10) + (same ? 5 : 0) + (i || k ? 3 : 0) && (best < 0 || d < best)) best = d; }
        return best < 0 ? -1 : best + (same ? 0 : 16); };
    for (; g_pairs < PAIRS;) {
        int best = 999, top = 0, x = -1, y = -1; for (int a = 0; a < n; ++a) if (!c[a].used) for (int b = a + 1; b < n; ++b) if (!c[b].used && c[a].nation != c[b].nation) { const int d = near_(a, b), p = c[a].price + c[b].price; if (d >= 0 && (d < best || (d == best && p < top))) { best = d; top = p; x = a; y = b; } }
        if (x < 0) break; int part[4] = {x, y}, parts = 2; if (c[y].nation < c[x].nation) { part[0] = y; part[1] = x; }
        for (int a = 0, d = 999; a < n; ++a) if (!c[a].used && a != x && a != y && c[a].nation != c[x].nation && c[a].nation != c[y].nation && near_(a, x) >= 0 && near_(a, y) >= 0 && near_(a, x) + near_(a, y) < d) { d = near_(a, x) + near_(a, y); part[2] = a; parts = 3; } // an alliance of three
        int size[2] = {1, 1}, from[3][2] = {{0, 0}, {0, 0}, {0, 0}}; bool fits = true; // the lists of the tanks' own menus stand below the list of tanks, each at its place
        for (int p = 0; p < parts; ++p) { const Card_& q = c[part[p]]; g_own[g_pairs][p] = (short)q.menu; if (q.menu < 0) continue; int l = 0; for (int i = 1; i <= 3; ++i) if (fresh[q.menu].list[i].count > 1) { if (l < 2) { from[p][l] = i; if (fresh[q.menu].list[i].count > size[l]) size[l] = fresh[q.menu].list[i].count; } else fits = false; ++l; } }
        for (int p = 0; p < parts; ++p) c[part[p]].used = true; const int all = parts * size[0] * size[1]; if (!fits || all > MOST) continue;
        Menu e; memset(&e, 0, sizeof e); e.count = all; e.list[1].count = parts; e.list[2].count = size[0]; e.list[3].count = size[1];
        for (int p = 0; p < parts; ++p) { const Card_& q = c[part[p]]; if (q.menu < 0) { e.unit[p] = q.unit; continue; } const Menu& o = fresh[q.menu]; for (int i = 0; i < o.count; ++i) if (o.unit[i]) { const int at[3] = {i % o.list[1].count, i / o.list[1].count % o.list[2].count, i / (o.list[1].count * o.list[2].count)}, x2 = from[p][0] ? at[from[p][0] - 1] : 0, x3 = from[p][1] ? at[from[p][1] - 1] : 0; e.unit[p + parts * (x2 + size[0] * x3)] = o.unit[i]; } }
        for (int p = 0; p < parts; ++p) if (c[part[p]].menu >= 0) fresh[c[part[p]].menu].count = 0;
        fresh[PAIR0 + g_pairs++] = e;
    }
    Join(c, n, fresh, list, total);
    Log("loadouts: %d tanks of alliance %d, %d shared cards\r\n", n, g_allied, g_pairs);
    static int told; if (n && ++told <= 3) for (int m = PAIR0; m < PAIR0 + g_pairs; ++m) { Log("loadouts: card %d:", m); for (int k = 0; k < fresh[m].count; ++k) if (fresh[m].unit[k]) { char t[64]; Called(fresh[m].unit[k], t, sizeof t); Log(" %s %d,", t, Price(fresh[m].unit[k])); } Log("\r\n"); }
}
// ---- letters: a font of Windows, or the one that lies beside the game, turned into filled rectangles once for each text and size
struct Ink { short x0, y0, x1, y1; BYTE dark; }; struct Text_ { char text[64]; int high, wide, n; DWORD used; Ink ink[1400]; }; static Text_* g_text; static const int TEXTS = 96;
static bool Room() { if (!g_text) g_text = (Text_*)VirtualAlloc(nullptr, TEXTS * sizeof(Text_), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); return g_text != nullptr; }
static Text_* Find_(const char* text, int high) { // the place of this text, or the one unused for the longest time, emptied: used is 1 then
    Text_* t = g_text; const DWORD now = GetTickCount(); for (int i = 0; i < TEXTS; ++i) { if (g_text[i].high == high && !strncmp(g_text[i].text, text, 63)) return g_text + i; if (!g_text[i].used || (t->used && now - g_text[i].used > now - t->used)) t = g_text + i; }
    memset(t, 0, sizeof *t); lstrcpynA(t->text, text, 64); t->high = high; t->used = 1; return t;
}
static void Runs(Text_* t, const BYTE* line, int wide, int y) { // one row of points, 0 to 4 dark, added to the rectangles; one that goes on below grows
    for (int x = 0; x < wide;) {
        const int v = line[x]; int e = x + 1; while (e < wide && line[e] == v) ++e;
        if (v) { bool grown = false; for (int k = t->n - 1; k >= 0 && !grown; --k) { Ink& i = t->ink[k]; if (i.x0 == x && i.x1 == e && i.y1 == y && i.dark == v) { i.y1 = (short)(y + 1); grown = true; } }
            if (!grown && t->n < 1400) t->ink[t->n++] = {(short)x, (short)y, (short)e, (short)(y + 1), (BYTE)v}; }
        x = e; }
}
static void Paint(DWORD to, const Text_* t, int left, int up, DWORD color) { static const BYTE PART[5] = {0, 70, 130, 195, 255}; for (int i = 0; i < t->n; ++i) { const Ink& k = t->ink[i]; Bar(to, (float)(left + k.x0), (float)(up + k.y0), (float)(left + k.x1), (float)(up + k.y1), (color & 0xffffff) | (DWORD)PART[k.dark] << 24); } }
static const Text_* Letters(const char* text, int high) {
    if (high < 6 || high > 90 || !*text || !Room()) return nullptr; Text_* t = Find_(text, high); if (t->used != 1) { t->used = GetTickCount() | 2; return t; }
    static bool asked, ours; if (!asked) { asked = true; wchar_t p[MAX_PATH]; ours = Beside(L"bombard.ttf", p) && AddFontResourceExW(p, FR_PRIVATE, nullptr) > 0; Log("pairs: font %s\r\n", ours ? "of the game" : "of Windows"); }
    const int W = 900, H = high * 3 / 2 + 2; BITMAPINFO b = {}; b.bmiHeader.biSize = sizeof b.bmiHeader; b.bmiHeader.biWidth = W; b.bmiHeader.biHeight = -H; b.bmiHeader.biPlanes = 1; b.bmiHeader.biBitCount = 32; void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr); HBITMAP map = dc ? CreateDIBSection(dc, &b, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr; HFONT font = CreateFontW(-high, 0, 0, 0, ours ? FW_NORMAL : FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, ANTIALIASED_QUALITY, 0, ours ? L"Bombardier" : L"Arial");
    t->used = GetTickCount() | 2;
    if (map && font) {
        HGDIOBJ m0 = SelectObject(dc, map), f0 = SelectObject(dc, font); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, 0xffffff); SIZE s = {}; GetTextExtentPoint32A(dc, text, lstrlenA(text), &s); TextOutA(dc, 0, 0, text, lstrlenA(text)); GdiFlush(); t->wide = s.cx < W ? s.cx : W;
        static BYTE line[900]; for (int y = 0; y < H; ++y) { for (int x = 0; x < W; ++x) line[x] = (BYTE)(((((const DWORD*)bits)[y * W + x] >> 8 & 255) + 32) >> 6); Runs(t, line, W, y); }
        SelectObject(dc, m0); SelectObject(dc, f0);
    }
    if (font) DeleteObject(font); if (map) DeleteObject(map); if (dc) DeleteDC(dc); return t;
}
static void Type(DWORD to, float x, float y, const char* text, float high, int side, DWORD color, float room = 0) { // y: the middle. side: 0 from x on, 1 up to x, 2 around x. color: alpha, red, green, blue
    const Text_* t = Letters(text, (int)(high + .5f)); if (t && room > 0) for (float h = high; t && t->wide > room && h > 7;) t = Letters(text, (int)(--h + .5f)); if (!t) return;
    const int left = (int)(x - (side == 1 ? t->wide : side == 2 ? t->wide / 2 : 0) + .5f), up = (int)(y - t->high * .5f + .5f); Paint(to, t, left, up, color);
}
static const char* Plain(const char* code) { static const char* const N[][2] = {{"URSS", "USSR"}, {"RFA", "W. GERMANY"}, {"RDA", "E. GERMANY"}, {"POL", "POLAND"}, {"TCH", "CZECHOSL."}, {"NK", "N. KOREA"}, {"ROK", "S. KOREA"}, {"CHI", "CHINA"}, {"US", "USA"}, {"UK", "UK"}, {"FR", "FRANCE"}, {"CAN", "CANADA"}, {"DAN", "DENMARK"}, {"SWE", "SWEDEN"}, {"NOR", "NORWAY"}, {"ANZ", "ANZAC"}, {"JAP", "JAPAN"}, {"HOL", "NETHERLANDS"}, {"ISR", "ISRAEL"}, {"SA", "SOUTH AFRICA"}, {"FIN", "FINLAND"}, {"YUG", "YUGOSLAVIA"}, {"ITA", "ITALY"}, {"ROM", "ROMANIA"}, {"BUL", "BULGARIA"}}; for (auto& n : N) if (code && !strcmp(code, n[0])) return n[1]; return code ? code : ""; }
static void Called(DWORD u, char* to, int most) { if (UnitName(u, to, most) <= 0 && !Tag(u, to, most)) lstrcpyA(to, "?"); for (char* c = to; *c; ++c) if (*c >= 'a' && *c <= 'z') *c -= 32; }

// Tanks of an alliance. In a deck of one nation every tank has its own card. In a deck of an alliance the tanks of the partner nations that cost about the same (the same class, that is under 50, 50 to 80, 85 to 130, 135 to 155, or from 160 on, and up to ten points apart, five for the cheap ones, five more for tanks of one family) share one card:
// a PT-91 with a T-72B of 1989, a Ch'onma-ho V with a T-72B. Nothing is prepared for it in the mod: the pairs are found here when such a deck is opened, from nation, kind and price of the units, and the menu is drawn with the
// game's own filled rectangles instead of pictures. The tanks stay different units: each one keeps its own number of cards. Included by loadouts.cpp.
static void Called(DWORD u, char* to, int most);
static int Kind(DWORD u) { // tanks of one family go together first; light tanks only with light ones
    static const struct { const char* name; int kind; } K[] = {{"PT-91", 1}, {"T-72", 1}, {"T-90", 1}, {"CH'ONMA", 1}, {"M-84", 1}, {"M-91", 1}, {"T-80", 2}, {"T-64", 2}, {"T-55", 3}, {"T-54", 3}, {"T-62", 3}, {"TYPE 59", 3}, {"ZTZ-59", 3}, {"ZTZ-69", 3}, {"LEOPARD 1", 4}, {"LEOPARD C", 4}, {"LEOPARD AS", 4}, {"LEOPARD 2", 5}, {"M48", 6}, {"M60", 6}, {"SUPER M60", 6}, {"MAG'ACH", 6}, {"M1", 7}, {"K1", 7}, {"CENTURION", 8}, {"STRV 10", 8}, {"SH'OT", 8}, {"OLIFANT", 8}, {"T-34", 9},
        {"PT-", -1}, {"BMP", -1}, {"SCORPION", -1}, {"M551", -1}, {"AMX-13", -1}, {"AMX-10", -1}, {"ROOIKAT", -1}, {"ZTS", -1}, {"SINHUNG", -1}, {"M41", -1}};
    char t[64]; Called(u, t, sizeof t); const char* n = !strncmp(t, "KPZ ", 4) ? t + 4 : t; for (auto& k : K) if (!strncmp(n, k.name, strlen(k.name))) return k.kind; return 0;
}
static const int PAIR0 = 1024, PAIRS = 64, WIDE = 8; static int g_allied, g_pairs; static BYTE g_part[PAIRS][WIDE]; // part: which options are versions of one vehicle and share its cards
static bool Tank(DWORD u) { DWORD v[2]; return u && Rd(u, v, 4) && v[0] == UNIT_VT && Rd(u + 0xa8, v, 4) && v[0] == 9; }
static int Price(DWORD u) { DWORD v[2]; int p; return Rd(u + 0xdc, v, 8) && v[1] == 5 && v[0] && Rd(v[0], &p, 4) && p > 0 && p < 2000 ? p : 0; }
static int Nation(DWORD u) { WORD c; return Rd(u + 0x88, &c, 2) ? AllianceMember(g_allied, c) : -1; }
static bool OnePart(DWORD a, DWORD b); // both units share their cards
struct Card_ { DWORD unit; int menu, nation, price, kind; bool used; int cost[WIDE], costs; }; // cost: of all its versions
static int Band(int price) { return (price >= 50) + (price >= 85) + (price >= 135) + (price >= 160); } // light, medium, heavy and so on: tanks of different bands never share a card
static void FindPairs(Menu* fresh, const bool* bad, DWORD list, DWORD total) {
    g_pairs = 0; if (!g_allied) return; static Card_ c[512]; int n = 0;
    for (DWORD i = 0; i < total && n < 512; ++i) {
        DWORD u, at; BYTE seen; if (!Rd(list + 4 * i, &u, 4) || !Tank(u) || !Rd(u + 0xb4, &at, 4) || !at || !Rd(at, &seen, 1) || !seen) continue; const int nation = Nation(u), price = Price(u); if (nation < 0 || !price) continue;
        bool skip = false; for (int k = 0; k < g_gones; ++k) skip = skip || g_gone[k] == u;
        for (int a = 0; a < g_twins && !skip; ++a) if (g_twin[a].unit == u) for (int b = 0; b < g_twins && !skip; ++b) skip = b != a && g_twin[b].group == g_twin[a].group && Nation(g_twin[b].unit) >= 0; // the same vehicle in both nations is one card already
        int menu = -1; for (int m = 0; m < PAIR0 && !skip && menu < 0; ++m) if (fresh[m].count) for (int k = 0; k < fresh[m].count; ++k) if (fresh[m].unit[k] == u) { menu = m; skip = bad[m] || k != 0; for (int q = 0; q < fresh[m].count; ++q) skip = skip || (fresh[m].unit[q] && (!Tank(fresh[m].unit[q]) || Nation(fresh[m].unit[q]) != nation)); break; }
        if (!skip) { Card_& q = c[n++]; q = {u, menu, nation, price, Kind(u), false, {price}, 1}; for (int k = 0; menu >= 0 && k < fresh[menu].count; ++k) if (const int p = Price(fresh[menu].unit[k])) if (q.costs < WIDE) q.cost[q.costs++] = p; }
    }
    auto near_ = [&](int a, int b) { // how well two tanks fit, less is better; -1: not at all
        const bool same = c[a].kind && c[a].kind == c[b].kind; int best = -1; if ((c[a].kind < 0) != (c[b].kind < 0)) return -1;
        for (int i = 0; i < c[a].costs; ++i) for (int k = 0; k < c[b].costs; ++k) { const int x = c[a].cost[i], y = c[b].cost[k], d = x > y ? x - y : y - x; if (Band(x) == Band(y) && d <= (x < 50 ? 5 : 10) + (same ? 5 : 0) && (best < 0 || d < best)) best = d; }
        return best < 0 ? -1 : best + (same ? 0 : 16); };
    for (; g_pairs < PAIRS;) {
        int best = 999, top = 0, x = -1, y = -1; for (int a = 0; a < n; ++a) if (!c[a].used) for (int b = a + 1; b < n; ++b) if (!c[b].used && c[a].nation != c[b].nation) { const int d = near_(a, b), p = c[a].price + c[b].price; if (d >= 0 && (d < best || (d == best && p > top))) { best = d; top = p; x = a; y = b; } }
        if (x < 0) break; int part[4] = {x, y}, parts = 2; if (c[y].nation < c[x].nation) { part[0] = y; part[1] = x; }
        for (int a = 0, d = 999; a < n; ++a) if (!c[a].used && a != x && a != y && c[a].nation != c[x].nation && c[a].nation != c[y].nation && near_(a, x) >= 0 && near_(a, y) >= 0 && near_(a, x) + near_(a, y) < d) { d = near_(a, x) + near_(a, y); part[2] = a; parts = 3; } // an alliance of three
        DWORD unit[WIDE]; int k = 0; bool fits = true; BYTE* of = g_part[g_pairs];
        for (int p = 0; p < parts; ++p) { const Card_& q = c[part[p]]; if (q.menu < 0) { if (k < WIDE) { of[k] = (BYTE)p; unit[k++] = q.unit; } else fits = false; } else for (int i = 0; i < fresh[q.menu].count; ++i) if (fresh[q.menu].unit[i]) { if (k < WIDE) { of[k] = (BYTE)p; unit[k++] = fresh[q.menu].unit[i]; } else fits = false; } }
        for (int p = 0; p < parts; ++p) c[part[p]].used = true; if (!fits) continue;
        for (int p = 0; p < parts; ++p) if (c[part[p]].menu >= 0) fresh[c[part[p]].menu].count = 0;
        Menu& e = fresh[PAIR0 + g_pairs++]; memset(&e, 0, sizeof e); e.count = k; e.list[1].count = k; e.list[2].count = e.list[3].count = 1; for (int i = 0; i < k; ++i) e.unit[i] = unit[i];
    }
    Log("loadouts: %d tanks of alliance %d, %d shared cards\r\n", n, g_allied, g_pairs);
    static int told; if (n && ++told <= 3) for (int m = PAIR0; m < PAIR0 + g_pairs; ++m) { Log("loadouts: card %d:", m); for (int k = 0; k < fresh[m].count; ++k) { char t[64]; Called(fresh[m].unit[k], t, sizeof t); Log(" %s %d,", t, Price(fresh[m].unit[k])); } Log("\r\n"); }
}
// ---- letters: a font of Windows, or the one that lies beside the game, turned into filled rectangles once for each text and size
struct Ink { short x0, y0, x1, y1; BYTE dark; }; struct Text_ { char text[28]; int high, wide, n; DWORD used; Ink ink[1400]; }; static Text_* g_text; static const int TEXTS = 40;
static const Text_* Letters(const char* text, int high) {
    if (high < 6 || high > 90 || !*text) return nullptr; if (!g_text) { g_text = (Text_*)VirtualAlloc(nullptr, TEXTS * sizeof(Text_), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!g_text) return nullptr; }
    Text_* t = g_text; for (int i = 0; i < TEXTS; ++i) { if (g_text[i].high == high && !strncmp(g_text[i].text, text, 27)) { g_text[i].used = GetTickCount(); return g_text + i; } if (g_text[i].used < t->used) t = g_text + i; }
    static bool asked, ours; if (!asked) { asked = true; wchar_t p[MAX_PATH]; ours = Beside(L"bombard.ttf", p) && AddFontResourceExW(p, FR_PRIVATE, nullptr) > 0; Log("pairs: font %s\r\n", ours ? "of the game" : "of Windows"); }
    const int W = 900, H = high * 3 / 2 + 2; BITMAPINFO b = {}; b.bmiHeader.biSize = sizeof b.bmiHeader; b.bmiHeader.biWidth = W; b.bmiHeader.biHeight = -H; b.bmiHeader.biPlanes = 1; b.bmiHeader.biBitCount = 32; void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr); HBITMAP map = dc ? CreateDIBSection(dc, &b, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr; HFONT font = CreateFontW(-high, 0, 0, 0, ours ? FW_NORMAL : FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, ANTIALIASED_QUALITY, 0, ours ? L"Bombardier" : L"Arial");
    memset(t, 0, sizeof *t); lstrcpynA(t->text, text, 28); t->high = high; t->used = GetTickCount();
    if (map && font) {
        HGDIOBJ m0 = SelectObject(dc, map), f0 = SelectObject(dc, font); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, 0xffffff); SIZE s = {}; GetTextExtentPoint32A(dc, text, lstrlenA(text), &s); TextOutA(dc, 0, 0, text, lstrlenA(text)); GdiFlush(); t->wide = s.cx < W ? s.cx : W;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W;) {
            const auto of = [&](int q) { return ((((const DWORD*)bits)[y * W + q] >> 8 & 255) + 32) >> 6; }; const int v = of(x); int e = x + 1; while (e < W && of(e) == v) ++e;
            if (v) { bool grown = false; for (int k = 0; k < t->n && !grown; ++k) { Ink& i = t->ink[k]; if (i.x0 == x && i.x1 == e && i.y1 == y && i.dark == v) { i.y1 = (short)(y + 1); grown = true; } }
                if (!grown && t->n < 1400) t->ink[t->n++] = {(short)x, (short)y, (short)e, (short)(y + 1), (BYTE)v}; }
            x = e; }
        SelectObject(dc, m0); SelectObject(dc, f0);
    }
    if (font) DeleteObject(font); if (map) DeleteObject(map); if (dc) DeleteDC(dc); return t;
}
static void Type(DWORD to, float x, float y, const char* text, float high, int side, DWORD color, float room = 0) { // y: the middle. side: 0 from x on, 1 up to x, 2 around x. color: alpha, red, green, blue
    const Text_* t = Letters(text, (int)(high + .5f)); if (t && room > 0) for (float h = high; t && t->wide > room && h > 7;) t = Letters(text, (int)(--h + .5f)); if (!t) return;
    const int left = (int)(x - (side == 1 ? t->wide : side == 2 ? t->wide / 2 : 0) + .5f), up = (int)(y - t->high * .5f + .5f); static const BYTE PART[5] = {0, 70, 130, 195, 255};
    for (int i = 0; i < t->n; ++i) { const Ink& k = t->ink[i]; Bar(to, (float)(left + k.x0), (float)(up + k.y0), (float)(left + k.x1), (float)(up + k.y1), (color & 0xffffff) | (DWORD)PART[k.dark] << 24); }
}
static const char* Plain(const char* code) { static const char* const N[][2] = {{"URSS", "USSR"}, {"RFA", "W. GERMANY"}, {"RDA", "E. GERMANY"}, {"POL", "POLAND"}, {"TCH", "CZECHOSL."}, {"NK", "N. KOREA"}, {"ROK", "S. KOREA"}, {"CHI", "CHINA"}, {"US", "USA"}, {"UK", "UK"}, {"FR", "FRANCE"}, {"CAN", "CANADA"}, {"DAN", "DENMARK"}, {"SWE", "SWEDEN"}, {"NOR", "NORWAY"}, {"ANZ", "ANZAC"}, {"JAP", "JAPAN"}, {"HOL", "NETHERLANDS"}, {"ISR", "ISRAEL"}, {"SA", "SOUTH AFRICA"}, {"FIN", "FINLAND"}, {"YUG", "YUGOSLAVIA"}, {"ITA", "ITALY"}}; for (auto& n : N) if (code && !strcmp(code, n[0])) return n[1]; return code ? code : ""; }
static void Called(DWORD u, char* to, int most) { if (UnitName(u, to, most) <= 0 && !Tag(u, to, most)) lstrcpyA(to, "?"); for (char* c = to; *c; ++c) if (*c >= 'a' && *c <= 'z') *c -= 32; }

// Part of loadouts.cpp: cards of the deck change their places with the mouse. A row of the deck (TUIWargame2ShowRoomDeckLine) has nine places: their containers at +0x110, the unit in each at +0x138 (0 = empty). The list at +0x124
// holds only the delete buttons. The rows stand on two screens: one row while a deck is built, all of them in the overview (TUIWargame2ShowRoomPanel). The deck is one list, a row shows the cards of one category in the order of that
// list. So a card that is pulled to another place moves in the list, and the other cards of its row close up. The mouse is read with every picture; the move itself waits for the next message, outside of the drawing.
static const DWORD LINE_SLOT = 0x1a0c9ccu + 8, LINE_FN = 0x12d1d80u, OVERVIEW_VT = 0x1a0d194u; struct Tile { DWORD unit; float box[4]; }; struct Row { DWORD line, at; int n; Tile t[16]; }; static Row g_rows[16];
static struct { bool held, on; int row, from, to; DWORD line; POINT down, now; } g_card; static UINT g_drop_msg; static volatile LONG g_drop; static DWORD g_drop_line; static int g_drop_from, g_drop_to;
static int Category(const Card& c) { return ((int (__cdecl*)(DWORD, DWORD, DWORD))0xbccda0u)(c.unit, c.transport[0], c.transport[1]); } // the game's own rule for the row of a card
static int ByUnit(const Deck& d, const Row& r, int i, int kind) { // the row holds cards of several kinds or in another order: the n-th card of this unit in the row is the n-th one in the deck
    int before = 0; for (int k = 0; k < i; ++k) before += r.t[k].unit == r.t[i].unit; int found = -1; for (int c = 0; c < d.count; ++c) if (d.card[c].unit == r.t[i].unit && before-- == 0) { found = c; break; }
    static int said; if (++said <= 20) Log("deck: row of kind %d in another order, place %d is card %d\r\n", kind, i + 1, found + 1); return found;
}
static int DeckAt(const Deck& d, const Row& r, int i) { // the place in the deck of card i of this row, -1 when the two do not fit
    int found = -1, k = 0, kind = -1; for (int c = 0; c < d.count && kind < 0; ++c) if (r.n && d.card[c].unit == r.t[0].unit) kind = Category(d.card[c]);
    for (int c = 0; c < d.count; ++c) { if (Category(d.card[c]) != kind) continue; if (k >= r.n || r.t[k].unit != d.card[c].unit) return ByUnit(d, r, i, kind); if (k == i) found = c; ++k; } return k == r.n ? found : ByUnit(d, r, i, kind);
}
static DWORD Overview(DWORD line) { DWORD o = 0, vt = 0; return Rd(line + 0x100, &o, 4) && o > 0x10000 && Rd(o - 0x64, &vt, 4) && vt == OVERVIEW_VT ? o - 0x64 : 0; }
static bool Editable(DWORD line, Deck& d) {
    const DWORD o = Overview(line); if (!o) return ScreenAlive() && OpenDeck(d) && !*(BYTE*)(d.manager + 0x14);
    DWORD holder = 0, data = 0, n = 0, first = 0; if (!Rd(o + 0x7c, &holder, 4) || !holder || !Rd(holder + 0x64, &d.manager, 4) || !d.manager || !Rd(d.manager + 4, &data, 4) || !data) return false;
    if (!Rd(data + 0x28, &first, 4) || !Rd(data + 0x2c, &n, 4) || n > 200 || (n && !first)) return false; d.card = (Card*)first; d.count = (int)n; return !*(BYTE*)(d.manager + 0x14);
}
static int RowAt(POINT p, int& i, bool near_) { // the card under the mouse, or the nearest one of the row at this height
    for (int k = 0; k < 16; ++k) { const Row& r = g_rows[k]; if (!r.line || !r.n || GetTickCount() - r.at > 300) continue; int best = -1; float far_ = 1e9f; for (int j = 0; j < r.n; ++j) { const float* b = r.t[j].box; if (p.y < b[1] - (near_ ? 40 : 0) || p.y >= b[3] + (near_ ? 40 : 0)) continue; const float m = (b[0] + b[2]) / 2 - p.x, off = m < 0 ? -m : m; if (!near_ && (p.x < b[0] || p.x >= b[2])) continue; if (off < far_) { far_ = off; best = j; } } if (best >= 0) { i = best; return k; } }
    return -1;
}
static bool ButtonDown();
static void DragStep() { // interface thread, with every picture of a row
    static bool was; const bool down = ButtonDown(); const bool pressed = down && !was; was = down; if (!down && !g_card.held) return;
    HWND w = GetForegroundWindow(); DWORD pid = 0; const DWORD tid = GetWindowThreadProcessId(w, &pid); POINT p; if (pid != GetCurrentProcessId() || !GetCursorPos(&p) || !ScreenToClient(w, &p)) { g_card = {}; return; } Deck d;
    if (pressed) { g_card = {}; int i = 0; const int k = RowAt(p, i, false); if (k >= 0 && g_rows[k].n > 1 && Editable(g_rows[k].line, d)) { g_card.held = true; g_card.row = k; g_card.line = g_rows[k].line; g_card.from = g_card.to = i; g_card.down = g_card.now = p; } return; }
    if (!g_card.held) return; if (g_rows[g_card.row].line != g_card.line) { g_card = {}; return; }
    g_card.now = p; const int dx = p.x - g_card.down.x, dy = p.y - g_card.down.y; if (dx * dx + dy * dy > 144) g_card.on = true; int i = 0; g_card.to = RowAt(p, i, true) == g_card.row ? i : g_card.from; if (down) return;
    const auto c = g_card; g_card = {}; if (!c.on || c.from == c.to || tid != GetCurrentThreadId()) return; g_drop_line = c.line; g_drop_from = c.from; g_drop_to = c.to; InterlockedExchange(&g_drop, 1); if (!g_drop_msg) g_drop_msg = RegisterWindowMessageW(L"WgrdDeckDrop"); PostThreadMessageW(tid, g_drop_msg, 0, 0);
}
static void DropCard() { // interface thread, between two pictures
    if (!InterlockedExchange(&g_drop, 0)) return; const Row* r = nullptr; for (const Row& q : g_rows) if (q.line == g_drop_line && GetTickCount() - q.at < 500) r = &q; DWORD vt = 0; Deck d; const int from = g_drop_from, to = g_drop_to;
    if (!r || !Rd(r->line, &vt, 4) || vt != LINE_SLOT - 8 || from >= r->n || to >= r->n || !Editable(r->line, d)) return;
    int place[16]; for (int i = 0; i < r->n; ++i) if ((place[i] = DeckAt(d, *r, i)) < 0) { Log("deck: the row does not fit the deck, nothing moved\r\n"); return; }
    const Card moved = d.card[place[from]]; const int by = from < to ? 1 : -1; for (int i = from; i != to; i += by) d.card[place[i]] = d.card[place[i + by]]; d.card[place[to]] = moved;
    ++*(DWORD*)(d.manager + 0x10); const DWORD o = Overview(r->line); Log("deck: card %d of the row now stands at %d%s\r\n", from + 1, to + 1, o ? ", in the overview" : ""); g_drop_line = 0; if (o) ((void (__fastcall*)(DWORD, void*, DWORD))0x12cf460u)(o, nullptr, 0); // the overview fills its rows again; the other screen watches the counter
}
static DWORD __fastcall LineDraw(DWORD self, void* edx, DWORD to) {
    const DWORD r = ((DWORD (__fastcall*)(DWORD, void*, DWORD))LINE_FN)(self, edx, to); Row* w = nullptr; for (auto& q : g_rows) if (q.line == self) w = &q; if (!w) for (auto& q : g_rows) if (!w && (!q.line || GetTickCount() - q.at > 2000)) w = &q; if (!w) return r;
    const DWORD *slot = *(const DWORD**)(self + 0x110), *unit = *(const DWORD**)(self + 0x138); const DWORD n = *(DWORD*)(self + 0x114); w->line = self; w->at = GetTickCount(); w->n = 0; if (!slot || !unit || n > 16 || *(DWORD*)(self + 0x13c) < n) return r;
    for (DWORD i = 0; i < n; ++i) { DWORD vt = 0; if (!slot[i] || !unit[i] || !(*(BYTE*)(slot[i] + 0x26) & 8) || !Rd(unit[i], &vt, 4) || vt != UNIT_VT) break; Tile& t = w->t[w->n++]; t.unit = unit[i]; memcpy(t.box, (const void*)(slot[i] + 0x14), 16); } // the cards stand first, then the free places
    static int said; if (w->n > 1 && ++said <= 3) Log("deck: a row with %d of %d places, first card %d,%d to %d,%d\r\n", w->n, (int)n, (int)w->t[0].box[0], (int)w->t[0].box[1], (int)w->t[0].box[2], (int)w->t[0].box[3]);
    DragStep(); if (!g_card.on || g_card.line != self || g_card.from >= w->n || g_card.to >= w->n) return r;
    const float *a = w->t[g_card.from].box, *b = w->t[g_card.to].box; Bar(to, a[0], a[1], a[2], a[3], 0xa0000000); const float x = g_card.from < g_card.to ? b[2] - 3 : b[0] - 3; if (g_card.from != g_card.to) Bar(to, x, b[1] - 3, x + 6, b[3] + 3, 0xff7fff75); // where it was, where it goes
    const float gx = a[0] + (g_card.now.x - g_card.down.x), gy = a[1] + (g_card.now.y - g_card.down.y), gw = a[2] - a[0], gh = a[3] - a[1]; Bar(to, gx, gy, gx + gw, gy + gh, 0x607fff75); Bar(to, gx, gy, gx + gw, gy + 2, 0xffffffff); Bar(to, gx, gy + gh - 2, gx + gw, gy + gh, 0xffffffff); Bar(to, gx, gy, gx + 2, gy + gh, 0xffffffff); Bar(to, gx + gw - 2, gy, gx + gw, gy + gh, 0xffffffff);
    return r;
}

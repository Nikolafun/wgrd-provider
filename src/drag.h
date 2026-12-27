// Part of loadouts.cpp: cards of the deck change their places with the mouse. A row of the deck (TUIWargame2ShowRoomDeckLine) keeps its cards at +0x124, their count at +0x128; a card knows its unit (+0xf0) and its place in
// the window (+0x14). The deck itself is one list, the rows show the cards of one kind in the order of that list. So a card that is pulled to another place moves in the list; the other cards of its row close up.
static const DWORD LINE_SLOT = 0x1a0c9ccu + 8, LINE_FN = 0x12d1d80u; struct Tile { DWORD unit; float box[4]; }; struct Row { DWORD line, at; int n; Tile t[16]; }; static Row g_rows[16];
static struct { bool held, on; int row, from, to; POINT down, now; } g_card;
static int DeckAt(const Deck& d, const Row& r, int i) { // the place in the deck of card i of this row, -1 when the two do not fit
    int found = -1, k = 0; const DWORD kind = r.n ? *(DWORD*)(r.t[0].unit + 0xa8) : 0; for (int c = 0; c < d.count; ++c) { if (*(DWORD*)(d.card[c].unit + 0xa8) != kind) continue; if (k >= r.n || r.t[k].unit != d.card[c].unit) return -1; if (k == i) found = c; ++k; } return k == r.n ? found : -1;
}
static bool Editable(Deck& d) { return ScreenAlive() && OpenDeck(d) && !*(BYTE*)(d.manager + 0x14); }
static int RowAt(POINT p, int& i, bool near_) { // the card under the mouse, or the nearest one of the row at this height
    for (int k = 0; k < 16; ++k) { const Row& r = g_rows[k]; if (!r.line || !r.n || GetTickCount() - r.at > 300) continue; int best = -1; float far_ = 1e9f; for (int j = 0; j < r.n; ++j) { const float* b = r.t[j].box; if (p.y < b[1] - (near_ ? 40 : 0) || p.y >= b[3] + (near_ ? 40 : 0)) continue; const float m = (b[0] + b[2]) / 2 - p.x, off = m < 0 ? -m : m; if (!near_ && (p.x < b[0] || p.x >= b[2])) continue; if (off < far_) { far_ = off; best = j; } } if (best >= 0) { i = best; return k; } }
    return -1;
}
static DWORD __fastcall LineDraw(DWORD self, void* edx, DWORD to) {
    const DWORD r = ((DWORD (__fastcall*)(DWORD, void*, DWORD))LINE_FN)(self, edx, to); Row* w = nullptr; for (auto& q : g_rows) if (q.line == self) w = &q; if (!w) for (auto& q : g_rows) if (!w && (!q.line || GetTickCount() - q.at > 2000)) w = &q; if (!w) return r;
    const DWORD* at = *(const DWORD**)(self + 0x124); const DWORD n = *(DWORD*)(self + 0x128); w->line = self; w->at = GetTickCount(); w->n = 0; if (!at || n > 16) return r;
    for (DWORD i = 0; i < n; ++i) { DWORD vt = 0, unit = 0; if (!at[i] || !(*(BYTE*)(at[i] + 0x26) & 8) || !Rd(at[i] + 0xf0, &unit, 4) || !unit || !Rd(unit, &vt, 4) || vt != UNIT_VT) continue; Tile& t = w->t[w->n++]; t.unit = unit; memcpy(t.box, (const void*)(at[i] + 0x14), 16); }
    static int said; if (w->n > 1 && ++said <= 3) Log("deck: a row with %d of %d places, first card %d,%d to %d,%d\r\n", w->n, (int)n, (int)w->t[0].box[0], (int)w->t[0].box[1], (int)w->t[0].box[2], (int)w->t[0].box[3]);
    if (!g_card.on || &g_rows[g_card.row] != w || g_card.from >= w->n || g_card.to >= w->n) return r;
    const float *a = w->t[g_card.from].box, *b = w->t[g_card.to].box; Bar(to, a[0], a[1], a[2], a[3], 0xa0000000); const float x = g_card.from < g_card.to ? b[2] + 2 : b[0] - 8; if (g_card.from != g_card.to) Bar(to, x, b[1] - 3, x + 6, b[3] + 3, 0xff7fff75); // where it was, where it goes
    const float gx = a[0] + (g_card.now.x - g_card.down.x), gy = a[1] + (g_card.now.y - g_card.down.y), gw = a[2] - a[0], gh = a[3] - a[1]; Bar(to, gx, gy, gx + gw, gy + gh, 0x607fff75); Bar(to, gx, gy, gx + gw, gy + 2, 0xffffffff); Bar(to, gx, gy + gh - 2, gx + gw, gy + gh, 0xffffffff); Bar(to, gx, gy, gx + 2, gy + gh, 0xffffffff); Bar(to, gx + gw - 2, gy, gx + gw, gy + gh, 0xffffffff);
    return r;
}
static void DragCard(const MSG& m) { // interface thread, every message of the mouse
    const POINT p = {(short)LOWORD(m.lParam), (short)HIWORD(m.lParam)}; Deck d;
    if (m.message == WM_LBUTTONDOWN) { g_card = {}; int i = 0; const int k = RowAt(p, i, false); if (k >= 0 && Editable(d) && g_rows[k].n > 1) { g_card.held = true; g_card.row = k; g_card.from = g_card.to = i; g_card.down = g_card.now = p; } return; }
    if (!g_card.held) return; if (m.message == WM_MOUSEMOVE) { if (!(m.wParam & MK_LBUTTON)) { g_card = {}; return; } g_card.now = p; const int dx = p.x - g_card.down.x, dy = p.y - g_card.down.y; if (dx * dx + dy * dy > 144) g_card.on = true; int i = 0; g_card.to = RowAt(p, i, true) == g_card.row ? i : g_card.from; return; }
    if (m.message != WM_LBUTTONUP) return; const auto c = g_card; g_card = {}; if (!c.on || c.from == c.to || !Editable(d)) return; const Row& r = g_rows[c.row]; if (c.from >= r.n || c.to >= r.n) return;
    const int first = DeckAt(d, r, c.from); if (first < 0) { Log("deck: the row does not fit the deck, nothing moved\r\n"); return; } const Card moved = d.card[first]; const int by = c.from < c.to ? 1 : -1; int at = first;
    for (int i = c.from + by; ; i += by) { const int next = DeckAt(d, r, i); if (next < 0) break; d.card[at] = d.card[next]; at = next; Tile& t = g_rows[c.row].t[i - by]; t.unit = d.card[at].unit; g_rows[c.row].t[i].unit = moved.unit; d.card[at] = moved; if (i == c.to) break; }
    ++*(DWORD*)(d.manager + 0x10); Log("deck: card %d of the row now stands at %d\r\n", c.from + 1, c.to + 1);
}

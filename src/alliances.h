// More alliances than the data can hold. The game's list of coalitions for deck codes has room for 31 names (five bits), and with one more the toolkit leaves out all of the mod's own. Our deck codes do not need a place in
// that list (see Pack in specs.cpp), so the alliances below exist only here: once the game has read its data, their names, their nations and their place among the coalitions of the side are put into the game's own lists,
// with the game's own functions. What an alliance costs and the flag the game asks for come from another one with the same numbers (like); the picture that is shown is its own (OwnFlag).
struct Extra { const char *code, *like; int points; WORD id, base; DWORD text[9], entry[2]; Rule rule; }; static Extra g_extra[] = {{"CHIURS", "URSRDA"}, {"YUGPOL", "YUGVAK"}, {"BOROTO", "RFAITA", -10}, {"YUGFIN", "YUGVAK"}, {"YUGROM", "YUGVAK"}, {"YUGBUL", "YUGVAK"}, {"ROMBUL", "YUGVAK"}}; // points: activation points of its own (0: the same as the other one)
struct Words { DWORD room, x; WORD* at; DWORD n; }; // the game's list of names
static const DWORD NATIONS_OF = 0x203bfec, INSERT_FN = 0xbbd3b0u, GROW_FN = 0x1092f00u, ROOM_FN = 0x51f320u, NAME_ID_FN = 0x4e8ba0u, FIND_FN = 0x5abcd0u, FIND_AT = 0xbea9fdu, TOLD_FN = 0xbec4e0u, TOLD_AT = 0x118aac7u;
static bool In(const Words* l, WORD w) { for (DWORD i = 0; i < l->n; ++i) if (l->at[i] == w) return true; return false; }
// The game frees these lists when it closes, and it does so with another memory than the one ROOM_FN takes from: that crashed. So each list gets its own memory and numbers back before that (AlliancesBack).
struct Was { Words* list; Words old; }; static Was g_was[48]; static int g_was_n;
static bool Keep(Words* l) { for (int i = 0; i < g_was_n; ++i) if (g_was[i].list == l) return true; if (g_was_n == 48) return false; g_was[g_was_n].list = l; g_was[g_was_n++].old = *l; return true; }
static void AlliancesBack() { if (!g_was_n) return; for (int i = 0; i < g_was_n; ++i) { DWORD v; if (Rd((DWORD)g_was[i].list, &v, 4)) *g_was[i].list = g_was[i].old; } Log("alliances: %d lists as they were\r\n", g_was_n); g_was_n = 0; }
static bool Push(Words* l, WORD w) { if (In(l, w)) return true; if (l->room <= l->n) { if (!Keep(l)) return false; WORD* const b = ((WORD* (__fastcall*)(Words*, void*, DWORD))ROOM_FN)(l, nullptr, l->n + 8); if (!b) return false; if (l->n) memcpy(b, l->at, l->n * 2); l->at = b; l->room = l->n + 8; } /* the old memory stays: lists that come from the data are not the heap's, and giving them back (as the game's own growing does) crashed */ l->at[l->n++] = w; return true; }
static WORD LikeOf(WORD c) { for (const Extra& e : g_extra) if (c && e.id == c) return e.base; return c; }
static DWORD HashOf(DWORD k) { DWORD x = (k << 4) + (k ^ 0xdeadbeef); x = (x ^ x >> 10) * 0x81; return x ^ x >> 13; }
static DWORD OwnRule(WORD c, DWORD rule) { for (Extra& e : g_extra) if (c && e.id == c && e.points && rule) { e.rule = *(const Rule*)rule; e.rule.points = e.points; return (DWORD)&e.rule; } return rule; }
static DWORD __fastcall FindRule(DWORD map, void*, const WORD* key, DWORD hash, DWORD* out) {
    typedef DWORD (__fastcall* Fn)(DWORD, void*, const WORD*, DWORD, DWORD*); const WORD c = *key, k = LikeOf(c); if (k == c) return ((Fn)FIND_FN)(map, nullptr, key, hash, out);
    const DWORD r = ((Fn)FIND_FN)(map, nullptr, &k, HashOf(k), out); if (*out) for (Extra& e : g_extra) if (e.id == c && e.points) { e.entry[0] = c; e.entry[1] = OwnRule(c, At(*out + 4)); *out = (DWORD)e.entry; } return r;
}
static DWORD __fastcall ToldRule(DWORD rules, void*, DWORD c) { return OwnRule((WORD)c, ((DWORD (__fastcall*)(DWORD, void*, DWORD))TOLD_FN)(rules, nullptr, LikeOf((WORD)c))); }
static bool g_more;
static bool NewName(Extra& e, WORD like) { // a name is a counted text; a copy of the other alliance's with our letters, never given back
    if (e.id) return true; const char* t = UNION(&like); if (!t || lstrlenA(t) != 6 || lstrlenA(e.code) != 6) return false; const DWORD o = (DWORD)t - 12; if (!Rd(o, e.text, 36) || e.text[7] != 6 || e.text[8] != 15) return false;
    e.text[0] = 0x10000000; e.text[2] = 0; memcpy(e.text + 3, e.code, 7); DWORD text = (DWORD)e.text; WORD id = 0; ((WORD* (__fastcall*)(WORD*, void*, DWORD*))NAME_ID_FN)(&id, nullptr, &text); const char* now = id ? UNION(&id) : nullptr;
    if (!now || strcmp(now, e.code)) return false; e.id = id; return true;
}
static void MoreAlliances() { // asked before every use of the lists; does something only once, or again when the game has read its data anew
    static volatile LONG busy; if (!g_more || !g_rows) return; const DWORD o = At(NATIONS_OF); if (!o) return; Words* const all = (Words*)(o + 0x20); bool there = true; for (const Extra& e : g_extra) if (!e.id || !In(all, e.id)) there = false; if (there || InterlockedExchange(&busy, 1)) return;
    for (Extra& e : g_extra) {
        const int at = AllianceAt(e.code); WORD like = 0; for (DWORD i = 0; i < all->n; ++i) { const char* u = UNION(all->at + i); if (u && !strcmp(u, e.like)) like = all->at[i]; } if (at < 0 || !like) continue; const Ally& a = ALLIES[at];
        const DWORD side = a.side; const DWORD row = COUNTRIES(o + 0x44, nullptr, &side); Words* const mine = (Words*)COUNTRIES(o + 0x4c, nullptr, &side); WORD who[4]; int n = 0; for (DWORD i = 0; i < At(row + 0xc) && n < 4; ++i) { const WORD* c = (const WORD*)At(row + 8) + i; if (Member(a, CODE(c))) who[n++] = *c; }
        int want = 1; for (const char* m = a.members; *m; ++m) want += *m == ' '; if (n != want || !NewName(e, like)) { Log("alliances: %s left out, %d nations\r\n", e.code, n); g_more = false; break; } e.base = like;
        DWORD place = 0; const bool fresh = ((bool (__fastcall*)(DWORD, void*, const WORD*, DWORD*))INSERT_FN)(o + 0x54, nullptr, &e.id, &place); if (!place) { g_more = false; break; }
        if (fresh) { memset((void*)place, 0, 20); *(WORD*)place = e.id; } bool ok = true; for (int i = 0; i < n; ++i) ok = ok && Push((Words*)(place + 4), who[i]);
        ok = ok && Push(mine, e.id) && Push(all, e.id); Log("alliances: %s %s, %d coalitions now, %d on its side\r\n", e.code, ok ? "added" : "NOT added", (int)all->n, (int)mine->n); if (!ok) { g_more = false; break; }
    }
    InterlockedExchange(&busy, 0);
}
static WORD ExtraId(const char* code) { for (const Extra& e : g_extra) if (!strcmp(e.code, code)) return e.id; return 0; }
static void AlliancesStart() { BYTE b[5]; bool ok = true; const DWORD C[][2] = {{FIND_AT, FIND_FN}, {TOLD_AT, TOLD_FN}, {0xbbd403u, 0xbba7d0u}, {0x4e8ba7u, 0x4db180u}, {0x132ca76u, GROW_FN}}; for (auto& c : C) if (!Rd(c[0], b, 5) || b[0] != 0xe8 || c[0] + 5 + *(DWORD*)(b + 1) != c[1]) ok = false; g_more = ok && SwapCall(FIND_AT, FIND_FN, (void*)&FindRule) && SwapCall(TOLD_AT, TOLD_FN, (void*)&ToldRule); Log("more alliances %s\r\n", g_more ? "on" : "off: unexpected game version"); }

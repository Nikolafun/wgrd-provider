#include "common.h"
// Deck specs in pairs, for example Motorized + Mechanized, or Motorized twice. Every pair is a deck type of its own, made with the
// toolkit (Decks, Deck types), and the game itself applies its points, discounts and veterancy. The mod's data tells this file which two
// specs a pair consists of (TDeckSpecDescriptor, TDeckPairDescriptor). This file lets units of both specs in, offers UNSPEC / SPECCED
// and two spec lists when a deck is created, shows both icons, and writes pairs into deck codes: a code has room for seven deck types
// only, so it gets the first spec as type and stands for the second one with the category (the former era). Without data nothing changes.
namespace specs {
typedef unsigned long long Token;
static SpecRow P[SPECS_MOST]; static PairRow Q[PAIRS_MOST]; static int g_rows, g_pairs, g_singles;
static Token T(const DWORD* two) { return two[0] | (Token)two[1] << 32; }
static const Token NAVY = 0x000038D95E7524DAull; // the naval deck type: its rules hold the icon and the points of decks without a spec

// functions of the game; the ones that work on an object take it in ecx
typedef Token* (__fastcall* NameFn)(Token* out, void*, const char* text);          static const NameFn NAME = (NameFn)0x4f7420;
struct Text { DWORD at[4]; };
typedef Text* (__fastcall* TextFn)(Text* out, void*, Token dictionary, Token key); static const TextFn TEXT_OF = (TextFn)0x731110;
typedef Text* (__fastcall* EmptyFn)(Text* out);                                    static const EmptyFn TEXT_NONE = (EmptyFn)0x731260;
typedef void (__fastcall* FreeFn)(Text* text);                                     static const FreeFn TEXT_FREE = (FreeFn)0x732230;
typedef void (__fastcall* ShowFn)(DWORD field, void*, Text* text);                 static const ShowFn SHOW = (ShowFn)0x117e090;
typedef DWORD (__fastcall* ChosenFn)(DWORD list);                                  static const ChosenFn CHOSEN = (ChosenFn)0x1198b30;
typedef void (__fastcall* ClearFn)(DWORD list);                                    static const ClearFn CLEAR = (ClearFn)0x11987a0;
typedef void (__fastcall* AddFn)(DWORD list, void*, DWORD id, Text* text);         static const AddFn ADD = (AddFn)0x1196ea0;
typedef void (__fastcall* PickFn)(DWORD list, void*, DWORD place);                 static const PickFn PICK = (PickFn)0x1199010; // tells nobody
typedef void (__fastcall* LockFn)(DWORD list, void*, DWORD locked);                static const LockFn LOCK = (LockFn)0x1198cc0;
typedef void (__fastcall* HearFn)(DWORD list, void*, void* listener);              static const HearFn HEAR = (HearFn)0x117dc70;
typedef void* (__cdecl* NewFn)(DWORD, DWORD bytes, DWORD, DWORD pool);             static const NewFn NEW = (NewFn)0x528c00;
typedef DWORD (__fastcall* ListFn)(void* memory, void*, DWORD, DWORD, DWORD style, DWORD owner); static const ListFn LIST = (ListFn)0x1192ab0;
typedef DWORD (__fastcall* FrameFn)(DWORD frame);                                  static const FrameFn FRAME = (FrameFn)0x5cb300;
typedef void (__fastcall* PutFn)(DWORD row, void*, DWORD child);                   static const PutFn PUT = (PutFn)0x10cb4c0;
typedef DWORD (__fastcall* CountryFn)(DWORD map, void*, const DWORD* side);        static const CountryFn COUNTRIES = (CountryFn)0xbe1e90;
typedef const char* (__fastcall* CodeFn)(const WORD* country);                     static const CodeFn CODE = (CodeFn)0x520310, UNION = (CodeFn)0x520350; // the short name of a nation, of a coalition: two tables with their own numbers
typedef bool (__fastcall* HasFn)(DWORD list, void*, const Token* token);           static const HasFn HAS = (HasFn)0xbe1db0;
typedef DWORD (__fastcall* EntryFn)(DWORD rules, void*, Token type);               static const EntryFn ENTRY = (EntryFn)0xbec550;
typedef void (__fastcall* SetFn)(Text* to, void*, const Text* from);               static const SetFn SET = (SetFn)0x7329f0;
typedef void (__cdecl* TellFn)(DWORD rule, Text* good, Text* bad);                 static const TellFn TELL = (TellFn)0x118a2a0;
typedef void (__cdecl* AboutFn)(Token type, Text* good, Text* bad);                static const AboutFn ABOUT = (AboutFn)0x118ab90;
typedef void (__fastcall* ApplyFn)(DWORD deck, void*, DWORD rule, DWORD costs);    static const ApplyFn APPLY = (ApplyFn)0xbe40d0;
typedef bool (__cdecl* NoneFn)(const Token* type);                                 static const NoneFn NONE = (NoneFn)0xbeaf00, NO_ERA = (NoneFn)0xbeaea0;
typedef void (__fastcall* WindowFn)(DWORD window);                                 static const WindowFn REFILL = (WindowFn)0x123e7d0;
typedef DWORD (__fastcall* DeckFn)(DWORD out, void*, DWORD name, DWORD side, DWORD spec); static const DeckFn DECK = (DeckFn)0xbe2e20;
typedef void (__fastcall* ClickFn)(DWORD self, void*, DWORD button, DWORD);        static const ClickFn CLICK = (ClickFn)0x1239700;
typedef void (__fastcall* ScriptFn)(DWORD field, void*, DWORD script);              static const ScriptFn SCRIPT = (ScriptFn)0x10e62d0; // colors and icons in a text field
typedef void (__fastcall* LayFn)(DWORD box, void*, DWORD);                         static const LayFn LAY_OUT = (LayFn)0x10c11a0;
typedef void (__fastcall* AllowFn)(DWORD button, void*, DWORD allowed);            static const AllowFn ALLOW = (AllowFn)0x1169360;
static DWORD& At(DWORD a) { return *(DWORD*)a; }

static Token Name(const char* s) { Token t; NAME(&t, nullptr, s); return t; }
static void Show(DWORD field, Token key) { if (!field) return; Text t; if (key) TEXT_OF(&t, nullptr, *(Token*)0x20133f8, key); else TEXT_NONE(&t); SHOW(field, nullptr, &t); TEXT_FREE(&t); }
static void Add(DWORD list, DWORD id, Token key) { Text t; TEXT_OF(&t, nullptr, *(Token*)0x20133f8, key); ADD(list, nullptr, id, &t); TEXT_FREE(&t); }
static Token Label(Token type) { return type | 1ull << 60; } // text key the mod provides: the spec's name with its points

// What a deck consists of. The game keeps nation, type and category together, in this order.
struct Choice { WORD country, coalition; DWORD x; Token type, era; };
// The nations with specs. They share the two lists of the USA (0) and the USSR (1); only the USA has the Marines (place 2 of list 0).
static const char* const NATIONS[2][16] = {{"US", "UK", "FR", "RFA", "CAN", "DAN", "SWE", "NOR", "ANZ", "JAP", "ROK", "HOL", "ISR", "SA", "ITA"}, {"URSS", "RDA", "POL", "FIN", "YUG", "TCH", "CHI", "NK"}};
// The alliances: side, members in any order, the game's code. The first seven have menus of their own (loadouts.cpp), their numbers stay. The place in this list is part of a deck code: only add at the end.
struct Ally { int side; const char *members, *coalition; }; static const Ally ALLIES[] = {{0, "US CAN", "NORAD"}, {1, "URSS NK", "URSNK"}, {0, "RFA CAN", "RFACAN"}, {1, "URSS RDA", "URSRDA"}, {0, "US ROK", "USROK"}, {1, "RDA POL", "RDAPOL"}, {1, "URSS POL", "URSPOL"}, {0, "FR RFA", "EURO"}, {0, "HOL RFA", "NLGR"}, {0, "RFA DAN", "LAND"}, {0, "JAP ROK", "BLUEDRAG"}, {1, "CHI NK", "REDDRAG"}, {1, "FIN POL", "FINPOL"}, {1, "YUG TCH", "YUGVAK"}, {0, "UK CAN ANZ", "CMW"}, {0, "DAN SWE NOR", "SCAND"}, {1, "RDA POL TCH", "NSWP"}, {0, "US ANZ", "USANZ"}, {0, "US RFA", "USRFA"}, {0, "FR ITA", "LATIN"}, {0, "RFA SWE", "HANSA"}, {0, "ROK JAP ANZ", "PACIFIC"}, {0, "ISR SA", "VELA"}, {0, "UK FR", "UKFR"}, {0, "UK RFA", "UKRFA"}, {0, "UK NOR", "UKNOR"}, {0, "UK HOL", "UKHOL"}, {0, "RFA ITA", "RFAITA"}, {1, "RDA TCH", "RDATCH"}, {1, "POL TCH", "POLTCH"}};
static const int ALLIED = sizeof ALLIES / sizeof *ALLIES, WITH_MENUS = 7;
static bool Member(const Ally& a, const char* code) { const size_t n = code ? strlen(code) : 0; if (n) for (const char* m = a.members; m && *m;) { const char* e = strchr(m, ' '); const size_t k = e ? (size_t)(e - m) : strlen(m); if (k == n && !memcmp(m, code, n)) return true; m = e ? e + 1 : nullptr; } return false; }
static const char* Partner(const Ally& a, const char* code) { // the other nation of a pair; an alliance of three goes by its own name
    const char* e = strchr(a.members, ' '); if (!e || strchr(e + 1, ' ')) return a.coalition; static char first[8]; const size_t n = e - a.members; if (n > 7) return a.coalition; memcpy(first, a.members, n); first[n] = 0; return code && !strcmp(first, code) ? e + 1 : first; }
static int AllianceAt(const char* s) { for (int i = 0; s && i < ALLIED; ++i) if (!strcmp(s, ALLIES[i].coalition)) return i; return -1; }
static int SideOf(const char* s) { if (!s) return -1; for (int f = 0; f < 2; ++f) for (const char* n : NATIONS[f]) if (n && !strcmp(s, n)) return f; const int i = AllianceAt(s); return i < 0 ? -1 : ALLIES[i].side; }
// A deck of a coalition has no country.
static int Joint(const Choice* c) { return c->coalition ? SideOf(UNION(&c->coalition)) : -1; }
static int Side(const Choice* c) { const int j = Joint(c); return j >= 0 ? j : c->country ? SideOf(CODE(&c->country)) : -1; }
static const int PLACES = 6;
static const SpecRow* Find(int side, int place) { for (int i = 0; i < g_rows; ++i) if ((int)P[i].side == side && (int)P[i].place == place) return P + i; return nullptr; }
static const PairRow* PairOf(int side, int x, int y) { for (int i = 0; i < g_pairs; ++i) if ((int)Q[i].side == side && (((int)Q[i].first == x && (int)Q[i].second == y) || ((int)Q[i].first == y && (int)Q[i].second == x))) return Q + i; return nullptr; }
static const PairRow* PairOf(const Choice* c) { const int s = Side(c); for (int i = 0; s >= 0 && i < g_pairs; ++i) if ((int)Q[i].side == s && T(Q[i].type) == c->type) return Q + i; return nullptr; } // both sides may use the same deck type
static const SpecRow* First(const Choice* c) { const PairRow* q = PairOf(c); return q ? Find((int)q->side, (int)q->first) : nullptr; }
static const SpecRow* Second(const Choice* c) { const PairRow* q = PairOf(c); return q ? Find((int)q->side, (int)q->second) : nullptr; }

static Token All() { static Token t; if (!t) t = Name("DC_ALL_NB"); return t; }
static bool Unspec(const Token* type) { return NONE(type) || *type == All(); } // the game writes "nothing chosen" in two ways

// Units: a deck takes the units of both specs. A deck without specs takes all but those that carry the deck type DPONLY ("Specced only") of the mod.
static bool __cdecl Ask(const Token* type) { return g_rows ? false : NONE(type); } // the game skips the question for a deck without a spec; ours must be asked
static bool __fastcall Has(DWORD list, void*, const Token* type) {
    const Choice* c = (const Choice*)((const BYTE*)type - 8); if (g_rows && Unspec(type)) { static Token only; if (!only) only = Name("DPONLY"); return Side(c) < 0 || !HAS(list, nullptr, &only); } // "specced only" units stay out
    const SpecRow* a = g_rows ? First(c) : nullptr; if (!a) return HAS(list, nullptr, type);
    Token u = T(a->units); if (HAS(list, nullptr, &u)) return true;
    const SpecRow* b = Second(c); if (!b) return false; u = T(b->units); return HAS(list, nullptr, &u);
}

// The deck screen keeps its own table of allowed specs and ticks the deck's type in it. eax = entry of the table, esi = the deck's type.
static bool __cdecl NoType(const Token* type) { return g_rows ? Unspec(type) : NONE(type); }
static bool __cdecl NoEra(const Token* era) { return NO_ERA(era) || (g_rows && *era == All()); }
extern "C" bool __cdecl SpecTick(const Token* entry, const Token* type) {
    const Choice* c = (const Choice*)((const BYTE*)type - 8); const SpecRow* a = g_rows ? First(c) : nullptr; if (!a) return *entry == *type;
    const SpecRow* b = Second(c); return *entry == T(a->units) || (b && *entry == T(b->units));
}
__attribute__((naked)) static void TickStub() { __asm__("pushal\n pushl %esi\n pushl %eax\n call _SpecTick\n addl $8, %esp\n movb %al, 20(%esp)\n popal\n ret"); }
static bool Ticks() {
    static const DWORD AT = 0x12c2914u; static const BYTE want[20] = {0x8b,0x10,0x3b,0x16,0x75,0x0c,0x8b,0x50,0x04,0x3b,0x56,0x04,0x75,0x04,0xb2,0x01,0xeb,0x02,0x32,0xd2};
    BYTE cur[20], put[20]; DWORD old; if (!Rd(AT, cur, 20) || memcmp(cur, want, 20) || !VirtualProtect((void*)AT, 20, PAGE_EXECUTE_READWRITE, &old)) return false;
    memset(put, 0x90, 20); put[0] = 0xe8; *(DWORD*)(put + 1) = (DWORD)&TickStub - (AT + 5);
    memcpy((void*)AT, put, 20); VirtualProtect((void*)AT, 20, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)AT, 20); return true;
}

// Bonuses. A rule of the game: icon, then lists of (unit category, number), then activation points.
struct Pairs { DWORD count; int* at; int n() const { return (int)(count & 0x7ffffff); } };
struct Rule { DWORD head[3], icon; Pairs cost, slots, veteran, stock; int points; DWORD naval; };
static const Rule* RuleOf(Token type) { DWORD rules = At(0x203c574); return rules ? (const Rule*)ENTRY(rules, nullptr, type) : nullptr; }
static void __fastcall Country(DWORD deck, void*, DWORD rule, DWORD costs) { // the nation's bonus, for every deck
    APPLY(deck, nullptr, rule, costs); const Choice* c = (const Choice*)(deck + 8); if (!g_rows || !Unspec(&c->type) || Side(c) < 0) return;
    const Rule* r = RuleOf(NAVY); if (r) { Rule u; memset(&u, 0, sizeof u); u.points = r->points; APPLY(deck, nullptr, (DWORD)&u, costs); }
}
// Tanks with motorized or airborne infantry: the last three infantry slots cost two points each. The deck holds a list of (category, .., prices, number of prices).
static bool TankInfantry(const Choice* c) {
    static const Token TANKS = 63391019156953ull, MOTOR = 976660035166ull, AIR = 62506242979595ull; // the specs' own deck types
    const SpecRow *a = First(c), *b = Second(c); if (!a || !b) return false; Token x = T(a->type), y = T(b->type); if (y != TANKS) { const Token z = x; x = y; y = z; }
    return y == TANKS && (x == MOTOR || x == AIR);
}
static void __fastcall OfType(DWORD deck, void*, DWORD rule, DWORD costs) { // a pair's own numbers from the toolkit
    const Choice* c = (const Choice*)(deck + 8); if (g_rows && Unspec(&c->type)) return;
    const bool open = !*(const BYTE*)(deck + 0x5c); APPLY(deck, nullptr, rule, costs); if (!open || !g_rows || !TankInfantry(c)) return;
    struct Prices { DWORD category, x[2]; int* at; int n; }; Prices* e = (Prices*)At(deck + 0x44);
    for (DWORD i = At(deck + 0x40) & 0x7ffffff; i--; ++e) if (e->category == 6 && e->at && e->n >= 3) for (int k = e->n - 3; k < e->n; ++k) e->at[k] = 2;
}
static void __fastcall OfEra(DWORD deck, void*, DWORD rule, DWORD costs) { if (!g_rows) APPLY(deck, nullptr, rule, costs); } // there are no eras

// Icons of a deck and their texts.
static bool __cdecl None(const Token* type) { return g_rows ? false : NONE(type); }
static DWORD __fastcall Entry(DWORD rules, void*, Token type) { DWORD e = ENTRY(rules, nullptr, type); return e || !g_rows ? e : ENTRY(rules, nullptr, NAVY); }
static void __cdecl About(Token type, Text* good, Text* bad) {
    if (!g_rows || !Unspec(&type)) { ABOUT(type, good, bad); return; }
    Text t; TEXT_OF(&t, nullptr, *(Token*)0x20133f8, Name("DS_FREE")); SET(good, nullptr, &t); TEXT_FREE(&t);
}
static Token g_shown, g_pair; // the second spec of the deck whose icon is being made, and the pair (interface thread)
static bool __cdecl NoSecond(const Token* era) {
    g_shown = 0; if (!g_rows) return NO_ERA(era);
    const SpecRow* b = Second((const Choice*)((const BYTE*)era - 16)); if (!b) return true; g_shown = T(b->type); g_pair = ((const Choice*)((const BYTE*)era - 16))->type; return false;
}
static const DWORD ERA_FN = 0xbec430u;
static DWORD __fastcall SecondEntry(DWORD rules, void*, Token era) { return g_shown ? ENTRY(rules, nullptr, g_shown) : ((EntryFn)ERA_FN)(rules, nullptr, era); }
static Text* __fastcall SecondName(Text* out, void*, Token dictionary, Token key) { return TEXT_OF(out, nullptr, dictionary, g_shown ? g_pair : key); }
static void __cdecl SecondAbout(Token era, Text* good, Text* bad) { if (g_shown) ABOUT(g_pair, good, bad); else ((AboutFn)0x118a880)(era, good, bad); }

// The window. What the player picked lives here; the game rebuilds its lists after every change and we write ours over them.
// Coalitions are made here: a big nation in the first list, its partner in the second one. Which pairs there are is decided by hand, one line each.
static DWORD g_partner, g_panel, g_ally, g_nation; // the second list, or the panel with the flags instead of it; picked partner (place in ALLIES + 1); the nation it was picked for
static int g_settle; static DWORD g_window, g_second, g_mode, g_pick[2], g_side; static bool g_marines; // pick: 0 nothing yet, else place of the spec + 1
static const PairRow* Chosen() { return g_mode && g_pick[0] && g_pick[1] ? PairOf((int)g_side, (int)g_pick[0] - 1, (int)g_pick[1] - 1) : nullptr; }
struct Listener { void** table; DWORD which; };
static void __fastcall Gone(Listener*, void*, DWORD) {}
static void __fastcall Picked(Listener* l, void*, DWORD, DWORD, DWORD id) {
    if (!g_window) return; if (l->which == 3) g_ally = id; else if (l->which) g_pick[l->which - 1] = id; else g_mode = id; *(BYTE*)(g_window + 0xf8) = 1;
}
static void* g_table[2] = {(void*)&Gone, (void*)&Picked}; static Listener g_listen[4] = {{g_table, 0}, {g_table, 1}, {g_table, 2}, {g_table, 3}};

// The nation list without "All". Returns true when the chosen nation changed.
static bool Nations(DWORD w, DWORD want) { // want: what was chosen before the game made its list again; it forgets coalitions
    DWORD list = At(w + 0xbc), n = At(list + 0x220), data = At(list + 0x21c), id[256]; int k = 0; bool all = false;
    for (DWORD i = 0; i < n && k < 256; ++i) { DWORD v = At(data + i * 0x38); if (v) id[k++] = v; else all = true; }
    static int told; if (++told <= 12) { Log("specs: side %d, the game lists %d nations%s:", (int)g_side, k, all ? " and all" : ""); for (int i = 0; i < k; ++i) Log(" %d", (int)id[i]); Log(", chosen %d, before %d\r\n", (int)CHOSEN(list), (int)want); }
    if (!n || !all) return false;
    DWORD row = COUNTRIES(At(0x203bfec) + 0x44, nullptr, &g_side), count = At(row + 0xc), code = At(row + 8);
    const DWORD more = COUNTRIES(At(0x203bfec) + 0x4c, nullptr, &g_side), others = At(more + 0xc); if (!count || count + others > 256) return false; k = 0; for (DWORD i = 1; i <= count + (g_partner || g_panel ? 0 : others); ++i) id[k++] = i; // countries first; coalitions only when there is no list for the partner
    DWORD now = want ? want : CHOSEN(list); int at = 0; for (int i = 0; i < k; ++i) if (id[i] == now) at = i;
    CLEAR(list); for (int i = 0; i < k; ++i) Add(list, id[i], Name(id[i] > count ? UNION((const WORD*)At(more + 8) + id[i] - 1 - count) : CODE((const WORD*)code + id[i] - 1)));
    static int said; if (++said <= 6) for (int i = 0; i < k; ++i) Log("specs: side %d offers %s\r\n", (int)g_side, id[i] > count ? UNION((const WORD*)At(more + 8) + id[i] - 1 - count) : CODE((const WORD*)code + id[i] - 1));
    PICK(list, nullptr, at); LOCK(list, nullptr, k == 1); At(w + 0xcc) = id[at]; return id[at] != now;
}
static const char* CountryCode(DWORD id) { const DWORD row = COUNTRIES(At(0x203bfec) + 0x44, nullptr, &g_side); return id && id <= At(row + 0xc) ? CODE((const WORD*)At(row + 8) + id - 1) : nullptr; }
// The game asks the nation list for a number: countries from 1 on, behind them the coalitions of this side.
static DWORD __fastcall NationId(DWORD list) {
    const DWORD id = CHOSEN(list); if (!g_window || list != At(g_window + 0xbc) || !g_ally || g_ally > (DWORD)ALLIED) return id;
    const Ally& a = ALLIES[g_ally - 1]; if (!Member(a, CountryCode(id))) return id;
    const DWORD count = At(COUNTRIES(At(0x203bfec) + 0x44, nullptr, &g_side) + 0xc), more = COUNTRIES(At(0x203bfec) + 0x4c, nullptr, &g_side), n = At(more + 0xc);
    for (DWORD i = 0; i < n && i < 256; ++i) { const char* u = UNION((const WORD*)At(more + 8) + i); if (u && !strcmp(u, a.coalition)) return count + 1 + i; }
    static int said; if (++said <= 5) Log("specs: no coalition %s in this mod\r\n", a.coalition); return id;
}
static void Partners(DWORD w) { // the second list of the nation row
    const DWORD id = CHOSEN(At(w + 0xbc)); if (id != g_nation) { if (g_nation) g_ally = 0; g_nation = id; } const char* code = CountryCode(id); if (!g_partner) return;
    CLEAR(g_partner); int place = 1, at = 0; bool any = false; for (const Ally& a : ALLIES) if (Member(a, code)) any = true; Add(g_partner, 0, Name(any ? "DS_ALLY" : "DS_ALONE"));
    for (DWORD i = 0; i < (DWORD)ALLIED; ++i) if (Member(ALLIES[i], code)) { if (g_ally == i + 1) at = place; Add(g_partner, i + 1, Name(Partner(ALLIES[i], code))); ++place; }
    if (!at) g_ally = 0; PICK(g_partner, nullptr, at); LOCK(g_partner, nullptr, !any); HEAR(g_partner, nullptr, g_listen + 3);
}
// The panel with the flags. It is a container of the mod's own interface data (400 x 150, position 901.25, 77.5), so the game draws it; one more of it is made with the game's own
// function for the nation row. It has two big places, nation and partner, and turns into a grid while the player chooses: 7 x 3 cells for the first side, 5 x 2 for the second. A nation has the same cell
// as nation and as partner. Pieces, in this order: background; the nations at the first place (FLAGS 0 to 22); plus; nations and alliances of three at the second place (FLAGS 0 to 26); the same in the
// grid, with the two cells "no partner" behind the nations; the light on a place under the mouse: first, second, the cells of each side.
static const char* const FLAGS[27] = {"US", "UK", "FR", "RFA", "CAN", "DAN", "SWE", "NOR", "ANZ", "JAP", "ROK", "HOL", "ISR", "SA", "ITA", "URSS", "RDA", "POL", "FIN", "YUG", "TCH", "CHI", "NK", "CMW", "SCAND", "PACIFIC", "NSWP"};
static const int NATO = 15, LANDS = 23, ALLFLAGS = 27, FIRST = 1, PLUS = FIRST + LANDS, SECOND = PLUS + 1, CHOICE = SECOND + ALLFLAGS, ALONE = CHOICE + LANDS, THREES = ALONE + 2, LIGHT = THREES + ALLFLAGS - LANDS, LIGHTS = LIGHT + 2, FLAG_PIECES = LIGHTS + 21 + 10;
static const DWORD BOX_CLASS = 0x19e9234u, MAKE_FN = 0x10bed00u;
static DWORD g_plan, g_plan_kind; static int g_open, g_press = -1; static DWORD g_press_at, g_press_side; static bool g_down; static float g_left, g_top, g_unit; // open: 0 the two places, 1 choosing the nation, 2 the partner
static int FlagAt(const char* code) { for (int i = 0; code && i < ALLFLAGS; ++i) if (!strcmp(code, FLAGS[i])) return i; return -1; }
static DWORD IdOf(const char* code) { for (DWORD i = 1; i < 32; ++i) { const char* c = CountryCode(i); if (!c) return 0; if (!strcmp(c, code)) return i; } return 0; }
static bool Allied(const char* code) { for (const Ally& a : ALLIES) if (Member(a, code)) return true; return false; }
static int InCell(int cell) { // what lies in a cell of the grid: place in FLAGS, -1 no partner, -2 nothing
    if (g_side == 0) return cell < 15 ? cell : cell == 15 ? -1 : cell < 19 ? LANDS + cell - 16 : -2; return cell < 8 ? NATO + cell : cell == 8 ? -1 : cell == 9 ? ALLFLAGS - 1 : -2;
}
static int AllyWith(const char* code, int flag) { for (int i = 0; code && flag >= 0 && i < ALLIED; ++i) if (Member(ALLIES[i], code) && !strcmp(Partner(ALLIES[i], code), FLAGS[flag])) return i + 1; return 0; } // place in ALLIES + 1, in whatever order the two were picked
static int PlaceAt(double x, double y) { // 0, 1: the big places; from 2 on: the cells; -1: none
    if (y < 0 || y >= 150) return -1; if (!g_open) return x >= 3 && x < 193 ? 0 : x >= 207 && x < 397 ? 1 : -1; if (g_side) return x >= 0 && x < 400 ? 2 + (int)(y / 75) * 5 + (int)(x / 80) : -1; return x >= 1 && x < 400 ? 2 + (int)(y / 50) * 7 + (int)((x - 1) / 57) : -1;
}
static bool Offered(int place, const char* code) { // can this place be pressed now?
    if (place == 0) return true; if (place == 1) return Allied(code); if (g_side > 1) return false; const int f = InCell(place - 2); if (g_open == 1) return f >= 0 && f < LANDS && IdOf(FLAGS[f]) != 0; return f == -1 || AllyWith(code, f) != 0;
}
static void Flags(DWORD o) { // with every picture of the window
    static DWORD kid[FLAG_PIECES + 1]; int n = 0; for (DWORD c = At(o + 0x58); c && c != o + 0x54 && n <= FLAG_PIECES; c = At(c + 4)) kid[n++] = c - 8;
    static bool said; if (!said) { said = true; Log("specs: flags drawn, %d pieces of %d\r\n", n, FLAG_PIECES); } if (n != FLAG_PIECES) return; // the pictures of another version of the mod
    const DWORD back = kid[n - 1]; if ((*(BYTE*)(o + 0x26) & 8) && (*(BYTE*)(back + 0x26) & 8)) { const float* b = (const float*)(back + 0x14); const float u = (b[2] - b[0]) / 400; if (u > 0.2f && u < 6) { g_left = b[0]; g_top = b[1]; g_unit = u; } }
    const char* code = CountryCode(CHOSEN(At(g_window + 0xbc))); const int now = FlagAt(code); int over = -1; bool inside = false;
    HWND h = GetForegroundWindow(); DWORD pid = 0; POINT p; GetWindowThreadProcessId(h, &pid);
    if (g_unit > 0 && pid == GetCurrentProcessId() && GetCursorPos(&p) && ScreenToClient(h, &p)) { over = PlaceAt((p.x - g_left) / g_unit, (p.y - g_top) / g_unit); inside = over >= 0; if (inside && !Offered(over, code)) over = -1; }
    const bool down = (GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0;
    if (down && !g_down) { if (over >= 0) { g_press = over; g_press_at = GetTickCount(); g_press_side = CHOSEN(At(g_window + 0xa0)); } else if (!inside && g_open) { g_open = 0; *(BYTE*)(g_window + 0xf8) = 1; } } g_down = down;
    bool on[FLAG_PIECES] = {true};
    if (!g_open) {
        if (now >= 0 && now < LANDS) on[FIRST + now] = true;
        if (g_ally) { const int w = FlagAt(Partner(ALLIES[g_ally - 1], code)); if (w >= 0) on[SECOND + w] = true; } else if (Allied(code)) on[PLUS] = true; // no second place for a nation without partners
        if (over >= 0) on[LIGHT + over] = true;
    } else if (g_side < 2) {
        const int cells = g_side ? 10 : 21; for (int i = 0; i < cells; ++i) if (Offered(2 + i, code)) { const int f = InCell(i); on[f == -1 ? ALONE + (int)g_side : f < LANDS ? CHOICE + f : THREES + f - LANDS] = true; }
        if (over >= 2 && over - 2 < cells) on[LIGHTS + (g_side ? 21 : 0) + over - 2] = true;
    }
    for (int i = 0; i < n; ++i) { volatile BYTE* f = (BYTE*)(kid[n - 1 - i] + 0x26); if (on[i]) *f |= 1; else *f &= 0xfe; }
}
static void Press(DWORD w) { // a moment after the click: a click on the open list of the sides, which hangs over the flags, is not one on a flag
    if (g_press < 0 || GetTickCount() - g_press_at < 90) return; const int place = g_press; g_press = -1; if (CHOSEN(At(w + 0xa0)) != g_press_side || g_press_side != g_side) { g_open = 0; return; }
    const char* code = CountryCode(CHOSEN(At(w + 0xbc))); if (!Offered(place, code)) return;
    if (place < 2) { if (!g_open) { g_open = place + 1; *(BYTE*)(w + 0xf8) = 1; } return; }
    const int f = InCell(place - 2); if (g_open == 1) { const DWORD id = IdOf(FLAGS[f]); if (id) { PICK(At(w + 0xbc), nullptr, id - 1); At(w + 0xcc) = id; } } // the game builds its list again from its own copy of the choice
    else if (g_open == 2) g_ally = f < 0 ? 0 : AllyWith(code, f);
    g_open = 0; *(BYTE*)(w + 0xf8) = 1; Log("specs: flag %d, nation %s, alliance %s\r\n", place, CountryCode(CHOSEN(At(w + 0xbc))), g_ally ? ALLIES[g_ally - 1].coalition : "none");
}
static DWORD Panel(DWORD list) { // one more of the panel, for the window
    DWORD kind = 0, make = 0; if (!g_plan || !Rd(g_plan, &kind, 4) || kind != g_plan_kind || !Rd(kind + 0x28, &make, 4) || make != MAKE_FN) { Log("specs: no flags in the mod, the lists stay\r\n"); return 0; }
    const DWORD o = ((DWORD (__fastcall*)(DWORD, void*, DWORD))make)(g_plan, nullptr, At(list + 0xac)); if (!o) return 0;
    const DWORD f = FRAME(o + 0x68); At(f + 0x18) = At(f + 0x1c) = 0; *(BYTE*)(o + 0x26) |= 1; return o;
}
static DWORD g_want;
static void Fill(DWORD w) {
    DWORD side = CHOSEN(At(w + 0xa0)); if (side != g_side) { g_side = side; g_want = 0; g_pick[0] = g_pick[1] = 0; g_ally = g_nation = 0; g_open = 0; }
    bool again = Nations(w, g_want); { DWORD row = COUNTRIES(At(0x203bfec) + 0x44, nullptr, &g_side), id = CHOSEN(At(w + 0xbc)); const char* code = id && id <= At(row + 0xc) ? CODE((const WORD*)At(row + 8) + id - 1) : nullptr; g_marines = g_side != 0 || (code && !strcmp(code, "US")) || id > At(row + 0xc); }
    { const DWORD was = g_ally; Partners(w); if (was != g_ally) again = true; }
    if (!g_marines) for (DWORD& k : g_pick) if (k == 3) k = 0; DWORD type = At(w + 0xd0), list[2] = {At(w + 0xe4), g_second};
    CLEAR(type); Add(type, 0, Name("DS_UNSPEC")); Add(type, 1, Name("DS_SPEC")); PICK(type, nullptr, g_mode ? 1 : 0); LOCK(type, nullptr, 0); HEAR(type, nullptr, g_listen);
    for (int k = 0; k < 2; ++k) {
        CLEAR(list[k]); Add(list[k], 0, Name(k ? "DS_TWO" : "DS_ONE")); int place = 1, at = 0;
        for (int i = 0; g_mode && i < PLACES; ++i) { const SpecRow* r = Find((int)g_side, i); if (!r || (i == 2 && !g_marines)) continue; if ((int)g_pick[k] == i + 1) at = place; Add(list[k], i + 1, Label(T(r->type))); ++place; }
        PICK(list[k], nullptr, at); LOCK(list[k], nullptr, !g_mode); HEAR(list[k], nullptr, g_listen + 1 + k);
    }
    if (g_ally || g_open == 2) { Show(At(w + 0xc0), 0); const int a = (int)g_ally; char key[16] = "L_"; if (a > 0 && a <= ALLIED) lstrcpynA(key + 2, ALLIES[a - 1].coalition, 12); Show(At(w + 0xc4), a > 0 && a <= ALLIED ? Name(key) : 0); } // what a partner costs, instead of the nation's own bonus
    const PairRow* q = Chosen(); const Rule* rule = q ? RuleOf(T(q->type)) : nullptr; Show(At(w + 0xd4), g_mode ? 0 : Name("DS_FREE")); Show(At(w + 0xd8), 0);
    if (rule) { Text good, bad; TEXT_NONE(&good); TEXT_NONE(&bad); TELL((DWORD)rule, &good, &bad); SHOW(At(w + 0xe8), nullptr, &good); TEXT_FREE(&good); TEXT_FREE(&bad); }
    else Show(At(w + 0xe8), 0);
    { DWORD style = At(At(w + 0xd0) + 0xc0), script = style ? At(At(style) + 0x154) : 0; if (script) SCRIPT(At(w + 0xec), nullptr, script); } // the lists' own colors
    Show(At(w + 0xec), g_mode ? Name("DS_BOTH") : 0);
    ALLOW(At(w + 0xa4), nullptr, !g_mode || rule); g_settle = 3; // grey until the choice is complete
    if (again) *(BYTE*)(w + 0xf8) = 1;
}
static void __fastcall Refill(DWORD w) {
    if (g_panel && g_window && w == g_window) { Press(w); *(BYTE*)(At(w + 0xbc) + 0x26) &= 0xfe; }
    bool dirty = *(BYTE*)(w + 0xf8) != 0; g_want = g_window && w == g_window && dirty ? CHOSEN(At(w + 0xbc)) : 0; REFILL(w); if (!g_rows || w != g_window || !g_second) return;
    if (dirty) Fill(w); if (g_settle) { --g_settle; LAY_OUT(At(w + 0x98), nullptr, 0); } // the window's height follows the texts
}
// While the window is built: the era row gets two lists side by side instead of one.
static void __fastcall Put(DWORD row, void*, DWORD list) {
    if (g_rows && g_window) {
        float wide = 197; DWORD f = FRAME(list + 0x68); *(float*)(f + 0x10) = wide; PUT(row, nullptr, list);
        void* m = NEW(1, 0x244, 1, At(0x1d6b084)); if (!m) return;
        DWORD two = LIST(m, nullptr, 0, 0, At(list + 0xc0), At(g_window + 0xb0)); f = FRAME(two + 0x68); At(f + 0x20) = At(f + 0x24) = 0; *(float*)(f + 0x10) = wide;
        PUT(row, nullptr, two); g_second = two; return;
    }
    PUT(row, nullptr, list);
}
// The same for the nation row, which is built first by a function that also makes the type row.
static int g_rows_built;
static void __fastcall PutNation(DWORD row, void*, DWORD list) {
    if (g_rows && g_window && g_rows_built++ == 0) {
        if (const DWORD o = Panel(list)) { *(float*)(FRAME(list + 0x68) + 0x10) = 0; PUT(row, nullptr, list); *(BYTE*)(list + 0x26) &= 0xfe; PUT(row, nullptr, o); g_panel = o; g_open = 0; g_press = -1; g_down = true; g_unit = 0; return; }
        DWORD f = FRAME(list + 0x68); const float whole = *(float*)(f + 0x10); if (whole != 400) { PUT(row, nullptr, list); return; } *(float*)(f + 0x10) = 224; PUT(row, nullptr, list);
        void* m = NEW(1, 0x244, 1, At(0x1d6b084)); if (!m) return; const DWORD two = LIST(m, nullptr, 0, 0, At(list + 0xc0), At(g_window + 0xb0)); f = FRAME(two + 0x68); At(f + 0x20) = At(f + 0x24) = 0; *(float*)(f + 0x10) = 170;
        PUT(row, nullptr, two); g_partner = two; return;
    }
    PUT(row, nullptr, list);
}
typedef void (__fastcall* BuildFn)(DWORD window); static const BuildFn BUILD = (BuildFn)0x123c350;
static void __fastcall Build(DWORD w) {
    g_window = g_rows ? w : 0; g_second = g_partner = g_panel = g_ally = g_nation = 0; g_rows_built = 0; g_mode = 0; g_pick[0] = g_pick[1] = 0; g_side = 0xffffffff; BUILD(w);
    if (g_window && !g_second) { g_window = 0; Log("specs: the window looks different, left as it is\r\n"); }
    if (g_window) { Fill(w); *(BYTE*)(w + 0xf8) = 1; Log("specs: deck window ready, partner %s\r\n", g_panel ? "as flags" : g_partner ? "as a list" : "off"); }
}
// The game reads its own type and era lists by place; ours mean something else, so it sees "nothing chosen" there.
static DWORD __fastcall Nothing(DWORD list) { return g_window ? 0 : CHOSEN(list); }
static void __fastcall Click(DWORD self, void*, DWORD button, DWORD x) {
    DWORD w = self - 0x8c;
    if (!button) Log("specs: create pressed, %s, specs %d and %d\r\n", g_window != w ? "other window" : g_mode ? "specced" : "unspec", g_pick[0], g_pick[1]);
    if (!button && g_window == w && g_mode && !Chosen()) { DWORD note = At(self + 0x20); *(BYTE*)(note + 0x29c) = 1; Show(note, Name("DS_NEED")); return; } // same way as an empty name
    CLICK(self, nullptr, button, x);
}
static DWORD __fastcall Deck(DWORD out, void*, DWORD name, DWORD side, DWORD spec) {
    if (g_window) {
        const PairRow* q = Chosen(); if (q) ((Choice*)spec)->type = T(q->type); // else the game's own "nothing chosen"
    }
    return DECK(out, nullptr, name, side, spec);
}

// Deck codes. Writing: for a moment the deck shows the two names that a code has room for. Reading: the two names become the pair again.
// A side with more than three specs has more pairs than "first spec, second spec" can say. The pairs with a later spec (place 3, 4) take the
// combinations that the side's first three specs leave free: three unused deck types times three categories. The pairs with the spec at place 5 take
// the first three specs again, marked with the coalition EURO, which a deck of a single nation never has; in a deck of a coalition a country is the mark. Codes of the first three stay as they were.
static const Token TYPES[7] = {0x000000E36579D7DAull, 0x000038D95E60B823ull, 0x000E3657973CD48Bull, 0x000E36578B71765Cull, 0x000038D95E68B70Bull, 0x000000E36579765Eull, 0}; // support, marines, mechanized, armored, airborne, motorized
static Token Free(int side, int which) { // a deck type that the first three specs of this side do not use
    for (int i = 0; TYPES[i]; ++i) { bool used = false; for (int k = 0; k < 3; ++k) { const SpecRow* r = Find(side, k); if (r && T(r->type) == TYPES[i]) used = true; } if (!used && !which--) return TYPES[i]; } return 0;
}
static int Later(const PairRow* q) { // number of this pair among the later ones, or -1
    const int a = (int)q->first, b = (int)q->second, x = a < b ? a : b, y = a < b ? b : a; return y < 3 ? -1 : y == 3 ? x : y == 4 ? 4 + x : 9 + x;
}
// A code has five bits for the coalition, and the list of the mod is longer. So the coalition's place and the country say together what the deck is of:
// a nation: the country, and the coalition's place 12 (none, as in codes of the game), or 0 for the pairs with the spec at place 5. An alliance: its number divided by the nations of its side gives the coalition's place, from 13 on, two for each
// (without and with the spec at place 5); the rest gives the country.
struct Places { const WORD* at; DWORD n; }; static Places Coalitions(DWORD self) { return {(const WORD*)At(self + 0x64), At(self + 0x68)}; }
static Places Countries(int side) { const DWORD s = side, row = COUNTRIES(At(0x203bfec) + 0x44, nullptr, &s); return {(const WORD*)At(row + 8), At(row + 0xc)}; }
static const DWORD NOBODY = 12, ALLIANCE = 13, LAST = 30;
static void Pack(DWORD self, Choice* c, bool marked) {
    const Places u = Coalitions(self); if (u.n <= LAST) { static bool said; if (!said) Log("specs: only %d coalitions in this mod\r\n", (int)u.n); said = true; return; }
    const int side = Side(c), i = c->coalition ? AllianceAt(UNION(&c->coalition)) : -1; if (i < 0) { if (!c->coalition) c->coalition = u.at[marked ? 0 : NOBODY]; return; }
    const Places k = Countries(side); if (!k.n) return; const DWORD at = ALLIANCE + 2 * (i / k.n) + marked; if (at > LAST) { Log("specs: no place in the code for %s\r\n", ALLIES[i].coalition); return; } c->country = k.at[i % k.n]; c->coalition = u.at[at];
}
static bool Unpack(DWORD self, Choice* c) { // true: a pair with the spec at place 5
    const Places u = Coalitions(self); if (u.n <= LAST || !c->country || !c->coalition) return false; DWORD at = 0; while (at < u.n && u.at[at] != c->coalition) ++at;
    c->coalition = 0; const int side = SideOf(CODE(&c->country)); if (at < ALLIANCE || at > LAST || side < 0) return at == 0;
    const Places k = Countries(side); DWORD j = 0; while (j < k.n && k.at[j] != c->country) ++j; const DWORD i = (at - ALLIANCE) / 2 * k.n + j; if (j == k.n || i >= (DWORD)ALLIED || ALLIES[i].side != side) return false;
    for (DWORD q = 0; q < u.n; ++q) { const char* s = UNION(u.at + q); if (s && !strcmp(s, ALLIES[i].coalition)) { c->coalition = u.at[q]; c->country = 0; break; } } return (at - ALLIANCE) & 1;
}
static const DWORD WRITE_FN = 0xc0b760u;
static DWORD __fastcall Write(DWORD self, void*, DWORD out, DWORD deck) {
    typedef DWORD (__fastcall* WriteFn)(DWORD, void*, DWORD, DWORD); Choice* c = (Choice*)(deck + 8); const Token type = c->type, era = c->era; const WORD coalition = c->coalition, country = c->country; const SpecRow *a = g_rows ? First(c) : nullptr, *b = a ? Second(c) : nullptr; bool marked = false;
    if (a && b) {
        const PairRow* q = PairOf(c); const int n = Later(q); const SpecRow* k = n >= 0 && n < 9 ? Find((int)q->side, n % 3) : nullptr;
        if (n >= 9) { c->type = T(Find((int)q->side, (n - 9) % 3)->type); c->era = T(Find((int)q->side, (n - 9) / 3)->second); marked = true; }
        else if (k) { c->type = Free((int)q->side, n / 3); c->era = T(k->second); } else { c->type = T(a->type); c->era = T(b->second); }
    }
    if (g_rows) Pack(self, c, marked);
    const DWORD r = ((WriteFn)WRITE_FN)(self, nullptr, out, deck); c->type = type; c->era = era; c->coalition = coalition; c->country = country; return r;
}
static DWORD __fastcall Read(DWORD out, void*, DWORD name, DWORD side, DWORD spec) {
    Choice* c = (Choice*)spec; const DWORD self = At(*(const DWORD*)__builtin_frame_address(0) - 0x10); /* the caller keeps its object there */ const bool marked = g_rows && Unpack(self, c); const int s = g_rows ? Side(c) : -1; int x = -1, y = -1;
    if (s >= 0) for (int i = 0; i < g_rows; ++i) if ((int)P[i].side == s) { if (T(P[i].type) == c->type) x = (int)P[i].place; if (T(P[i].second) == c->era) y = (int)P[i].place; }
    const PairRow* q = nullptr; if (s >= 0 && Find(s, 3)) for (int i = 0; i < g_pairs && !q; ++i) if ((int)Q[i].side == s) {
        const int n = Later(Q + i); if (marked != (n >= 9)) continue;
        if (marked) { if (T(Find(s, (n - 9) % 3)->type) == c->type && T(Find(s, (n - 9) / 3)->second) == c->era) q = Q + i; continue; }
        const SpecRow* k = n >= 0 ? Find(s, n % 3) : nullptr; if (k && Free(s, n / 3) == c->type && T(k->second) == c->era) q = Q + i;
    }
    if (!q && !marked && x >= 0 && x < 3 && y >= 0 && y < 3) q = PairOf(s, x, y); if (q) { c->type = T(q->type); c->era = Name("DC_CAT90"); }
    return DECK(out, nullptr, name, side, spec);
}

static bool On() {
    static const struct { DWORD at, was; void* now; } C[] = {
        {0xbeba4c, 0xbe1db0, (void*)&Has}, {0xbefa6a, 0xbe1db0, (void*)&Has}, {0xbeba39, 0xbeaf00, (void*)&Ask}, {0xbefa54, 0xbeaf00, (void*)&Ask}, {0xbeaa67, 0xbe40d0, (void*)&Country}, {0xbeaafb, 0xbe40d0, (void*)&OfEra}, {0xbeab8f, 0xbe40d0, (void*)&OfType},
        {0x1264fad, 0xc0b760, (void*)&Write}, {0x132fdbb, 0xc0b760, (void*)&Write}, {0xc09ce7, 0xbe2e20, (void*)&Read},
        {0x12c28c8, 0xbeaf00, (void*)&NoType}, {0x12c281f, 0xbeaea0, (void*)&NoEra},
        {0x1262eda, 0xbeaf00, (void*)&None}, {0x1262f32, 0xbeaf00, (void*)&None}, {0x1262ef7, 0xbec550, (void*)&Entry}, {0x1262f88, 0x118ab90, (void*)&About},
        {0x1262722, 0xbeaea0, (void*)&NoSecond}, {0x1262746, 0xbec430, (void*)&SecondEntry}, {0x1262778, 0x731110, (void*)&SecondName}, {0x1262798, 0x118a880, (void*)&SecondAbout},
        {0x1243603, 0x123e7d0, (void*)&Refill}, {0x123c50f, 0x10cb4c0, (void*)&Put},
        {0x1264b1b, 0x123c350, (void*)&Build}, {0x1264b3e, 0x123c350, (void*)&Build}, {0x123eac3, 0x1198b30, (void*)&Nothing}, {0x123eb01, 0x1198b30, (void*)&Nothing},
        {0x12398c3, 0x1198b30, (void*)&Nothing}, {0x12398cf, 0x1198b30, (void*)&Nothing}, {0x12398fb, 0x1198b30, (void*)&Nothing}, {0x1239907, 0x1198b30, (void*)&Nothing},
        {0x12346ac, 0x10cb4c0, (void*)&PutNation}, {0x123984b, 0x1198b30, (void*)&NationId}, {0x123985d, 0x1198b30, (void*)&NationId},
        {0x123993a, 0xbe2e20, (void*)&Deck}};
    for (auto& c : C) { BYTE b[5]; if (!Rd(c.at, b, 5) || b[0] != 0xe8 || *(DWORD*)(b + 1) != c.was - (c.at + 5)) { Log("deck specs off: unexpected game version at %x\r\n", c.at); return false; } }
    if (!Ticks()) { Log("deck specs off: unexpected unit list\r\n"); return false; }
    if (!Swap(0x1a0617c, 0x1239700, (void*)&Click, "deck window")) return false;
    for (auto& c : C) { DWORD old; if (!VirtualProtect((void*)c.at, 5, PAGE_EXECUTE_READWRITE, &old)) return false; *(volatile DWORD*)(c.at + 1) = (DWORD)c.now - (c.at + 5); VirtualProtect((void*)c.at, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)c.at, 5); }
    return true;
}
}
void SpecSettings(const SpecRow* row, int rows, const PairRow* pair, int pairs) {
    using namespace specs; if (rows >= 0) { g_singles = rows; if (rows) memcpy(P, row, rows * sizeof(SpecRow)); } if (pairs >= 0) { g_pairs = pairs; if (pairs) memcpy(Q, pair, pairs * sizeof(PairRow)); }
    g_rows = g_singles && g_pairs ? g_singles : 0; if (!g_rows) g_window = 0; // both lists are needed
}
// Is this container the panel with the flags? draw: the game may draw it. The one that the mod's data puts on the armory's screen only shows how it is made, and is never seen.
bool FlagPanel(DWORD o, bool& draw) {
    using namespace specs; if (g_panel && o == g_panel && At(o + 0xb0) == g_plan) { draw = g_window != 0; if (draw) Flags(o); return true; }
    const float* f = (const float*)(o + 0x84); if (f[0] != 901.25f || f[1] != 77.5f) return false;
    if (g_plan != At(o + 0xb0)) { g_plan = At(o + 0xb0); g_plan_kind = At(g_plan); Log("specs: flags found\r\n"); } *(BYTE*)(o + 0x26) &= 0xfe; draw = false; return true;
}
// Which coalition is this deck of? 0: none that has menus of its own, 1: NORAD, 2: SOVKOR, 3: Germany and Canada. deck: the object with the cards; what it consists of stands at +8.
int DeckCoalition(DWORD deck) {
    using namespace specs; Choice c; if (!deck || !Rd(deck + 8, &c, sizeof c) || !c.coalition || !g_rows) return 0; const char* u = UNION(&c.coalition); if (!u) return 0;
    for (int i = 0; i < WITH_MENUS; ++i) if (!strcmp(u, ALLIES[i].coalition)) return i + 1; return 0;
}
bool SpecsStart() { return SpecTypes() && specs::On(); }

int ShellName(DWORD shell, char* to, int most) { using namespace specs; // interface thread. The text's place in its dictionary comes from the game; the letters are read where they lie: number of texts, then key, place and length of each, then the letters
    struct Known { Token key; char name[20]; }; static Known known[256]; Token key; to[0] = 0; if (!shell || most < 20 || !Rd(shell + 0x30, &key, 8) || !key) return 0; Known& k = known[(DWORD)(key ^ key >> 17 ^ key >> 31) & 255];
    if (k.key != key) {
        Mark(3); k.key = key; k.name[0] = 0; Text t; TEXT_OF(&t, nullptr, *(Token*)0x2013538, key); const DWORD at = t.at[1]; TEXT_FREE(&t); DWORD all = At(0x2013634), book = 0, part = 0, file, obj, vt, table, count, line[4], place = (at & 0xffffff) - 1;
        if (at & 0xffffff) if (Rd(all + 0x88 + 4 * (at >> 24), &book, 4) && book) for (int i = 0; i < 2; ++i) { // the mod's or the game's first book, then the other one, counted on
            if (!Rd(book + 0x10 + 4 * i, &part, 4) || !part || !Rd(part, &file, 4) || !(obj = file) || !Rd(obj, &vt, 4)) continue; table = ((DWORD (__fastcall*)(DWORD))At(vt + 0x24))(obj); if (!table || !Rd(table + 4, &count, 4)) continue; if (place >= count) { place -= count; continue; }
            if (!Rd(table + 8 + 16 * place, line, 16) || *(Token*)line != key || !line[3] || line[3] > 400) break; int n = 0; bool sign = false; wchar_t c;
            for (DWORD q = 0; q < line[3] && n < 19 && Rd(table + line[2] + 2 * q, &c, 2) && c; ++q) { if (c == '#') sign = true; else if (c == ' ') sign = false; if (sign || c > 126 || (c == ' ' && (!n || k.name[n - 1] == ' '))) continue; k.name[n++] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
            while (n && k.name[n - 1] == ' ') --n; k.name[n] = 0; break; }
        static int said; if (++said <= 40) Log("weapon name: \"%s\" (%x)\r\n", k.name, at);
    }
    lstrcpyA(to, k.name); return lstrlenA(to);
}

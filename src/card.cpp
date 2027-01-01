// The unit card in the armory and in battle. Two numbers that were wrong or useless for launchers.
// 1. "Rate of fire" says little about a rocket launcher that empties itself once and then reloads for two minutes. For missiles the game already shows the reload time in that place, here all artillery gets it too: the time from the last shot of a salvo to the next salvo.
// 2. The dispersion of a missile: the game counts in units of its shells and showed 3900 m for a circle of 450 m (see Scatter in command.cpp).
#include "common.h"
static const DWORD KIND_AT = 0x11ef801u, SPREAD_AT = 0x11ef037u; extern "C" { extern const float g_card_metre; const float g_card_metre = 7 / 520.0f; }
extern "C" int __cdecl CardReload(const BYTE* ammo) { // a missile, or an indirect shell: rockets, howitzers, mortars
    const int kind = *(const int*)(ammo + 0xec); return kind == 5 || (kind == 1 && ammo[0xf1] && *(const float*)(ammo + 0xd0) > 0);
}
__attribute__((naked)) static void KindStub() { __asm__("pushl %eax\n pushl %eax\n call _CardReload\n addl $4, %esp\n cmpl $1, %eax\n popl %eax\n ret"); } // equal: the reload time. eax is the ammunition and stays
__attribute__((naked)) static void SpreadStub() { __asm__("cmpl $5, 0xec(%esi)\n jne 1f\n movss 0xa0(%esi), %xmm2\n mulss _g_card_metre, %xmm2\n ret\n 1: mulss 0x19ba990, %xmm2\n ret"); }
static bool Put(DWORD at, const BYTE* want, int bytes, void* stub) {
    BYTE now[16]; DWORD old; if (!Rd(at, now, bytes) || memcmp(now, want, bytes) || !VirtualProtect((void*)at, bytes, PAGE_EXECUTE_READWRITE, &old)) return false;
    memset(now, 0x90, bytes); now[0] = 0xe8; const DWORD way = (DWORD)stub - (at + 5); memcpy(now + 1, &way, 4); memcpy((void*)at, now, bytes); VirtualProtect((void*)at, bytes, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)at, bytes); return true;
}
// 3. The rows. The game builds a column of the card row by row. For artillery the empty ones (range against helicopters and planes, stabilizer, the power it does not have) are left out and the others move up; the room goes to the
// smallest range, the time to aim, the shots of a salvo (when there is more than one on board) and what it costs in supplies. One column keeps its nine rows, so it stays in line with the others.
struct Text { DWORD kind, a, b, c; }; static const DWORD ROW_FN = 0x11ebc00u, LINE_FN = 0x11ebf30u, NAME_FN = 0x731110u;
typedef void (__fastcall* RowFn)(DWORD panel, void*, DWORD* slot, const DWORD* name, const DWORD* hint, float value, float most, const Text* text);
static const wchar_t *g_name, *g_hint; static DWORD g_panel, g_ammo, g_first; static int g_salvos; static bool g_open, g_ours; // open: the last thing in the column is a row, a line may follow
static void Raw(Text* t, const wchar_t* w) { DWORD s = 0; ((void* (__fastcall*)(DWORD*, void*, const wchar_t*))0x4e6c50u)(&s, nullptr, w); ((void* (__fastcall*)(Text*, void*, const DWORD*, DWORD))0x731050u)(t, nullptr, &s, 0); ((void (__fastcall*)(DWORD*))0x4f92a0u)(&s); }
static Text* __fastcall NameText(Text* t, void* edx, DWORD a, DWORD b, DWORD c, DWORD d) { if (g_name) { Raw(t, g_name); return t; } return ((Text* (__fastcall*)(Text*, void*, DWORD, DWORD, DWORD, DWORD))NAME_FN)(t, edx, a, b, c, d); }
static Text* __fastcall HintText(Text* t, void* edx, DWORD a, DWORD b, DWORD c, DWORD d) { if (g_name) { Raw(t, g_hint); return t; } return ((Text* (__fastcall*)(Text*, void*, DWORD, DWORD, DWORD, DWORD))NAME_FN)(t, edx, a, b, c, d); }
static void Line(DWORD panel) { if (g_open) { ((void (__fastcall*)(DWORD, void*))LINE_FN)(panel, nullptr); g_open = false; } }
static void Extra(DWORD panel, const wchar_t* name, const wchar_t* hint, float value, const wchar_t* text) {
    static DWORD slot; static const DWORD none[2] = {}; Text t; Raw(&t, text); g_name = name; g_hint = hint; ((RowFn)ROW_FN)(panel, nullptr, &slot, none, none, value < 4 ? 4 : value > 100 ? 100 : value, 100, &t); g_name = nullptr; ((void (__fastcall*)(Text*))0x732230u)(&t); g_open = true;
}
static float F(DWORD at) { return *(const float*)(g_ammo + at); } static int I(DWORD at) { return *(const int*)(g_ammo + at); }
static void Seconds(wchar_t* to, float s) { const int t = (int)(s * 10 + 0.5f); if (t % 10) wsprintfW(to, L"%d.%d s", t / 10, t % 10); else wsprintfW(to, L"%d s", t / 10); }
enum { GROUND_, EMPTY_, OTHER_, LAST_ };
template <int KIND> static void __fastcall Row(DWORD panel, void* edx, DWORD* slot, const DWORD* name, const DWORD* hint, float value, float most, const Text* text) {
    if (KIND == GROUND_) { DWORD list = 0, first = 0, a = 0; g_panel = panel; g_first = 0; g_ours = Rd(panel + 0xf0, &list, 4) && list && Rd(list, &first, 4) && first && Rd(first + 0xc, &a, 4) && a && CardReload((const BYTE*)a) && *(const BYTE*)(a + 0xf1); g_ammo = a; DWORD unit = 0, arms = 0, slot_ = ~0u; g_salvos = g_ours && Rd(panel + 0xe0, &unit, 4) && unit && Rd(unit + 0x38, &arms, 4) && arms && Rd(first + 0x14, &slot_, 4) && slot_ < 30 ? ((int (__fastcall*)(DWORD, void*, DWORD))0xda4a80u)(arms, nullptr, slot_) : 0; }
    const bool ours = g_ours && panel == g_panel; if (ours && KIND == EMPTY_ && !(value > 0)) { *slot = g_first; return; }
    wchar_t w[48]; if (ours && KIND == LAST_) {
        Seconds(w, F(0x58)); Extra(panel, L"TIME TO AIM", L"Time from the order to the first shot, once the launcher stands still.", 100 - F(0x58) * 2.5f, w); Line(panel);
        const int shots = I(0xdc) * (I(0xd8) > 0 ? I(0xd8) : 1); if (g_salvos > 1 && shots > 1) { wsprintfW(w, L"%d", shots); Extra(panel, L"SALVO", L"Shots of one salvo when it fires at a place. After a salvo the weapon reloads.", 100 - (I(0xdc) - 1) * F(0x5c) * 1.5f, w); Line(panel); } // not for a launcher that empties itself with one salvo
    }
    ((RowFn)ROW_FN)(panel, edx, slot, name, hint, value, most, text); g_open = true;
    if (ours && KIND == GROUND_) { g_first = *slot; if (F(0x70) > 0) { wsprintfW(w, L"%d m", (int)(F(0x70) * 7 / 520 + 0.5f)); Extra(panel, L"RANGE - MINIMUM", L"Nothing closer than this can be hit.", 100 - F(0x70) * 7 / 520 / 60, w); } }
    if (ours && KIND == LAST_) { Line(panel); wsprintfW(w, L"%d", I(0xd4)); Extra(panel, L"SUPPLIES PER SALVO", L"What a supply truck or a FOB gives for one new salvo.", 100 - I(0xd4) / 30.0f, w); g_ours = false; }
}
static void __fastcall Between(DWORD panel, void* edx) { if (g_ours && panel == g_panel) Line(panel); else ((void (__fastcall*)(DWORD, void*))LINE_FN)(panel, edx); }
static void Rows() {
    static const struct { DWORD at; void* to; } ROW[] = {{0x11eee33u, (void*)&Row<GROUND_>}, {0x11eeefau, (void*)&Row<EMPTY_>}, {0x11eefbdu, (void*)&Row<EMPTY_>}, {0x11ef114u, (void*)&Row<OTHER_>}, {0x11ef2dau, (void*)&Row<OTHER_>}, {0x11ef3b4u, (void*)&Row<EMPTY_>}, {0x11ef5d4u, (void*)&Row<EMPTY_>}, {0x11ef6dbu, (void*)&Row<EMPTY_>}, {0x11ef7e6u, (void*)&Row<OTHER_>}, {0x11ef9b9u, (void*)&Row<LAST_>}, {0x11efa8au, (void*)&Row<LAST_>}};
    static const DWORD LINES[] = {0x11eefd0u, 0x11ef2edu, 0x11ef3c7u, 0x11ef5e7u, 0x11ef6eeu, 0x11ef7f9u}; BYTE b[5]; auto calls = [&](DWORD at, DWORD to) { return Rd(at, b, 5) && b[0] == 0xe8 && at + 5 + *(DWORD*)(b + 1) == to; };
    bool ok = calls(0x11ebc88u, NAME_FN) && calls(0x11ebcbdu, NAME_FN); for (auto& r : ROW) ok = ok && calls(r.at, ROW_FN); for (DWORD l : LINES) ok = ok && calls(l, LINE_FN); if (ok) { SwapCall(0x11ebc88u, NAME_FN, (void*)&NameText); SwapCall(0x11ebcbdu, NAME_FN, (void*)&HintText); for (auto& r : ROW) SwapCall(r.at, ROW_FN, r.to); for (DWORD l : LINES) SwapCall(l, LINE_FN, (void*)&Between); }
    Log("card: rows for artillery %s\r\n", ok ? "on" : "off: unexpected game version");
}
// 4. The trait of a launcher: one word right under the name of the unit (SRBM, CRUISE MISSILE, MLRS), the first cell of the unit's own table. Its description tells everything about the warhead in colors:
// what it is, what it is good and bad against, who can shoot it down, how long it aims. The words come from the numbers of the ammunition, so they are right for every new unit, too.
static const DWORD CELL_FN = 0x11ec050u, CELL_AT = 0x11ed223u, CELL_TEXTS[3] = {0x11ec0b5u, 0x11ec0eau, 0x11ec11cu}, OURS = 0x5ec7a17u; static const wchar_t* g_cell[3];
static Text* __fastcall CellText(Text* t, void* edx, DWORD a, DWORD b, DWORD c, DWORD d) { if (d == OURS && c < 3 && g_cell[c]) { Raw(t, g_cell[c]); return t; } return ((Text* (__fastcall*)(Text*, void*, DWORD, DWORD, DWORD, DWORD))NAME_FN)(t, edx, a, b, c, d); }
static DWORD Weapon(DWORD unit, bool missile) { // the first weapon of this kind: an indirect missile, or rocket artillery. unit +38: its weapons, +24/+28 turrets, each +40/+44 weapons, each +c ammunition
    DWORD arms = 0, t = 0, n = 0; if (!Rd(unit + 0x38, &arms, 4) || !arms || !Rd(arms + 0x24, &t, 4) || !Rd(arms + 0x28, &n, 4) || n > 16) return 0;
    for (DWORD i = 0; i < n; ++i) { DWORD turret = 0, w = 0, m = 0; if (!Rd(t + 4 * i, &turret, 4) || !turret || !Rd(turret + 0x40, &w, 4) || !Rd(turret + 0x44, &m, 4) || m > 16) continue;
        for (DWORD k = 0; k < m; ++k) { DWORD e = 0, a = 0; BYTE ind = 0; int kind = 0; float power = 0; if (!Rd(w + 4 * k, &e, 4) || !e || !Rd(e + 0xc, &a, 4) || !a || !Rd(a + 0xf1, &ind, 1) || !ind || !Rd(a + 0xec, &kind, 4) || !Rd(a + 0x54, &power, 4)) continue; if (missile ? kind == 5 : kind == 1 && power == 40) return a; } }
    return 0;
}
static void Add(wchar_t* to, int most, const wchar_t* text) { const int n = lstrlenW(to); if (n + lstrlenW(text) + 1 < most) lstrcpyW(to + n, text); }
extern "C" void __cdecl UnitTrait(DWORD main, DWORD panel) {
    DWORD unit = 0; if (!Rd(main + 0xb8, &unit, 4) || !unit) return; DWORD a = Weapon(unit, true); const bool missile = a != 0; if (!a) a = Weapon(unit, false); if (!a) return; g_ammo = a;
    const int arms = I(0xe8), how = missile ? MissileTrait(*(DWORD*)(a + 0x100)) : 0, shots = I(0xdc) * (I(0xd8) > 0 ? I(0xd8) : 1); const bool cluster = *(const BYTE*)(a + 0xf9) != 0, falls = (how & 1) != 0, fire = F(0x114) > 0.9f && I(0x110), smoke = I(0x10c) != 0; const int blast = (int)(F(0xa8) * 7 / 520 + 0.5f);
    static wchar_t all[1200], line[200]; static wchar_t word[40]; *all = 0; const wchar_t* kind = smoke ? L"SMOKE" : fire ? L"FIRE" : cluster ? arms > 34 ? L"AP CLUS" : L"HE CLUS" : L"HE";
    wsprintfW(word, L"#styleYellow{%s}", missile ? falls ? L"SRBM" : L"CRUISE MISSILE" : L"MLRS");
    Add(all, 1200, missile ? falls ? L"Ballistic missile, falls on its target from high above." : L"Cruise missile, flies low and level to its target." : L"Rocket artillery.");
    wsprintfW(line, L"\n#styleYellow{Warhead}: %s%s", smoke ? L"smoke, no damage" : fire ? L"incendiary, sets the place on fire" : cluster ? arms > 34 ? L"AP cluster, many small anti-tank charges" : L"HE cluster, many small explosive charges" : missile ? L"unitary, one big explosive charge" : L"high explosive", L""); Add(all, 1200, line);
    if (!smoke) { wsprintfW(line, L"\n#styleYellow{Damage radius}: %d m", blast); Add(all, 1200, line); } if (shots > 1) { wsprintfW(line, L"\n#styleYellow{Salvo}: %d %s", shots, missile ? L"missiles" : L"rockets"); Add(all, 1200, line); }
    if (!smoke) { Add(all, 1200, L"\n#styleGreen{Good against}: "); Add(all, 1200, fire ? L"infantry, units in woods and towns" : cluster && arms > 34 ? L"tanks and all other vehicles" : missile && !cluster ? L"infantry, soft vehicles, buildings (double damage)" : L"infantry, soft vehicles");
        Add(all, 1200, L"\n#stylered{Weak against}: "); Add(all, 1200, fire ? L"tanks" : cluster && arms > 34 ? L"infantry, buildings" : L"tanks"); }
    if (missile) { Add(all, 1200, L"\n#styleTurquoise{Can be shot down by}: "); Add(all, 1200, falls ? L"long range air defence only (Patriot, HAWK PIP III, Krug and the like)" : L"all air defence; without a radar the chance is small"); if (how & 2) Add(all, 1200, L"\n#styleTurquoise{Stealth}: is seen very late"); if (!falls && HasRoute(unit)) Add(all, 1200, L"\n#styleTurquoise{Route}: hold Shift and click the places it shall fly over"); }
    wchar_t s[24]; Seconds(s, F(0x58)); wsprintfW(line, L"\n#styleYellow{Time to aim}: %s", s); Add(all, 1200, line);
    g_cell[0] = word; g_cell[1] = word; g_cell[2] = all; static const DWORD key[3][2] = {{0, OURS}, {1, OURS}, {2, OURS}}; Text t; Raw(&t, kind);
    ((void (__fastcall*)(DWORD, void*, const DWORD*, const DWORD*, const DWORD*, const Text*, int, int))CELL_FN)(panel, nullptr, key[0], key[1], key[2], &t, 0, 1); ((void (__fastcall*)(Text*))0x732230u)(&t); g_cell[0] = g_cell[1] = g_cell[2] = nullptr;
}
__attribute__((naked)) static void CellStub() { __asm__("pushal\n pushl %ecx\n pushl -0x34(%ebp)\n call _UnitTrait\n addl $8, %esp\n popal\n pushl $0x11ec050\n ret"); }
static void Traits() {
    BYTE b[5]; auto calls = [&](DWORD at, DWORD to) { return Rd(at, b, 5) && b[0] == 0xe8 && at + 5 + *(DWORD*)(b + 1) == to; }; bool ok = calls(CELL_AT, CELL_FN); for (DWORD c : CELL_TEXTS) ok = ok && calls(c, NAME_FN);
    if (ok) { for (DWORD c : CELL_TEXTS) SwapCall(c, NAME_FN, (void*)&CellText); SwapCall(CELL_AT, CELL_FN, (void*)&CellStub); } Log("card: trait under the name %s\r\n", ok ? "on" : "off: unexpected game version");
}
void CardStart() {
    Rows(); Traits();
    static const BYTE KIND[7] = {0x83, 0xb8, 0xec, 0, 0, 0, 5}, SPREAD[8] = {0xf3, 0x0f, 0x59, 0x15, 0x90, 0xa9, 0x9b, 0x01};
    Log("card: reload time of artillery %s\r\n", Put(KIND_AT, KIND, 7, (void*)&KindStub) ? "on" : "off: unexpected game version"); Log("card: dispersion of missiles %s\r\n", Put(SPREAD_AT, SPREAD, 8, (void*)&SpreadStub) ? "on" : "off: unexpected game version");
}

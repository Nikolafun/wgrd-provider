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
// 4. The traits: a row of signs between the name of the unit and the pictures of its weapons, drawn in columns.h. The first one says what kind of launcher it is, with all about it; the others stand for one property each.
// They come from the numbers of the ammunition and of its missile, so they are right for every new unit, too.
enum { SRBM_, CRUISE_, GUIDED_, MLRS_, AP_, HE_, UNITARY_, FIRE_, SMOKE_, SPLASH_, STEALTH_, HOUSES_, SPEED_, ROUTE_, AIM10_, AIM30_, DROP_ }; // the order of SIGNS in signs.h
enum { MISSILE_, ROCKETS_, CHARGE_, SLOW_ }; // what to look for: an indirect missile, rocket artillery, any weapon with bomblets or fire, artillery that needs long to aim
static DWORD Weapon(DWORD unit, int what) { // the first weapon of this kind. unit +38: its weapons, +24/+28 turrets, each +40/+44 weapons, each +c ammunition
    DWORD arms = 0, t = 0, n = 0; if (!Rd(unit + 0x38, &arms, 4) || !arms || !Rd(arms + 0x24, &t, 4) || !Rd(arms + 0x28, &n, 4) || n > 16) return 0;
    for (DWORD i = 0; i < n; ++i) { DWORD turret = 0, w = 0, m = 0; if (!Rd(t + 4 * i, &turret, 4) || !turret || !Rd(turret + 0x40, &w, 4) || !Rd(turret + 0x44, &m, 4) || m > 16) continue;
        for (DWORD k = 0; k < m; ++k) { DWORD e = 0, at = 0; BYTE a[0x120]; if (!Rd(w + 4 * k, &e, 4) || !e || !Rd(e + 0xc, &at, 4) || !at || !Rd(at, a, sizeof a)) continue;
            const int kind = *(int*)(a + 0xec); const bool ind = a[0xf1] != 0; const float power = *(float*)(a + 0x54), aim = *(float*)(a + 0x58), fire = *(float*)(a + 0x114);
            if (what == MISSILE_ ? ind && kind == 5 : what == ROCKETS_ ? ind && kind == 1 && power == 40 : what == CHARGE_ ? a[0xf9] || (fire > 0.9f && *(DWORD*)(a + 0x110)) : ind && kind == 1 && aim >= 10) return at; } }
    return 0;
}
static int Speed(DWORD missile) { // km/h, 0: not known. The unit's table of modules (+2c, +30 entries of kind and module); the one that moves a missile is known by its class, its Maxspeed is at +18
    DWORD list = 0, n = 0, e[2], vt; float top; if (!missile || !Rd(missile + 0x2c, &list, 4) || !list || !Rd(missile + 0x30, &n, 4) || n > 200) return 0;
    for (DWORD i = 0; i < n; ++i) if (Rd(list + 8 * i, e, 8) && e[1] && Rd(e[1], &vt, 4) && vt == 0x19ba598u) return Rd(e[1] + 0x18, &top, 4) && top > 1000 && top < 1e6f ? (int)(top / 520 + 0.5f) * 10 : 0;
    return 0;
}
int UnitTraits(DWORD unit, TraitSign* s, int most) { // number of signs
    int n = 0; if (!unit) return 0; BYTE a[0x120]; DWORD at = Weapon(unit, MISSILE_); int what = MISSILE_; if (!at) { at = Weapon(unit, ROCKETS_); what = ROCKETS_; } if (!at) { at = Weapon(unit, CHARGE_); what = CHARGE_; } if (!at) { at = Weapon(unit, SLOW_); what = SLOW_; }
    const DWORD YELLOW = 0xffd23c, ORANGE = 0xffa845, RED = 0xff7a62, BLUE = 0x6fd8ff, GREEN = 0x8fe07a; char t[64]; static TraitSign none;
    auto sign = [&](int which, DWORD color, const char* title) { if (n < most) { s[n].sign = which; s[n].color = color; s[n].lines = 0; lstrcpynA(s[n].title, title, sizeof s[n].title); ++n; } };
    auto add = [&](DWORD color, const char* label, const char* text) { TraitSign& q = n ? s[n - 1] : none; if (q.lines < 12) { TraitLine& l = q.line[q.lines++]; l.color = color; lstrcpynA(l.label, label, sizeof l.label); lstrcpynA(l.text, text, sizeof l.text); } };
    if (at && Rd(at, a, sizeof a)) {
        auto f = [&](int o) { return *(float*)(a + o); }; auto v = [&](int o) { return *(int*)(a + o); }; const bool missile = what == MISSILE_, launcher = missile || what == ROCKETS_; const int arms = v(0xe8), how = missile ? MissileTrait(v(0x100)) : 0, route = missile ? RouteKind(unit) : 0, shots = v(0xdc) * (v(0xd8) > 0 ? v(0xd8) : 1);
        const bool cluster = a[0xf9] != 0, ap = cluster && arms > 34, falls = (how & 1) != 0, fire = f(0x114) > 0.9f && v(0x110), smoke = launcher && v(0x10c) != 0, led = route == 2, planned = route == 1 && !falls; const int radius = (int)(f(0xa8) * 7 / 520 + 0.5f), stress = (int)(f(0xb0) * 7 / 520 + 0.5f), aim = (int)(f(0x58) * 10 + 0.5f), fast = missile ? Speed(v(0x100)) : 0;
        char wait[16]; if (aim % 10) wsprintfA(wait, "%d.%d s", aim / 10, aim % 10); else wsprintfA(wait, "%d s", aim / 10);
        if (launcher) { // the sign of the launcher tells everything
            sign(missile ? falls ? SRBM_ : led ? GUIDED_ : CRUISE_ : MLRS_, YELLOW, missile ? falls ? "SRBM" : led ? "GUIDED CRUISE MISSILE" : "CRUISE MISSILE" : "MLRS");
            add(0, "", missile ? falls ? "Ballistic missile, falls on its target from high above." : "Flies low and level to its target." : "Rocket artillery.");
            add(YELLOW, "Warhead", smoke ? "smoke, no damage" : fire ? "incendiary, sets the place on fire" : ap ? "AP cluster, many small anti-tank charges" : cluster ? "HE cluster, many small explosive charges" : missile ? "unitary, double damage to buildings" : "high explosive");
            if (!smoke) { if (ap) wsprintfA(t, "%d m, %d AP against the top armor", radius, arms - 34); else wsprintfA(t, "%d m", radius); add(YELLOW, "Damage radius", t); } if (shots > 1) { wsprintfA(t, "%d %s", shots, missile ? "missiles" : "rockets"); add(YELLOW, "Salvo", t); } add(YELLOW, "Time to aim", wait);
            if (fast) { wsprintfA(t, "%d km/h", fast); add(BLUE, "Speed", t); }
            if (led) { add(ORANGE, "Steered by hand", "select the missile in flight and click"); add(ORANGE, "", "a new target, as often as its fuel lasts"); } else if (planned) add(BLUE, "Route", "hold Shift and click the places it shall fly over");
            if (missile) { add(BLUE, "Shot down by", falls ? "long range air defence only" : "all air defence, without radar seldom"); if (how & 2) add(BLUE, "Stealth", "is seen very late"); }
        }
        if (smoke) { sign(SMOKE_, ORANGE, "SMOKE"); add(0, "", "No damage. Nobody sees through it."); }
        else if (fire) { sign(FIRE_, ORANGE, "INCENDIARY"); add(0, "", "Sets the place on fire."); }
        else if (ap) { sign(AP_, ORANGE, "AP CLUSTER"); add(0, "", "Many small anti-tank charges from above."); wsprintfA(t, "%d against the top armor", arms - 34); add(ORANGE, "AP power", t); }
        else if (cluster) { sign(HE_, ORANGE, "HE CLUSTER"); add(0, "", "Many small explosive charges."); }
        else if (missile) { sign(UNITARY_, ORANGE, "UNITARY WARHEAD"); add(0, "", "One big explosive charge."); }
        if (what != SLOW_ && !smoke && radius > 0 && (launcher || cluster)) { sign(SPLASH_, RED, "AREA DAMAGE"); wsprintfA(t, "%d m", radius); add(RED, "Damage radius", t); if (stress > 0) { wsprintfA(t, "%d m", stress); add(RED, "Stress radius", t); } }
        if (missile && !smoke && !fire && !cluster) { sign(HOUSES_, RED, "AGAINST BUILDINGS"); add(0, "", "Double damage to buildings."); }
        if (fast) { sign(SPEED_, BLUE, "MISSILE SPEED"); wsprintfA(t, "%d km/h", fast); add(BLUE, "Speed", t); }
        if (planned) { sign(ROUTE_, BLUE, "PLANNED ROUTE"); add(0, "", "Hold Shift and click the places"); add(0, "", "the missile shall fly over."); }
        if (how & 2) { sign(STEALTH_, BLUE, "STEALTH MISSILE"); add(0, "", "Air defence sees it very late."); }
        if (a[0xf1] && aim >= 100) { sign(aim >= 300 ? AIM30_ : AIM10_, 0xd8d8c8, aim >= 300 ? "VERY SLOW TO AIM" : "SLOW TO AIM"); add(0xd8d8c8, "Time to aim", wait); add(0, "", "It has to stand still for that."); }
    }
    if (CanDrop(unit)) { sign(DROP_, GREEN, "PARADROP"); add(0, "", "Can jump out of a cargo plane in flight."); } return n;
}
void CardStart() {
    Rows();
    static const BYTE KIND[7] = {0x83, 0xb8, 0xec, 0, 0, 0, 5}, SPREAD[8] = {0xf3, 0x0f, 0x59, 0x15, 0x90, 0xa9, 0x9b, 0x01};
    Log("card: reload time of artillery %s\r\n", Put(KIND_AT, KIND, 7, (void*)&KindStub) ? "on" : "off: unexpected game version"); Log("card: dispersion of missiles %s\r\n", Put(SPREAD_AT, SPREAD, 8, (void*)&SpreadStub) ? "on" : "off: unexpected game version");
}

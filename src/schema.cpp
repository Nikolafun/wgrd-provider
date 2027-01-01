// NDF data types of this DLL, through the NDF schema runtime of blacktearemos_extensions.dll (public-api-v1, version 1.4.0 of 2026-12-19).
// A mod describes each loadout with one object of this class in its NDF data:
//     TArmoryLoadoutDescriptor ( Unit = <unit>  Menu = 1  First = 1  Second = 0  Third = 0 )
// First = 255 marks a unit that only counts as a variant in older decks.
// The structures below were read from the extension itself, because its header is not public. Each size and version is checked.
#include "common.h"
struct Field { DWORD size; const char* name; DWORD type, offset, required; }; // type 1 = uint32, 2 = reference to a unit
struct Schema {
    DWORD size, abi; const char *id, *type, *identity; DWORD revision, game, bytes; const Field* field; DWORD fields;
    void(__cdecl* defaults)(BYTE*); void(__cdecl* destroy)(BYTE*); void(__cdecl* loaded)(BYTE**, DWORD); void(__cdecl* reset)();
};
struct NdfApi { DWORD size, abi, game, limit; int(__cdecl* add)(const Schema*); };
struct RuntimeApi { DWORD size, abi, build, flags; const NdfApi* ndf; };

static const int MOST = 4096; static BYTE* g_object[MOST]; static int g_count; static DWORD g_version;
static void __cdecl Defaults(BYTE* o) { memset(o + 0x1c, 0, 0x14); }
bool Falling(DWORD& before, DWORD n) { const bool f = n && n + 1 == before; before = n; return f; }
static void __cdecl Destroy(BYTE* o) { for (int i = 0; i < g_count; ++i) if (g_object[i] == o) { g_object[i] = g_object[--g_count]; ++g_version; return; } }
static void __cdecl Loaded(BYTE** list, DWORD n) {
    g_count = 0; ++g_version; for (DWORD i = 0; list && i < n && g_count < MOST; ++i) if (list[i]) g_object[g_count++] = list[i];
    if (n > (DWORD)MOST) Log("api: more than %d loadout entries, the rest is ignored\r\n", MOST); // the extension calls this again for every object that goes: only the first of such a row is told
    static DWORD before; if (Falling(before, n)) return; Log("api: %d loadout entries loaded\r\n", n); LoadoutRow r; if (LoadoutEntry(0, r)) Log("api: first entry: unit %x, menu %d, option %d.%d.%d\r\n", r.unit, r.menu, r.at[0], r.at[1], r.at[2]);
}
static void __cdecl Reset() { g_count = 0; ++g_version; }
int LoadoutEntries(DWORD& version) { version = g_version; return g_count; }
bool LoadoutEntry(int i, LoadoutRow& r) { return i >= 0 && i < g_count && Rd((DWORD)g_object[i] + 0x1c, &r, 0x14); }

// Command units. TCommandAuraSettings ( Radius = 700  Circle = 1  Arrows = 1  IconSize = 55 ), one object per mod, and one
// TMobileCommandDescriptor ( Unit = <unit> ) for each command unit that holds a zone while it drives.
static const int MOVERS_MOST = 256; static BYTE *g_aura, *g_mover[MOVERS_MOST]; static bool g_command;
static void Tell() {
    AuraRow r; DWORD unit[MOVERS_MOST]; int n = 0; for (BYTE* o : g_mover) if (o && Rd((DWORD)o + 0x1c, unit + n, 4)) ++n;
    CommandSettings(g_aura && Rd((DWORD)g_aura + 0x1c, &r, sizeof r) ? &r : nullptr, unit, n);
}
static void __cdecl AuraDefaults(BYTE* o) { const DWORD d[4] = {700, 1, 1, 55}; memcpy(o + 0x1c, d, sizeof d); }
static void __cdecl AuraDestroy(BYTE* o) { if (o == g_aura) { g_aura = nullptr; Tell(); } }
static void __cdecl AuraLoaded(BYTE** list, DWORD n) { g_aura = nullptr; for (DWORD i = 0; list && i < n; ++i) if (list[i]) g_aura = list[i]; if (n > 1) Log("api: %d command settings, the last one counts\r\n", n); Tell(); }
static void __cdecl AuraReset() { g_aura = nullptr; Tell(); }
static void __cdecl MoverDefaults(BYTE* o) { memset(o + 0x1c, 0, 4); }
static void __cdecl MoverDestroy(BYTE* o) { for (BYTE*& m : g_mover) if (m == o) { m = nullptr; Tell(); } }
static void __cdecl MoverLoaded(BYTE** list, DWORD n) { memset(g_mover, 0, sizeof g_mover); if (n > MOVERS_MOST) Log("api: more than 256 moving command units, the rest is ignored\r\n"); for (DWORD i = 0; list && i < n && i < MOVERS_MOST; ++i) g_mover[i] = list[i]; Tell(); }
static void __cdecl MoverReset() { memset(g_mover, 0, sizeof g_mover); Tell(); }
bool CommandTypes() { return g_command; }

// Launchers with planned missile routes: TRouteLauncherDescriptor ( Unit = <unit>  Points = 5 ), one object per launcher.
static const int RACKS_MOST = 256; static BYTE* g_rack[RACKS_MOST];
static void TellRacks() { DWORD unit[RACKS_MOST], most[RACKS_MOST]; int n = 0; for (BYTE* o : g_rack) if (o && Rd((DWORD)o + 0x1c, unit + n, 4) && Rd((DWORD)o + 0x20, most + n, 4)) ++n; RouteSettings(unit, most, n); }
static void __cdecl RackDefaults(BYTE* o) { const DWORD d[2] = {0, 5}; memcpy(o + 0x1c, d, sizeof d); }
static void __cdecl RackDestroy(BYTE* o) { for (BYTE*& r : g_rack) if (r == o) { r = nullptr; TellRacks(); } }
static void __cdecl RackLoaded(BYTE** list, DWORD n) { memset(g_rack, 0, sizeof g_rack); if (n > RACKS_MOST) Log("api: more than 256 launchers with routes, the rest is ignored\r\n"); for (DWORD i = 0; list && i < n && i < RACKS_MOST; ++i) g_rack[i] = list[i]; TellRacks(); }
static void __cdecl RackReset() { memset(g_rack, 0, sizeof g_rack); TellRacks(); }

// Deck specs. A deck is a pair of two of these (TDeckPairDescriptor, below), or nothing. One TDeckSpecDescriptor per spec and side:
//     TDeckSpecDescriptor ( Side = 0 or 1  Place = 0, 1, 2  Type = <deck type>  Units = <spec name in the units>  Second = <deck category that stands for it as second spec> )
// Side 0 is the USA, 1 the USSR. The bonuses are those of the deck type in the game's own rules. A name has 64 bits, so it takes two numbers (Low, High).
static bool g_pairs;
static void __cdecl PairDefaults(BYTE* o) { memset(o + 0x1c, 0, sizeof(SpecRow)); }
static void __cdecl PairDestroy(BYTE*) { SpecSettings(nullptr, 0, nullptr, -1); }
static void __cdecl PairLoaded(BYTE** list, DWORD n) {
    static SpecRow row[SPECS_MOST]; int k = 0; for (DWORD i = 0; list && i < n && k < SPECS_MOST; ++i) if (list[i] && Rd((DWORD)list[i] + 0x1c, row + k, sizeof(SpecRow))) ++k;
    static DWORD before; if (!Falling(before, k)) Log("api: %d deck specs loaded\r\n", k); SpecSettings(row, k, nullptr, -1);
}
static void __cdecl PairReset() { SpecSettings(nullptr, 0, nullptr, -1); }
// The pairs: TDeckPairDescriptor ( Side = 0 or 1  First = 0  Second = 1  Type = <deck type made in the toolkit> ). First and Second are places of specs.
static void __cdecl TwoDefaults(BYTE* o) { memset(o + 0x1c, 0, sizeof(PairRow)); }
static void __cdecl TwoDestroy(BYTE*) { SpecSettings(nullptr, -1, nullptr, 0); }
static void __cdecl TwoLoaded(BYTE** list, DWORD n) {
    static PairRow row[PAIRS_MOST]; int k = 0; for (DWORD i = 0; list && i < n && k < PAIRS_MOST; ++i) if (list[i] && Rd((DWORD)list[i] + 0x1c, row + k, sizeof(PairRow))) ++k;
    static DWORD before; if (!Falling(before, k)) Log("api: %d deck pairs loaded\r\n", k); SpecSettings(nullptr, -1, row, k);
}
static void __cdecl TwoReset() { SpecSettings(nullptr, -1, nullptr, 0); }
bool SpecTypes() { return g_pairs; }

bool SchemaStart(const void* runtime) {
    static const Field FIELDS[5] = {{0x14, "Unit", 2, 28, 1}, {0x14, "Menu", 1, 32, 1}, {0x14, "First", 1, 36, 1}, {0x14, "Second", 1, 40, 1}, {0x14, "Third", 1, 44, 1}};
    static const Schema SCHEMA = {0x38, 0x10000, "wgrd.armory-loadout.v1", "TArmoryLoadoutDescriptor",
        "NRTTI_SCHEMA:wgrd.armory-loadout.v1:131545:TArmoryLoadoutDescriptor:Unit!@28=unit-ref,Menu!@32=u32,First!@36=u32,Second!@40=u32,Third!@44=u32",
        1, 131545, 0x30, FIELDS, 5, Defaults, Destroy, Loaded, Reset};
    RuntimeApi a; NdfApi n; if (!runtime) { Log("api: extension not loaded, using unit tags\r\n"); return false; }
    if (!Rd((DWORD)runtime, &a, sizeof a) || a.size < sizeof a || a.abi != 0x10000 || !Rd((DWORD)a.ndf, &n, sizeof n) || n.size < sizeof n || n.abi != 0x10000 || n.game != 131545) { Log("api: unknown extension version, not used\r\n"); return false; }
    static const Field AURA[4] = {{0x14, "Radius", 1, 28, 1}, {0x14, "Circle", 1, 32, 1}, {0x14, "Arrows", 1, 36, 1}, {0x14, "IconSize", 1, 40, 1}}, MOVER[1] = {{0x14, "Unit", 2, 28, 1}};
    static const Schema AURAS = {0x38, 0x10000, "wgrd.command-aura.v1", "TCommandAuraSettings",
        "NRTTI_SCHEMA:wgrd.command-aura.v1:131545:TCommandAuraSettings:Radius!@28=u32,Circle!@32=u32,Arrows!@36=u32,IconSize!@40=u32",
        1, 131545, 0x2c, AURA, 4, AuraDefaults, AuraDestroy, AuraLoaded, AuraReset};
    static const Schema MOVERS = {0x38, 0x10000, "wgrd.mobile-command.v1", "TMobileCommandDescriptor",
        "NRTTI_SCHEMA:wgrd.mobile-command.v1:131545:TMobileCommandDescriptor:Unit!@28=unit-ref",
        1, 131545, 0x20, MOVER, 1, MoverDefaults, MoverDestroy, MoverLoaded, MoverReset};
    static const Field PAIR[8] = {{0x14, "Side", 1, 28, 1}, {0x14, "Place", 1, 32, 1}, {0x14, "TypeLow", 1, 36, 1}, {0x14, "TypeHigh", 1, 40, 1}, {0x14, "UnitsLow", 1, 44, 1}, {0x14, "UnitsHigh", 1, 48, 1}, {0x14, "SecondLow", 1, 52, 1}, {0x14, "SecondHigh", 1, 56, 1}};
    static const Schema PAIRS = {0x38, 0x10000, "wgrd.deck-spec.v1", "TDeckSpecDescriptor",
        "NRTTI_SCHEMA:wgrd.deck-spec.v1:131545:TDeckSpecDescriptor:Side!@28=u32,Place!@32=u32,TypeLow!@36=u32,TypeHigh!@40=u32,UnitsLow!@44=u32,UnitsHigh!@48=u32,SecondLow!@52=u32,SecondHigh!@56=u32",
        1, 131545, 0x3c, PAIR, 8, PairDefaults, PairDestroy, PairLoaded, PairReset};
    static const Field TWO[5] = {{0x14, "Side", 1, 28, 1}, {0x14, "First", 1, 32, 1}, {0x14, "Second", 1, 36, 1}, {0x14, "TypeLow", 1, 40, 1}, {0x14, "TypeHigh", 1, 44, 1}};
    static const Schema TWOS = {0x38, 0x10000, "wgrd.deck-pair.v1", "TDeckPairDescriptor",
        "NRTTI_SCHEMA:wgrd.deck-pair.v1:131545:TDeckPairDescriptor:Side!@28=u32,First!@32=u32,Second!@36=u32,TypeLow!@40=u32,TypeHigh!@44=u32",
        1, 131545, 0x30, TWO, 5, TwoDefaults, TwoDestroy, TwoLoaded, TwoReset};
    int p = n.add(&PAIRS), t = n.add(&TWOS); g_pairs = !p && !t; Log("api: deck spec types %s (%d, %d)\r\n", g_pairs ? "registered" : "refused", p, t);
    int c = n.add(&AURAS), m = n.add(&MOVERS); g_command = !c && !m; Log("api: command unit types %s (%d, %d)\r\n", g_command ? "registered" : "refused", c, m);
    static const Field RACK[2] = {{0x14, "Unit", 2, 28, 1}, {0x14, "Points", 1, 32, 1}};
    static const Schema RACKS = {0x38, 0x10000, "wgrd.route-launcher.v1", "TRouteLauncherDescriptor",
        "NRTTI_SCHEMA:wgrd.route-launcher.v1:131545:TRouteLauncherDescriptor:Unit!@28=unit-ref,Points!@32=u32",
        1, 131545, 0x24, RACK, 2, RackDefaults, RackDestroy, RackLoaded, RackReset};
    const int q = n.add(&RACKS); Log("api: route launcher type %s (%d)\r\n", q ? "refused" : "registered", q);
    int e = n.add(&SCHEMA); Log(e ? "api: data type refused, code %d\r\n" : "api: data type registered\r\n", e); return e == 0;
}

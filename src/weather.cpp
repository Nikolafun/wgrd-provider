#include "common.h"
#include <vector>
#include "rain.h"
#include "lights.h"
#include "chutes.h"
#include "los.h"
// Time of day and weather. Picture only: the simulation is read, never changed, so it cannot disturb multiplayer.
// When a map is loaded the game copies one of its own light presets (sun, two back lights, ambient light, haze, fog) and a colour preset into two live
// objects that are read anew for every picture. This file blends between those presets while the battle runs and changes the sky mesh. The direction of the sun
// stays: whenever it changes, the shadow scene (791850) restarts all its prepared shadow pictures while it is being drawn, which the game does once per map only.
// The hour comes from the battle clock. The next weather comes from the places of all units, which are the same on every computer of the battle.
namespace weather {
static const DWORD APPLY_SLOT = 0x19c7e30u + 10 * 4, APPLY_FN = 0xe00180u, GONE_SLOT = 0x19c7e30u, GONE_FN = 0xdfeec0u, NAMES = 0x2003af4u, WORLD = 0x201d31cu, CLOCK = 0x201d318u;
enum { DAWN, DAWN_C, DAY, DAY_C, DUSK, DUSK_C, NIGHT, NIGHT_C, LOOKS };
static const char CLEAR_DAY[] = "morning"; static const char* const KEY[LOOKS] = {CLEAR_DAY, "morning_cloud", CLEAR_DAY, "cloudy", "sunset", "sunset_cloud", "night", "night_cloud"}; // sky meshes
static const char* const LIGHT[LOOKS] = {"RD_morning", "RD_morning_cloud", "RD_morning", "RD_Cloudy", "RD_Sunset", "RD_Sunset_cloudy", "RD_night", "RD_night_cloudy"};
struct Lamp { float color[3], way[3]; }; // the final colours: the game keeps the presets as hue and saturation, which cannot be blended
struct Look { Lamp lamp[3]; float ambient[3], haze[3], fog[3], mist[3], color[44]; }; static const int NUMBERS = sizeof(Look) / 4;
static Look P[LOOKS], g_map; static bool g_ready, g_on, g_live, g_sky = true, g_change = true, g_rains = true, g_cycle = true, g_dry; static float g_day = 1800; static int g_fire = 3;
static DWORD g_apply, g_light, g_color[2], g_mesh; static float g_hour, g_cloud, g_rain, g_cloud_to, g_rain_to, g_first_cloud; static bool g_restart; static int g_from = -1, g_shown = -1, g_last_draw = -1; static CRITICAL_SECTION g_lock;

static DWORD Find(const char* path) { // an object of the game's data by its name, 0 if there is none
    DWORD name[16]; const DWORD all = *(DWORD*)NAMES; if (!all) return 0;
    ((void* (__fastcall*)(void*, void*, const char*))0x54ec60u)(name, nullptr, path); const DWORD o = ((DWORD (__fastcall*)(DWORD, void*, void*))0x55e4c0u)(all, nullptr, name); ((void (__fastcall*)(void*))0x54fff0u)(name); return o;
}
static bool Read(DWORD light, DWORD color, Look& l) {
    DWORD part[3], haze, fog; if (!light || !color || *(DWORD*)light != 0x1956460u || *(DWORD*)color != 0x19d7900u) return false;
    for (int i = 0; i < 3; ++i) { part[i] = *(DWORD*)(light + 0xc + 4 * i); if (!part[i] || *(DWORD*)part[i] != 0x1956434u) return false; ((void (__fastcall*)(DWORD, void*, float*))0x6b1030u)(part[i], nullptr, l.lamp[i].color); memcpy(l.lamp[i].way, (void*)(part[i] + 0x34), 12); }
    ((void (__fastcall*)(DWORD, void*, float*))0x6b0e40u)(light, nullptr, l.ambient); haze = *(DWORD*)(light + 0x28); fog = *(DWORD*)(light + 0x2c); if (!haze || !fog) return false;
    memcpy(l.haze, (void*)(haze + 0xc), 12); memcpy(l.fog, (void*)(fog + 0xc), 12); memcpy(l.mist, (void*)(light + 0x30), 12); memcpy(l.color, (void*)(color + 0xc), sizeof l.color); return true;
}
// The haze is a layer on the ground: from high above the camera looks through all of it, from low above through little. In the morning presets that is a sixth of
// the picture in blue (measured), so the landscape changed its colour with the zoom. This keeps its strength (density x thickness) low in every light.
static const float HAZE = 8;
static void Write(const Look& l) {
    for (int i = 0; i < 3; ++i) { const DWORD p = *(DWORD*)(g_light + 0xc + 4 * i); memcpy((void*)(p + 0x1c), l.lamp[i].color, 12); if (i) memcpy((void*)(p + 0x34), l.lamp[i].way, 12); } // 0 is the sun: its direction is left alone
    memcpy((void*)(g_light + 0x4c), l.ambient, 12);
    float haze[3]; memcpy(haze, l.haze, 12); if (haze[2] > 1 && haze[0] * haze[2] > HAZE) haze[0] = HAZE / haze[2]; memcpy((void*)(*(DWORD*)(g_light + 0x28) + 0xc), haze, 12); memcpy((void*)(*(DWORD*)(g_light + 0x2c) + 0xc), l.fog, 12); memcpy((void*)(g_light + 0x30), l.mist, 12);
    for (DWORD o : g_color) if (o) memcpy((void*)(o + 0xc), l.color, sizeof l.color);
}
// The ground has two pictures: close to the camera a detailed one (crops, grass), farther away a baked one, and the baked one is greener. The game's ground shader fades from
// one to the other between 0.4 and 0.85 of the graphics value LevelBuild_Mid, so the fields changed their colour in the middle of the usual zoom. The value is made smaller:
// the detail is only drawn right below a very low camera (which costs less than before), everything else always has the same picture, and the sun gives it the warmer colour.
static const char GROUND[] = "$/GraphicOption/LevelBuild_Mid/Value"; static int g_ground = 45; static DWORD g_mid; static float g_mid_was;
// The scenery (houses, trees) takes its distances from the same values: with the smaller one its simple models began right in front of the camera. So the map's list of distances
// gets values of its own, a bit larger than the game's. Units keep the game's own distances.
static int g_lod = 100; static BYTE g_far[2][64]; static DWORD g_far_of[2]; static struct Changed { DWORD at, was, now; } g_changed[12]; static int g_changes; static DWORD g_far_world;
static void Point(DWORD at) { DWORD v; if (g_changes < 12 && Rd(at, &v, 4)) for (int i = 0; i < 2; ++i) if (v && v == g_far_of[i]) { g_changed[g_changes++] = {at, v, (DWORD)g_far[i]}; *(DWORD*)at = (DWORD)g_far[i]; return; } }
static void Scenery(bool on) {
    const DWORD world = *(DWORD*)WORLD; if (!on) { for (int i = 0; i < g_changes; ++i) { DWORD v; if (Rd(g_changed[i].at, &v, 4) && v == g_changed[i].now) *(DWORD*)g_changed[i].at = g_changed[i].was; } g_changes = 0; g_far_world = 0; return; }
    if (!world || world == g_far_world || !g_mid) return; g_far_world = world; g_changes = 0; const DWORD high = Find("$/GraphicOption/LevelBuild_High/Value"); if (!high || *(DWORD*)high != 0x193f1ccu) return;
    g_far_of[0] = g_mid; g_far_of[1] = high; for (int i = 0; i < 2; ++i) { memcpy(g_far[i], (void*)g_far_of[i], 32); *(float*)(g_far[i] + 0xc) = (i ? *(float*)(high + 0xc) : g_mid_was) * g_lod / 100; }
    static const char* const LEVEL[] = {"$/MapTerrain/DecorsHabilleur_LevelBuild/Mid", "$/MapTerrain/DecorsHabilleur_LevelBuild/High", "$/MapTerrain/DecorsHabilleur_LevelBuild_Landmark/UltraLow"};
    for (const char* name : LEVEL) { const DWORD o = Find(name); if (!o || *(DWORD*)o != 0x19c9d38u) continue; for (DWORD i = 8; i < 0x60; i += 4) { const DWORD v = *(DWORD*)(o + i); DWORD vt = 0; if (v && Rd(v, &vt, 4) && vt == 0x19c9d0cu) { for (DWORD k = 8; k < 0x18; k += 4) { DWORD list = 0; if (Rd(v + k, &list, 4) && list > 0x10000) for (int j = 0; j < 8; ++j) Point(list + 4 * j); } } else Point(o + i); } }
    static int said; if (++said <= 20) Log("scenery: %d distances changed, detailed up to %d, middle up to %d\r\n", g_changes, (int)*(float*)(g_far[1] + 0xc), (int)*(float*)(g_far[0] + 0xc));
}
static void Ground(bool on) {
    if (!g_mid) { const DWORD o = Find(GROUND); float v = 0; if (!o || *(DWORD*)o != 0x193f1ccu || (v = *(float*)(o + 0xc)) < 20000 || v > 1e6f) return; g_mid = o; g_mid_was = v; Log("ground: detail up to %d\r\n", (int)v); }
    const float want = g_mid_was * (on ? g_ground / 100.0f : 1); if (*(float*)(g_mid + 0xc) != want) *(float*)(g_mid + 0xc) = want; Scenery(on);
}
static void Mix(Look& out, const Look& a, const Look& b, float t) { const float *x = (const float*)&a, *y = (const float*)&b; float* z = (float*)&out; for (int i = 0; i < NUMBERS; ++i) z[i] = x[i] + (y[i] - x[i]) * t; }
static float Soft(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

// The night passes twice as fast as the day.
static const float RISE = 5, SET = 20, WHOLE = 15 + 9 * 0.5f; // hours of the day, and the length of a whole day counted in day hours
static float Later(float hour, float steps) { // steps: day hours
    while (steps > WHOLE) steps -= WHOLE;
    for (int i = 0; i < 4 && steps > 0; ++i) { const bool day = hour >= RISE && hour < SET; const float left = day ? SET - hour : hour >= SET ? 24 - hour + RISE : RISE - hour, cost = day ? left : left * 0.5f; if (steps < cost) { hour += day ? steps : steps * 2; steps = 0; } else { hour = day ? SET : RISE; steps -= cost; } if (hour >= 24) hour -= 24; }
    return hour;
}
static const struct { float at; int look; } PLAN[] = {{0, NIGHT}, {4.5f, NIGHT}, {6.5f, DAWN}, {9, DAY}, {16, DAY}, {18, DUSK}, {19.5f, DUSK}, {21.5f, NIGHT}, {24, NIGHT}};
static int Now(float hour, float cloud, float rain, Look& l) { // returns the sky that fits best
    int k = 0; while (k < 7 && hour >= PLAN[k + 1].at) ++k; const float t = Soft((hour - PLAN[k].at) / (PLAN[k + 1].at - PLAN[k].at)); const int a = PLAN[k].look, b = PLAN[k + 1].look;
    Look clear, grey; Mix(clear, P[a], P[b], t); Mix(grey, P[a + 1], P[b + 1], t); Mix(l, clear, grey, Soft(cloud));
    for (float& c : l.lamp[0].color) c *= 1 - 0.35f * rain; l.fog[0] *= 1 - 0.9f * rain; l.fog[1] += (290000 - l.fog[1]) * 0.8f * rain; l.fog[2] += (0.3f - l.fog[2]) * 0.8f * rain; /* wet haze: nearer and thicker */ l.color[13] += 0.18f * rain; l.color[12] *= 1 - 0.2f * rain; // Desaturation, SkyBrightness
    if (g_ground < 100) { l.lamp[0].color[0] *= 1.07f; l.lamp[0].color[2] *= 0.91f; } // see Ground
    return (t < 0.5f ? a : b) + (cloud > 0.5f);
}
static int g_want = -1; static float g_start;
static void Sky(int look) {
    if (!g_sky || !g_mesh || look == g_shown) return; const bool same = g_shown >= 0 && KEY[look] == KEY[g_shown]; g_shown = look; if (same) return; char path[80] = "$/M3D/GraphicSettings/sky_preset_RD_"; strcat(path, KEY[look]); if (!Find(path)) { Log("weather: no sky %s\r\n", KEY[look]); return; }
    DWORD fake[16] = {}, file[2] = {}; ((void* (__fastcall*)(DWORD*, void*, const char*))0x4e6b00u)(&fake[6], nullptr, path); // the game's own steps: name -> file -> mesh
    ((void* (__fastcall*)(DWORD*, void*, DWORD*))0xf1c5d0u)(fake, nullptr, file); if (file[0]) { struct { DWORD* at; int count; } list = {file, 1}; ((void (__fastcall*)(DWORD, void*, void*))0xe7ac90u)(g_mesh, nullptr, &list); }
    ((void (__fastcall*)(DWORD*))0x4fb080u)(file); ((void (__fastcall*)(DWORD*))0x4f9270u)(&fake[6]); static int said; if (++said <= 40) Log("weather: sky %s, hour %d\r\n", KEY[look], (int)g_hour);
}

// A map was loaded: the live objects hold its own look now.
typedef void (__fastcall *ApplyFn)(DWORD self, void*);
static void __fastcall Apply(DWORD self, void* edx) {
    ((ApplyFn)APPLY_FN)(self, edx); EnterCriticalSection(&g_lock); g_live = false; const DWORD set = *(DWORD*)(self + 0xc), light = *(DWORD*)(self + 0x10), near_ = *(DWORD*)(self + 0x14), far_ = *(DWORD*)(self + 0x18);
    const char* name = set ? ((const char* (__fastcall*)(DWORD))0x520290u)(set + 0xc) : nullptr; g_ready = name != nullptr;
    for (int i = 0; g_ready && i < LOOKS; ++i) { char a[96], b[96]; strcat(strcpy(a, "$/M3D/GraphicSettings/"), LIGHT[i]); strcat(strcpy(b, a), "_PostProcess"); strcat(a, "_light"); g_ready = Read(Find(a), Find(b), P[i]); if (!g_ready) Log("weather off: preset %s is not as expected\r\n", LIGHT[i]); }
    if (g_ready && !strstr(name, "showroom") && !strstr(name, "campagne") && Read(light, near_, g_map)) {
        g_apply = self; g_light = light; g_color[0] = near_; g_color[1] = far_ && *(DWORD*)far_ == 0x19d7900u ? far_ : 0; g_mesh = *(DWORD*)(self + 0x34); g_live = true; g_restart = true; g_from = -1; g_shown = -1; g_want = -1; g_last_draw = -1;
        g_start = strstr(name, "unset") ? 18.6f : strstr(name, "night") ? 21.6f : strstr(name, "orning") ? 7.0f : 11.0f; g_first_cloud = strstr(name, "loud") ? 1.0f : 0.0f; g_hour = g_start;
        static int said; if (++said <= 40) Log("weather: map light %s, starts at %d o'clock\r\n", strrchr(name, '/') ? strrchr(name, '/') + 1 : name, (int)g_start);
    }
    LeaveCriticalSection(&g_lock);
}
typedef DWORD (__fastcall *GoneFn)(DWORD self, void*, DWORD flags);
static DWORD __fastcall Gone(DWORD self, void* edx, DWORD flags) { EnterCriticalSection(&g_lock); if (self == g_apply) { g_live = false; g_apply = 0; Ground(false); } LeaveCriticalSection(&g_lock); return ((GoneFn)GONE_FN)(self, edx, flags); }

// The rain. The drops are worked out in rain.h and drawn with the game's own tool for soft rectangles, before everything else of the battle's interface: so they
// lie over the landscape and below the buttons. The camera hands out its matrix whenever it has changed.
static const DWORD CAMERA_VT = 0x195a6f0u, CAMERA_FN[2] = {0x5a3d50u, 0x5a3d00u}; static float g_view[16], g_time; static bool g_seen, g_fresh, g_drops; static DWORD g_clock, g_moved; static int g_step = -1; static HWND g_window;
// The lights need the place of the camera as well, so its matrix may not be the one of a mirror or of another screen: the last ones are kept, and the newest one that fits is taken.
static struct Eye { DWORD self, when; float m[16]; } g_eye[8]; static volatile LONG g_eyes; static bool g_lights;
static void Keep(DWORD self) { int k = 0; for (int i = 0; i < 8; ++i) { if (g_eye[i].self == self) { k = i; break; } if (g_eye[i].when < g_eye[k].when) k = i; } g_eye[k].self = self; memcpy(g_eye[k].m, (void*)(self + 0x10), 64); g_eye[k].when = (DWORD)InterlockedIncrement(&g_eyes); }
template <int N> static void __fastcall Camera(DWORD self, void* edx) { ((void (__fastcall*)(DWORD, void*))CAMERA_FN[N])(self, edx); memcpy(g_view, (void*)(self + 0x10), 64); g_seen = true; Keep(self); }
static float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static bool View(RainView& v) { // rows of the matrix from the world to the window: right, up, depth, distance. The distance row must have the length one
    float m[4][3]; for (int turned = 0; turned < 2; ++turned) {
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 3; ++c) m[r][c] = turned ? g_view[c * 4 + r] : g_view[r * 4 + c];
        const float n = Dot(m[3], m[3]), a = Dot(m[0], m[0]), b = Dot(m[1], m[1]), x = Dot(m[0], m[3]), y = Dot(m[1], m[3]);
        if (n > 0.98f && n < 1.02f && a > 0.05f && a < 400 && b > 0.05f && b < 400 && x * x < 0.0025f * a && y * y < 0.0025f * b) { memcpy(v.right, m[0], 12); memcpy(v.up, m[1], 12); memcpy(v.ahead, m[3], 12); return true; }
    }
    return false;
}
static bool Small(float v) { return v > -1.6f && v < 1.6f; }
static void Triangles(DWORD to, DWORD tool, float width, float height, const RainPoint* point, int points, const unsigned* number, int numbers) {
    if (!points) return; // as the tool itself does it (10df630): a layer below all that follows, the bag of triangles for this layer, room in it
    const DWORD stack = *(DWORD*)(to + 0x40); const float all[4] = {0, 0, width, height}; const DWORD layer = ((DWORD (__fastcall*)(DWORD, void*, DWORD, const float*, int))*(DWORD*)(*(DWORD*)stack + 0x28))(stack, nullptr, to, all, 1);
    const DWORD bags = ((DWORD (__fastcall*)(DWORD))0x10e2f90u)(stack), bag = *(DWORD*)((DWORD (__fastcall*)(DWORD, void*, DWORD, DWORD, int))0x10e3370u)(bags, nullptr, *(DWORD*)0x200e2a0u, *(DWORD*)(tool + 0xc), 4); if (!bag) return;
    struct { RainPoint* point; void* number; DWORD small_, base, id; } room = {}; ((void (__fastcall*)(DWORD, void*, void*, int, int, int, DWORD))**(DWORD**)bag)(bag, nullptr, &room, points, numbers, 2, layer); if (!room.point || !room.number) return;
    memcpy(room.point, point, points * sizeof(RainPoint));
    if (*(DWORD*)(to + 0x30)) { // three rows from the pixels of this part to the picture. A part that is shifted for itself is not for us, one that brings pixels to -1..1 is.
        const float* m = (const float*)to; const float a = m[3], b = m[7], c = m[0] * width + m[1] * height + m[3], d = m[4] * width + m[5] * height + m[7]; const bool use = Small(a) && Small(b) && Small(c) && Small(d) && (c - a > 1 || a - c > 1);
        static int said; if (++said <= 3) Log("overlay: corners go to %d,%d and %d,%d thousandths: %s\r\n", (int)(a * 1000), (int)(b * 1000), (int)(c * 1000), (int)(d * 1000), use ? "used" : "left alone");
        if (use) for (int i = 0; i < points; ++i) { const float x = point[i].x, y = point[i].y; room.point[i].x = m[0] * x + m[1] * y + m[3]; room.point[i].y = m[4] * x + m[5] * y + m[7]; room.point[i].z = m[8] * x + m[9] * y + m[11]; }
    }
    if (room.small_) for (int i = 0; i < numbers; ++i) ((WORD*)room.number)[i] = (WORD)(room.base + number[i]); else for (int i = 0; i < numbers; ++i) ((DWORD*)room.number)[i] = room.base + number[i];
}
static DWORD Tool() { static DWORD tool; if (!tool) { tool = Find("$/UserInterface/UIUniformAntiAliasedDrawer"); if (!tool || *(DWORD*)tool != 0x19eae7cu) { tool = 0; static int said; if (++said == 1) Log("rain: no drawing tool\r\n"); } } return tool; }
// ---- lights in towns ---- The places come from the map itself: in every step some places on a grid are asked for their kind of ground, and where it is "building" a light
// is put with some luck. It only reads, and nothing of the battle depends on it. The grid is walked in jumps, so all towns fill up evenly within the first minutes.
static Lamp3 g_lamp[LAMPS]; static int g_lamps, g_grid[2], g_all, g_jump; static float g_map0[2]; static DWORD g_lamp_world, g_grid_at; static const float GRID = 1900; static int g_kinds[256]; // what was found, for the log
static float GroundAt(const float* at) { return ((float (__fastcall*)(DWORD, void*, const float*, DWORD))0xbb0ec0u)(*(DWORD*)WORLD, nullptr, at, 0); }
// Found once, the lights of a map are kept in wgrd_data\\lights_<map>.bin; the number is made of the size of the map and its hills. Deleting these files is safe.
struct LampFile { DWORD sign, key, count; }; static DWORD g_lamp_key; static const DWORD LAMP_SIGN = 0x35504d4c;
static bool LampKept(bool write) {
    if (write && !g_lamps) return false; // nothing found: ask again next time
    wchar_t name[48], path[MAX_PATH]; wsprintfW(name, L"wgrd_data\\lights_%08x.bin", g_lamp_key); if (!Beside(name, path)) return false; DWORD n = 0; LampFile h = {LAMP_SIGN, g_lamp_key, (DWORD)g_lamps}; bool good = false;
    const HANDLE f = CreateFileW(path, write ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ, nullptr, write ? CREATE_ALWAYS : OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
    if (write) good = WriteFile(f, &h, sizeof h, &n, nullptr) && WriteFile(f, g_lamp, h.count * sizeof(Lamp3), &n, nullptr);
    else if (ReadFile(f, &h, sizeof h, &n, nullptr) && n == sizeof h && h.sign == LAMP_SIGN && h.key == g_lamp_key && h.count && h.count <= (DWORD)LAMPS && ReadFile(f, g_lamp, h.count * sizeof(Lamp3), &n, nullptr) && n == h.count * sizeof(Lamp3)) { g_lamps = (int)h.count; good = true; }
    CloseHandle(f); return good;
}
// The map answers with the key of a kind of ground (one bit). The object behind the key, a TGameplayTerrain, has its number SDBMask at +0x6c.
static DWORD GroundKind(DWORD key) {
    static struct { DWORD key, kind; } K[32]; static int n; static DWORD was; const DWORD all = *(DWORD*)0x2026174u; if (all != was) { was = all; n = 0; } for (int i = 0; i < n; ++i) if (K[i].key == key) return K[i].kind;
    DWORD kind = 0; const DWORD o = all ? ((DWORD (__fastcall*)(DWORD, void*, DWORD))0xab06f0u)(all, nullptr, key) : 0; if (!o || !Rd(o + 0x6c, &kind, 4) || kind > 255) kind = 0;
    static int said; if (++said <= 40) Log("  ground key %x is kind %d\r\n", key, kind); if (n < 32) K[n++] = {key, kind}; return kind;
}
static void LampStep() {
    const DWORD w = *(DWORD*)WORLD, land = w ? *(DWORD*)(w + 0x28) : 0; if (!g_lights || !land) return; static int last; const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); static LARGE_INTEGER every, a, b; static DWORD dice; if (!every.QuadPart) QueryPerformanceFrequency(&every);
    if (w != g_lamp_world || now < last) {
        g_lamps = 0; memset(g_kinds, 0, sizeof g_kinds); g_lamp_world = w; g_grid_at = 0; const float* m = (const float*)(land + 4); g_map0[0] = m[0]; g_map0[1] = m[1]; g_grid[0] = (int)((m[2] - m[0]) / GRID); g_grid[1] = (int)((m[3] - m[1]) / GRID); g_all = 0; dice = 12345;
        if (g_grid[0] > 10 && g_grid[1] > 10 && g_grid[0] < 4000 && g_grid[1] < 4000) { g_all = g_grid[0] * g_grid[1]; g_jump = (int)(g_all * 0.618f) | 1; for (;; g_jump += 2) { int x = g_all, y = g_jump; while (y) { const int t = x % y; x = y; y = t; } if (x == 1) break; } }
        g_lamp_key = 2166136261u; auto mix = [](float v) { const int i = (int)v; for (int k = 0; k < 4; ++k) g_lamp_key = (g_lamp_key ^ (i >> 8 * k & 0xff)) * 16777619u; }; for (int i = 0; i < 4; ++i) mix(m[i]);
        for (int i = 0; i < 400; ++i) { const float at[3] = {m[0] + (m[2] - m[0]) * (i % 20 + 0.5f) / 20, m[1] + (m[3] - m[1]) * (i / 20 + 0.5f) / 20, 0}; mix(GroundAt(at)); }
        if (g_all && LampKept(false)) { g_grid_at = g_all; Log("lights: %d in towns, known from an earlier battle\r\n", g_lamps); }
    }
    last = now; if ((int)g_grid_at >= g_all || g_lamps >= LAMPS) return; QueryPerformanceCounter(&a);
    do for (int i = 0; i < 64 && (int)g_grid_at < g_all && g_lamps < LAMPS; ++i, ++g_grid_at) {
        const int k = (int)((unsigned long long)g_grid_at * g_jump % g_all); auto luck = [&] { dice = dice * 1664525u + 1013904223u; return (dice >> 8) * (1 / 16777216.0f); };
        alignas(16) float at[4] = {g_map0[0] + (k % g_grid[0] + luck()) * GRID, g_map0[1] + (k / g_grid[0] + luck()) * GRID, 0, 0}; const float chance = luck(), up = luck(), own = luck(), hue = luck(); DWORD kind = 0;
        if (!((bool (__cdecl*)(const float*, DWORD*, DWORD, DWORD))0xaedbe0u)(at, &kind, 0, 0)) continue; kind = GroundKind(kind); ++g_kinds[kind]; if (kind != 46 && kind != 62 && kind != 66 && kind != 70 && kind != 74) continue; if (chance > 0.6f) continue; // the five heights of buildings
        { const float* m = (const float*)(land + 4); const float EDGE = 12000; if (at[0] < m[0] + EDGE || at[1] < m[1] + EDGE || at[0] > m[2] - EDGE || at[1] > m[3] - EDGE) continue; } // the rim of the map is marked as "building" too
        // the light is a window or a lamp at the wall: from the place in the house to the nearest edge in one of eight directions, then a step out
        auto tall = [&](float x, float y) { alignas(16) const float q[4] = {x, y, 0, 0}; DWORD k = 0; if (!((bool (__cdecl*)(const float*, DWORD*, DWORD, DWORD))0xaedbe0u)(q, &k, 0, 0)) return 0.0f; k = GroundKind(k); return k == 46 ? 5.0f : k == 62 ? 7.0f : k == 66 ? 9.0f : k == 70 ? 11.0f : k == 74 ? 20.0f : 0.0f; };
        static const float WAY[16][2] = {{1, 0}, {0.924f, 0.383f}, {0.707f, 0.707f}, {0.383f, 0.924f}, {0, 1}, {-0.383f, 0.924f}, {-0.707f, 0.707f}, {-0.924f, 0.383f}, {-1, 0}, {-0.924f, -0.383f}, {-0.707f, -0.707f}, {-0.383f, -0.924f}, {0, -1}, {0.383f, -0.924f}, {0.707f, -0.707f}, {0.924f, -0.383f}};
        const float high = tall(at[0], at[1]); int side = -1; float far_ = 99; for (int d = (int)(own * 7.99f), t = 0; t < 8; ++t, d = (d + 3) & 7) for (float m = 1; m < 16 && m < far_ - 1; m += 1.5f) if (tall(at[0] + WAY[2 * d][0] * m * LAMP_METRE, at[1] + WAY[2 * d][1] * m * LAMP_METRE) == 0) { far_ = m; side = 2 * d; break; } if (side < 0) continue;
        Lamp3 l; l.p[0] = at[0] + WAY[side][0] * (far_ + 0.3f) * LAMP_METRE; l.p[1] = at[1] + WAY[side][1] * (far_ + 0.3f) * LAMP_METRE; alignas(16) const float foot[4] = {l.p[0], l.p[1], 0, 0}; const float ground = GroundAt(foot), over = 2 + up * (high - 3.2f); l.p[2] = ground + over * LAMP_METRE;
        for (int d = 0; d < 16; ++d) { float steep = 0; static const float STEP[9] = {0.8f, 1.8f, 3, 4.5f, 6.5f, 9, 12, 17, 24}; for (float m : STEP) { const float h = tall(l.p[0] + WAY[d][0] * m * LAMP_METRE, l.p[1] + WAY[d][1] * m * LAMP_METRE); if (h > over && (h - over) / m > steep) steep = (h - over) / m; } l.wall[d] = (unsigned char)(steep * 32 > 255 ? 255 : steep * 32); }
        l.own = (unsigned char)(own * 255); l.hue = hue < 0.5f ? 0 : hue < 0.72f ? 1 : hue < 0.9f ? 2 : 3; l.seen = 128; g_lamp[g_lamps] = l; ++g_lamps;
    } while ((int)g_grid_at < g_all && g_lamps < LAMPS && (QueryPerformanceCounter(&b), (b.QuadPart - a.QuadPart) * 1000 / every.QuadPart < (LampShare(g_hour) > 0 ? 25 : 3))); // on a map that starts at night they are wanted at once
    if ((int)g_grid_at >= g_all || g_lamps >= LAMPS) { g_grid_at = g_all; LampKept(true); static int said; if (++said <= 40) Log("lights: %d in towns, %d of %d places asked, step %d\r\n", g_lamps, (int)g_grid_at, g_all, now); if (said <= 40) for (int i = 0; i < 256; ++i) if (g_kinds[i] > g_all / 2000) Log("  ground %d: %d\r\n", i, g_kinds[i]); }
}
static bool Seen(LampView& v, float* eye) { // the newest camera that stands above the map; eye: its place
    int order[8]; for (int i = 0; i < 8; ++i) { order[i] = i; for (int k = i; k && g_eye[order[k]].when > g_eye[order[k - 1]].when; --k) { const int t = order[k]; order[k] = order[k - 1]; order[k - 1] = t; } }
    const float* m = (const float*)(*(DWORD*)(*(DWORD*)WORLD + 0x28) + 4);
    for (int o : order) { if (!g_eye[o].self) continue; float M[16]; memcpy(M, g_eye[o].m, 64); for (int turned = 0; turned < 2; ++turned) {
        float R[4][4]; for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) R[r][c] = turned ? M[c * 4 + r] : M[r * 4 + c]; const float n = Dot(R[3], R[3]), p = Dot(R[0], R[0]), q = Dot(R[1], R[1]), x = Dot(R[0], R[3]), y = Dot(R[1], R[3]), z = Dot(R[0], R[1]);
        if (!(n > 0.98f && n < 1.02f && p > 0.05f && p < 400 && q > 0.05f && q < 400 && x * x < 0.0025f * p && y * y < 0.0025f * q && z * z < 0.0025f * p * q)) continue; const float wide = v.width / v.height, is = q / p / (wide * wide); if (is < 0.9f || is > 1.1f) continue;
        for (int k = 0; k < 3; ++k) eye[k] = -(R[0][k] * R[0][3] / p + R[1][k] * R[1][3] / q + R[3][k] * R[3][3] / n); if (!(eye[0] > m[0] - 6e5f && eye[0] < m[2] + 6e5f && eye[1] > m[1] - 6e5f && eye[1] < m[3] + 6e5f && eye[2] < 6e6f && eye[2] > GroundAt(eye))) continue;
        memcpy(v.right, R[0], 16); memcpy(v.up, R[1], 16); memcpy(v.away, R[3], 16); return true;
    } }
    return false;
}
bool Lit() { return g_on && g_live && g_lights && LampShare(g_hour) > 0; }
// The lights are drawn over the finished picture, so what stands before them is worked out here: the houses (see wall in lights.h) and the units, as a few boxes each.
static bool Before(const float* p, const float* way, const float (*box)[6], int boxes) { // p, way: in the unit's own directions, way from the light to the eye
    for (int b = 0; b < boxes; ++b) { float in = 0, out = 1; for (int k = 0; k < 3 && in <= out; ++k) { const float lo = box[b][k] - p[k], hi = box[b][3 + k] - p[k]; if (way[k] > -1 && way[k] < 1) { if (lo > 0 || hi < 0) out = -1; continue; } float s = lo / way[k], t = hi / way[k]; if (s > t) { const float q = s; s = t; t = q; } if (s > in) in = s; if (t < out) out = t; } if (in <= out) return true; } return false;
}
static void Clear_(unsigned char* clear, int count, const LampView& v, const float* eye) {
    static const float M = LAMP_METRE, T22 = 0.1989f, T67 = 0.6682f, T112 = 1.4966f, T157 = 5.0273f; // tangents of 11.25, 33.75, 56.25 and 78.75 degrees: borders of the 16 directions
    for (int i = 0; i < count; ++i) { const Lamp3& l = g_lamp[i]; const float x = eye[0] - l.p[0], y = eye[1] - l.p[1], z = eye[2] - l.p[2], u = x < 0 ? -x : x, w = y < 0 ? -y : y; int d = w < T22 * u ? 0 : w < T67 * u ? 1 : w < T112 * u ? 2 : w < T157 * u ? 3 : 4; if (x < 0) d = 8 - d; if (y < 0) d = (16 - d) & 15; const float steep = l.wall[d] / 32.0f; clear[i] = z > 0 && z * z >= steep * steep * (x * x + y * y); }
    static Solid s[128]; float part; const int n = SolidsAt(s, 128, part); static const float BOX[4][3][6] = { // from, to: along the nose, to the side, up; metres
        {{-3.6f, -1.7f, 0, 3.6f, 1.7f, 2.5f}}, {{-7, -1.2f, -0.5f, 4.5f, 1.2f, 3}}, {{-8.5f, -1.2f, -1.3f, 9, 1.2f, 1.6f}, {-3, -9, -0.5f, 1.8f, 9, 0.8f}, {-8.5f, -3.5f, 0, -5.5f, 3.5f, 1.2f}}, {{-17, -2.4f, -2.4f, 15, 2.4f, 2.6f}, {-3, -20, 0.5f, 3, 20, 2.6f}, {-17, -8, 0, -12, 8, 2.5f}}}; static const int BOXES[4] = {1, 1, 3, 3}; static const float WIDE[4] = {4.5f, 8, 13, 26};
    for (int k = 0; k < n; ++k) {
        const Solid& o = s[k]; float p[3]; for (int e = 0; e < 3; ++e) p[e] = o.from[e] + (o.to[e] - o.from[e]) * part; const float d = v.away[0] * p[0] + v.away[1] * p[1] + v.away[2] * p[2] + v.away[3]; if (d < 1500) continue;
        const float hw = v.width / 2, hh = v.height / 2, X = hw + hw * (v.right[0] * p[0] + v.right[1] * p[1] + v.right[2] * p[2] + v.right[3]) / d, Y = hh - hh * (v.up[0] * p[0] + v.up[1] * p[1] + v.up[2] * p[2] + v.up[3]) / d, R = WIDE[o.kind] * M * hh * RainRoot(v.up[0] * v.up[0] + v.up[1] * v.up[1] + v.up[2] * v.up[2]) / d; if (R < 7 || X < -R || Y < -R || X > v.width + R || Y > v.height + R) continue; // too small to be noticed, or not on the screen
        float f[3] = {o.nose[0], o.nose[1], o.nose[2]}; const float flat = RainRoot(f[0] * f[0] + f[1] * f[1]); if (!(flat > 0.05f)) continue; const float r[3] = {-f[1] / flat, f[0] / flat, 0}, up[3] = {-f[2] * f[0] / flat, -f[2] * f[1] / flat, flat}; float box[3][6]; for (int b = 0; b < BOXES[o.kind]; ++b) for (int e = 0; e < 6; ++e) box[b][e] = BOX[o.kind][b][e] * M;
        for (int i = 0; i < count; ++i) { if (!clear[i]) continue; const Lamp3& l = g_lamp[i]; const float q = v.away[0] * l.p[0] + v.away[1] * l.p[1] + v.away[2] * l.p[2] + v.away[3]; if (q < d - 3000 || q < 3000) continue; const float x = hw + hw * (v.right[0] * l.p[0] + v.right[1] * l.p[1] + v.right[2] * l.p[2] + v.right[3]) / q - X, y = hh - hh * (v.up[0] * l.p[0] + v.up[1] * l.p[1] + v.up[2] * l.p[2] + v.up[3]) / q - Y; if (x * x + y * y > R * R) continue;
            const float a[3] = {l.p[0] - p[0], l.p[1] - p[1], l.p[2] - p[2]}, w[3] = {eye[0] - l.p[0], eye[1] - l.p[1], eye[2] - l.p[2]}; const float at[3] = {Dot(a, f), Dot(a, r), Dot(a, up)}, way[3] = {Dot(w, f), Dot(w, r), Dot(w, up)}; if (Before(at, way, box, BOXES[o.kind])) clear[i] = 0; }
    }
}
static void Lamps(DWORD to) {
    static RainPoint point[LAMPS_SHOWN * LAMP_POINTS]; static unsigned number[LAMPS_SHOWN * LAMP_NUMBERS]; static int turn, said; const float share = LampShare(g_hour); const int count = g_lamp_world == *(DWORD*)WORLD ? g_lamps : 0; RECT r; if (share <= 0 || !count || !g_window || !GetClientRect(g_window, &r) || r.right < 300 || r.bottom < 200) return;
    const DWORD tool = Tool(); LampView v; v.width = (float)r.right; v.height = (float)r.bottom; float eye[3]; if (!tool) return; if (!Seen(v, eye)) { if (++said <= 3) Log("lights: no camera fits\r\n"); return; }
    turn = (turn + 1) % 24; for (int i = turn; i < count; i += 24) { // is a hill in the way? One light in 24 for every picture, so it takes a moment and goes softly
        Lamp3& l = g_lamp[i]; const float d = v.away[0] * l.p[0] + v.away[1] * l.p[1] + v.away[2] * l.p[2] + v.away[3]; bool open = TownState(l.p[0], l.p[1]) != 2; /* no lights where the houses are gone */ if (d < 3000 && open) continue;
        for (int k = 1; k < 9 && open; ++k) { const float f = k * k / 81.0f * 0.98f + 0.01f, at[3] = {l.p[0] + (eye[0] - l.p[0]) * f, l.p[1] + (eye[1] - l.p[1]) * f, l.p[2] + (eye[2] - l.p[2]) * f}; if (GroundAt(at) > at[2]) open = false; }
        const int s = l.seen + (open ? 90 : -90); l.seen = (unsigned char)(s < 0 ? 0 : s > 255 ? 255 : s);
    }
    static unsigned char clear[LAMPS]; Clear_(clear, count, v, eye); int wanted; const int n = LampBuild(g_lamp, count, v, share, 1 - 0.35f * g_rain, clear, point, number, wanted); Triangles(to, tool, v.width, v.height, point, n * LAMP_POINTS, number, n * LAMP_NUMBERS);
    static DWORD told; const DWORD now = GetTickCount(); if (now - told > 30000) { told = now; Log("lights: %d of %d drawn, %d on the screen, camera %d,%d,%d\r\n", n, count, wanted, (int)eye[0], (int)eye[1], (int)eye[2]); }
}
// ---- line of sight, while Alt is held ---- see los.h. The grid is read from the map once, in the simulation's thread as with the lights, a few milliseconds per step, first around the mouse, and then kept in
// wgrd_data\\sight_<map>.bin. It only reads, and nothing of the battle depends on it. Smoke is not in it, and what the player's units really see is still up to the game.
static LosMap g_los; static short* g_los_ground; static unsigned char *g_los_top, *g_los_done; static int g_los_tiles[2], g_los_left, g_los_next; static DWORD g_los_world; static volatile bool g_los_held, g_los_full; static float g_los_at[2]; static const int TILE = 32;
struct LosFile { DWORD sign, key; int nx, ny; float cell; }; static const DWORD LOS_SIGN = 0x33534f4c;
static bool LosKept(bool write) {
    wchar_t name[48], path[MAX_PATH]; wsprintfW(name, L"wgrd_data\\sight_%08x.bin", g_lamp_key); if (!Beside(name, path)) return false; DWORD n = 0; const DWORD all = g_los.nx * g_los.ny; LosFile h = {LOS_SIGN, g_lamp_key, g_los.nx, g_los.ny, g_los.cell}, was; bool good = false;
    const HANDLE f = CreateFileW(path, write ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ, nullptr, write ? CREATE_ALWAYS : OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
    if (write) good = WriteFile(f, &h, sizeof h, &n, nullptr) && WriteFile(f, g_los_ground, all * 2, &n, nullptr) && WriteFile(f, g_los_top, all, &n, nullptr);
    else good = ReadFile(f, &was, sizeof was, &n, nullptr) && n == sizeof was && !memcmp(&was, &h, sizeof h) && ReadFile(f, g_los_ground, all * 2, &n, nullptr) && n == all * 2 && ReadFile(f, g_los_top, all, &n, nullptr) && n == all;
    CloseHandle(f); if (write && !good) DeleteFileW(path); return good;
}
static unsigned char LosTop(const float* at) { // what stands here? From the game's own table of grounds: height, whether it blocks the view, how well it hides
    static struct { DWORD key; unsigned char top; } K[40]; static int n; static DWORD was; const DWORD all = *(DWORD*)0x2026174u; DWORD key = 0; DestructTruth(true); const bool got = all && ((bool (__cdecl*)(const float*, DWORD*, DWORD, DWORD))0xaedbe0u)(at, &key, 0, 0); DestructTruth(false); if (!got) return 0; if (all != was) { was = all; n = 0; }
    for (int i = 0; i < n; ++i) if (K[i].key == key) return K[i].top; const DWORD o = ((DWORD (__fastcall*)(DWORD, void*, DWORD))0xab06f0u)(all, nullptr, key); BYTE b[0x70]; unsigned char top = 0; int kind = 0; float raw = 0, cover = 0;
    if (o && Rd(o, b, sizeof b)) { const float high = *(float*)(b + 0x48) / LOS_METRE, hides = *(float*)(b + 0xc); kind = *(int*)(b + 0x6c); raw = *(float*)(b + 0x48); cover = hides; if (high > 1 && high < 60 && kind != 132 && kind != 140 && kind != 148) top = b[0x56] ? (unsigned char)(128 + high * 2) : hides >= 4 ? (unsigned char)(high * 2) : 0; } // 132, 140, 148: smoke
    static int said; if (++said <= 60) Log("  sight: ground %d, height %d, hides %d of 100, %d half metres%s\r\n", kind, (int)raw, (int)(cover * 100), top & 127, top & 128 ? ", a wall" : ""); if (n < 40) K[n++] = {key, top}; return top;
}
static unsigned char LosTown(const float* at, float off) { // in a town block a field is a wall if houses cover a good part of it: most are narrower than a field, its middle alone would miss them
    const unsigned char mid = LosTop(at); if (!TownAt(at)) return mid; int walls = mid & 128 ? 1 : 0; unsigned char high = mid & 128 ? mid : 0;
    for (int k = 0; k < 4; ++k) { alignas(16) const float p[4] = {at[0] + (k & 1 ? off : -off), at[1] + (k & 2 ? off : -off), 0, 0}; const unsigned char t = LosTop(p); if (t & 128) { ++walls; if (t > high) high = t; } }
    return walls >= 2 ? high : mid & 128 ? 0 : mid;
}
static void LosStep() {
    const DWORD w = *(DWORD*)WORLD, land = w ? *(DWORD*)(w + 0x28) : 0; if (!g_lights || !land || g_lamp_world != w) return; static LARGE_INTEGER every, a, b; if (!every.QuadPart) QueryPerformanceFrequency(&every);
    if (g_los_world != w) { // a new map. The picture is drawn between two steps, never at the same time as this; g_los_full and the unknown cells keep it away until the grid is there
        g_los_world = 0; g_los_full = false; if (g_los_ground) { VirtualFree(g_los_ground, 0, MEM_RELEASE); g_los_ground = nullptr; } const float* m = (const float*)(land + 4); float cell = 1100; int nx, ny;
        for (;; cell *= 1.15f) { nx = (int)((m[2] - m[0]) / cell); ny = (int)((m[3] - m[1]) / cell); if ((double)nx * ny < 2.6e6) break; } if (nx < 64 || ny < 64) return;
        const DWORD all = nx * ny; g_los_tiles[0] = (nx + TILE - 1) / TILE; g_los_tiles[1] = (ny + TILE - 1) / TILE; g_los_left = g_los_tiles[0] * g_los_tiles[1]; g_los_next = 0; g_los_ground = (short*)VirtualAlloc(nullptr, all * 3 + g_los_left, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); if (!g_los_ground) return;
        g_los_top = (unsigned char*)(g_los_ground + all); g_los_done = g_los_top + all; g_los = {g_los_ground, g_los_top, nx, ny, m[0], m[1], cell}; const bool kept = LosKept(false); if (kept) { g_los_left = 0; g_los_full = true; } else for (DWORD i = 0; i < all; ++i) g_los_ground[i] = LOS_NONE;
        g_los_world = w; Log("sight: grid %d x %d, cell %d, %s\r\n", nx, ny, (int)cell, kept ? "known from an earlier battle" : "new"); if (kept) DestructAgain();
    }
    if (!g_los_left) return; if (!g_los_held && (int)g_grid_at < g_all && g_lamps < LAMPS) return; // the lights first
    QueryPerformanceCounter(&a); const int most = g_los_held ? 40 : 8; static int steps, spent; ++steps;
    do {
        int t = -1; if (g_los_held) { // the nearest unknown tile
            const int cx = (int)((g_los_at[0] - g_los.x0) / g_los.cell) / TILE, cy = (int)((g_los_at[1] - g_los.y0) / g_los.cell) / TILE, wide = (int)(LOS_REACH / g_los.cell) / TILE + 2; int best = 1 << 30;
            for (int y = cy - wide; y <= cy + wide; ++y) for (int x = cx - wide; x <= cx + wide; ++x) if (x >= 0 && y >= 0 && x < g_los_tiles[0] && y < g_los_tiles[1] && !g_los_done[y * g_los_tiles[0] + x]) { const int d = (x - cx) * (x - cx) + (y - cy) * (y - cy); if (d < best) { best = d; t = y * g_los_tiles[0] + x; } }
        }
        if (t < 0) { while (g_los_next < g_los_tiles[0] * g_los_tiles[1] && g_los_done[g_los_next]) ++g_los_next; if (g_los_next >= g_los_tiles[0] * g_los_tiles[1]) { g_los_left = 0; break; } t = g_los_next; }
        const int x0 = t % g_los_tiles[0] * TILE, y0 = t / g_los_tiles[0] * TILE; for (int y = y0; y < y0 + TILE && y < g_los.ny; ++y) for (int x = x0; x < x0 + TILE && x < g_los.nx; ++x) {
            alignas(16) float at[4] = {g_los.x0 + (x + 0.5f) * g_los.cell, g_los.y0 + (y + 0.5f) * g_los.cell, 0, 0}; const float g = GroundAt(at) / 16; const int i = y * g_los.nx + x; g_los_top[i] = LosTown(at, g_los.cell * 0.3f); g_los_ground[i] = (short)(g < -32000 ? -32000 : g > 32000 ? 32000 : g); }
        g_los_done[t] = 1; --g_los_left; QueryPerformanceCounter(&b);
    } while (g_los_left > 0 && (b.QuadPart - a.QuadPart) * 1000 / every.QuadPart < most);
    QueryPerformanceCounter(&b); spent += (int)((b.QuadPart - a.QuadPart) * 1000 / every.QuadPart); if (!g_los_left) { g_los_full = true; const bool kept = LosKept(true); Log("sight: grid ready after %d steps, %d ms%s\r\n", steps, spent, kept ? ", kept" : ""); steps = spent = 0; DestructAgain(); }
}
// A wood or houses are gone here: the tool sees the open ground at once. The map in the file stays the untouched one.
static void Gone_(float x, float y, float half, bool wall) {
    if (!g_los_full || g_los_world != *(DWORD*)WORLD) return; const int x0 = (int)((x - half - g_los.x0) / g_los.cell + 0.5f), x1 = (int)((x + half - g_los.x0) / g_los.cell + 0.5f), y0 = (int)((y - half - g_los.y0) / g_los.cell + 0.5f), y1 = (int)((y + half - g_los.y0) / g_los.cell + 0.5f);
    for (int j = y0 < 0 ? 0 : y0; j < y1 && j < g_los.ny; ++j) for (int i = x0 < 0 ? 0 : x0; i < x1 && i < g_los.nx; ++i) if (unsigned char& t = g_los_top[j * g_los.nx + i]; ((t & 128) != 0) == wall) t = 0;
}
static DWORD Stick(const LampView& v, float mx, float my, DWORD held, float* spot) { // the player's own unit on the ground next to the mouse, 0 none. Only own ones: nothing here tells where the enemy is
    static OwnUnit u[1024]; const int n = OwnUnits(u, 1024); int best = -1; float close = 1; for (int i = 0; i < n; ++i) { const float *q = u[i].p, g = LosHeight(g_los, q[0], q[1]); if (g < -1e8f || q[2] - g > 12 * LOS_METRE) continue; // it flies
        const float d = v.away[0] * q[0] + v.away[1] * q[1] + v.away[2] * g + v.away[3]; if (d < 3000) continue; const float x = v.width / 2 * (1 + (v.right[0] * q[0] + v.right[1] * q[1] + v.right[2] * g + v.right[3]) / d) - mx, y = v.height / 2 * (1 - (v.up[0] * q[0] + v.up[1] * q[1] + v.up[2] * g + v.up[3]) / d) - my;
        const float up = y - v.height * 0.045f, off = y * y < up * up ? y : up, most = v.height * (u[i].id == held ? 0.055f : 0.035f), part = (x * x + off * off) / (most * most); /* on the unit or on its label above it */ if (part < close) { close = part; best = i; } }
    if (best < 0) return 0; spot[0] = u[best].p[0]; spot[1] = u[best].p[1]; return u[best].id;
}
// What belongs to a unit: rings for the ranges of its weapons (white: ground, blue: only helicopters or planes) around the middle of the disc, and the ruler: from the selected unit to the mouse, or, with nothing selected, from the
// place where Alt was pressed. The numbers are metres as the armory shows them.
static const float METRE = 74.286f; static bool g_ruler = true;
static void Number_(DWORD to, float x, float y, const LampView& v, const char* t, DWORD color) { int n = 0; while (t[n]) ++n; float dot = (float)(int)(v.height / 720 + 0.5f); if (dot < 1) dot = 1; const float w = (n * 6 - 1) * dot; x -= w / 2; y -= 4 * dot; Bar(to, x - 3 * dot, y - 2 * dot, x + w + 3 * dot, y + 9 * dot, 0xb0000000); Words(to, x, y, dot, t, color); }
static void Measures(DWORD to, DWORD tool, const LampView& v, const float* middle, DWORD held, const float* mouse, bool fresh, float show, int inside) {
    static OwnUnit own[1024], picked[64]; static RainPoint point[9000]; static unsigned number[13500]; static float start[2]; if (fresh) { start[0] = mouse[0]; start[1] = mouse[1]; } LosPen pen = {g_los, v, show, point, number, 9000, 0, 0}; const float wide = v.height / 720 < 1.5f ? 1.5f : v.height / 720;
    const OwnUnit *with = nullptr, *from = nullptr; if (held) { const int n = OwnUnits(own, 1024); for (int i = 0; i < n; ++i) if (own[i].id == held) with = &own[i]; } const int n = PickedUnits(picked, 64); float close = 1e30f;
    for (int i = 0; i < n; ++i) { const float dx = picked[i].p[0] - mouse[0], dy = picked[i].p[1] - mouse[1], d = dx * dx + dy * dy; if (picked[i].id != held && d < close) { close = d; from = &picked[i]; } } if (!with && n) with = from ? from : &picked[0];
    struct { float at[2]; char t[80]; DWORD c; } label[9]; int labels = 0; static const float WHITE[4] = {255, 255, 255, 0.85f}, BLUE[4] = {110, 200, 255, 0.85f}, YELLOW[4] = {255, 235, 90, 0.95f}; static const char* const AFTER[3] = {" M", " M HELI", " M AIR"};
    if (with) for (int i = 0; i < with->ranges; ++i) { const int air = with->air[i]; auto& l = label[labels]; if (LosRing(pen, middle[0], middle[1], with->range[i], wide, air ? BLUE : WHITE, l.at)) { char one[24], two[24]; const int a1 = ShellName(with->shell[i][0], one, 24), a2 = ShellName(with->shell[i][1], two, 24); wsprintfA(l.t, "%d%s%s%s%s%s", (int)(with->range[i] / METRE + 0.5f), AFTER[air], a1 || a2 ? "  " : "", one, a1 && a2 ? " / " : "", two); l.c = air ? 0xff6ec8ff : 0xffffffff;
        const float row = 13 * (float)(int)(v.height / 720 + 0.5f < 1 ? 1 : v.height / 720 + 0.5f); if (labels && l.at[1] - label[labels - 1].at[1] < row) l.at[1] = label[labels - 1].at[1] + row; /* rings close to each other: one name under the other */ ++labels; } }
    const float a[2] = {from ? from->p[0] : start[0], from ? from->p[1] : start[1]}, dx = mouse[0] - a[0], dy = mouse[1] - a[1], far_ = RainRoot(dx * dx + dy * dy) / METRE; if (g_ruler && far_ > 60) { LosLine(pen, a, mouse, wide * 1.5f, YELLOW); auto& l = label[labels]; if (LosScreen(g_los, v, mouse[0], mouse[1], l.at)) { l.at[1] -= v.height * 0.03f; wsprintfA(l.t, "%d M", (int)(far_ + 0.5f)); l.c = 0xffffeb5a; ++labels; } }
    if (inside) { auto& l = label[labels]; if (LosScreen(g_los, v, middle[0], middle[1], l.at)) { l.at[1] += v.height * 0.03f; wsprintfA(l.t, inside == 1 ? "SQUAD INSIDE" : "FROM THE STREET"); l.c = inside == 1 ? 0xffa0f090 : 0xffffffff; ++labels; } }
    if (pen.numbers) Triangles(to, tool, v.width, v.height, point, pen.points, number, pen.numbers); if (show > 0.6f) for (int i = 0; i < labels; ++i) Number_(to, label[i].at[0], label[i].at[1], v, label[i].t, label[i].c);
}
// The town block at this place, if it still stands. Its fields are looked up once, when another block comes under the mouse.
static const LosHome* HomeAt(const float* at) {
    static LosHome h = {-1}; static DWORD world; static int changes; const GoneMap g = WhatIsGone(); int id = -1; if (TownState(at[0], at[1]) == 1) id = TownId(at[0], at[1]); if (id < 0) return nullptr; if (id == h.id && world == g_los_world && changes == g.changes) return h.any ? &h : nullptr;
    h.id = id; world = g_los_world; changes = g.changes; h.any = false; memset(h.in, 0, sizeof h.in); h.x = (int)((at[0] - g_los.x0) / g_los.cell) - 64; h.y = (int)((at[1] - g_los.y0) / g_los.cell) - 64; double sum[2] = {}; int n = 0;
    for (int j = 0; j < 128; j += 2) for (int i = 0; i < 128; i += 2) { const float x = g_los.x0 + (h.x + i + 1) * g_los.cell, y = g_los.y0 + (h.y + j + 1) * g_los.cell; if (TownId(x, y) != id) continue; sum[0] += x; sum[1] += y; ++n; for (int v = j - 1; v < j + 3; ++v) for (int u = i - 1; u < i + 3; ++u) if (u >= 0 && v >= 0 && u < 128 && v < 128) h.in[v][u] = 1; }
    if (n) { h.middle[0] = (float)(sum[0] / n); h.middle[1] = (float)(sum[1] / n); h.any = true; } static int said; if (++said <= 20) Log("sight: from inside town block %d, %d fields\r\n", id, n * 4); return h.any ? &h : nullptr;
}
// Two short presses one after the other: with the place on a town block, the view of a squad inside or the one from the street. Kept in options.txt.
static bool g_inside = true, g_inside_new;
// The key: held, the tool is there as long as the key is down. A short press leaves it on, the next short press takes it away.
static bool SightKey(DWORD now) {
    static bool down, spoiled, stays; static DWORD since, world, tapped; DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); const bool here = pid == GetCurrentProcessId(); const int k = KeyOf(KEY_SIGHT); if (world != g_los_world || !k) { world = g_los_world; stays = false; } if (!g_los_world || g_los_world != *(DWORD*)WORLD) return false;
    const bool is = here && k && GetAsyncKeyState(k) < 0; if (is && !down) { since = now; spoiled = false; } if (is && k == VK_MENU && (GetAsyncKeyState(VK_CONTROL) < 0 || GetAsyncKeyState(VK_TAB) < 0 || GetAsyncKeyState(VK_F4) < 0)) spoiled = true; if (!here) spoiled = true; // Alt + another key is something else
    if (!is && down && !spoiled && now - since < 300) { if (tapped && now - tapped < 400) { g_inside = !g_inside; g_inside_new = true; stays = true; tapped = 0; } else { stays = !stays; tapped = now; } static int said; if (++said <= 40) Log("sight: %s, %s\r\n", stays ? "stays on" : "off", g_inside ? "from inside houses" : "from the street"); } down = is; return here && (stays || (is && !spoiled && now - since > 90));
}
static void Sight(DWORD to) { // interface thread, in every picture
    static float show, at[2]; static DWORD held; static DWORD last; static bool drawn; static int said; const DWORD now = GetTickCount(), past = now - last; last = now; const bool on = SightKey(now);
    g_los_held = on; if (!g_los_world || g_los_world != *(DWORD*)WORLD) { show = 0; drawn = false; held = 0; return; } if (!on && show <= 0) { drawn = false; held = 0; return; }
    RECT r; POINT p; if (!g_window || !GetClientRect(g_window, &r) || r.right < 300 || r.bottom < 200) return; LampView v; v.width = (float)r.right; v.height = (float)r.bottom; float eye[3]; const DWORD tool = Tool(); if (!tool || !Seen(v, eye)) { if (on && ++said <= 3) Log("sight: no camera fits\r\n"); return; }
    static float mouse[2]; static const LosHome *home, *block; const bool before = drawn; float spot[2]; if (on && GetCursorPos(&p) && ScreenToClient(g_window, &p) && LosSpot(g_los, v, eye, (float)p.x, (float)p.y, spot)) { mouse[0] = spot[0]; mouse[1] = spot[1]; held = Stick(v, (float)p.x, (float)p.y, held, spot); block = HomeAt(spot); home = g_inside ? block : nullptr; if (home && !held) { spot[0] = home->middle[0]; spot[1] = home->middle[1]; } /* a unit moves five times a second: go after it softly */ const float gx = spot[0] - at[0], gy = spot[1] - at[1], f = held && drawn && gx * gx + gy * gy < 4e8f ? LosPart((past > 100 ? 100 : past) * 0.008f) : 1; at[0] += gx * f; at[1] += gy * f; g_los_at[0] = at[0]; g_los_at[1] = at[1]; } else if (!drawn) return;
    static LARGE_INTEGER every, a, b; if (!every.QuadPart) QueryPerformanceFrequency(&every); QueryPerformanceCounter(&a); const float step = (past > 100 ? 100 : past) * 0.001f; if (!LosLook(g_los, at[0], at[1], drawn ? LosPart(step / (step + 0.045f)) : 1, home)) return; drawn = true;
    show += on ? step * 9 : -step * 9; show = LosPart(show); if (show <= 0) return; static RainPoint point[LOS_POINTS]; static unsigned number[LOS_NUMBERS]; int numbers; const int points = LosBuild(g_los, v, at[0], at[1], show, point, number, numbers); Triangles(to, tool, v.width, v.height, point, points, number, numbers); Measures(to, tool, v, at, held, mouse, !before, show, home ? 1 : block ? 2 : 0);
    QueryPerformanceCounter(&b); static DWORD told; if (now - told > 5000 && ++said <= 60) { told = now; Log("sight: from %d,%d, %d triangles, %d us\r\n", (int)at[0], (int)at[1], numbers / 3, (int)((b.QuadPart - a.QuadPart) * 1000000 / every.QuadPart)); }
}
static void Rain(DWORD to) {
    static RainPoint point[RAIN_SHOWN * 5]; static unsigned number[RAIN_SHOWN * 12]; static DWORD tool; static float share = 1; static int said; static LARGE_INTEGER every;
    RainView v; RECT r; if (!g_seen || !g_window || !GetClientRect(g_window, &r) || r.right < 300 || r.bottom < 200) return;
    if (!View(v)) { if (++said == 1) Log("rain: the camera is not as expected\r\n"); return; } v.width = (float)r.right; v.height = (float)r.bottom;
    if (!(tool = Tool())) return;
    const DWORD now = GetTickCount(), past = now - g_clock; g_clock = now; const int step = *(int*)(*(DWORD*)CLOCK + 0xd0); if (step != g_step) { g_step = step; g_moved = now; }
    if (now - g_moved < 700) g_time += (past > 100 ? 100 : past) * 0.001f; if (g_time > 3000) g_time = 0; // the rain stands still while the game is paused
    const float day = g_hour < 5 || g_hour > 21 ? 0 : g_hour < 7 ? (g_hour - 5) / 2 : g_hour > 19 ? (21 - g_hour) / 2 : 1; const RainSky sky = {g_time, g_rain, {2.0f, 0.9f, 0}, 0.55f + 0.42f * day};
    LARGE_INTEGER a, b; if (!every.QuadPart) QueryPerformanceFrequency(&every); QueryPerformanceCounter(&a); const int n = RainBuild(v, sky, share, point, number); QueryPerformanceCounter(&b); const float ms = (float)(b.QuadPart - a.QuadPart) * 1000 / (float)every.QuadPart;
    if (ms > 2.5f && share > 0.35f) share *= 0.97f; else if (ms < 1.6f && share < 1) share *= 1.005f; if (share > 1) share = 1; // a slow computer gets fewer drops instead of fewer pictures
    Triangles(to, tool, v.width, v.height, point, n * 5, number, n * 12);
    static DWORD last; if (n && now - last > 20000) { last = now; Log("rain: %d drops, %d us, share %d%%, power %d%%, window %d x %d\r\n", n, (int)(ms * 1000), (int)(share * 100), (int)(g_rain * 100), r.right, r.bottom); }
}
}
using namespace weather;
bool RulerKey(const MSG& m) { // R while the tool is shown: the ruler comes or goes. The game does not get this press
    if ((m.message != WM_KEYDOWN && m.message != WM_SYSKEYDOWN) || m.wParam != 'R' || !g_los_held) return false; if (!(m.lParam & 1 << 30)) { g_ruler = !g_ruler; g_inside_new = true; Log("sight: ruler %s\r\n", g_ruler ? "on" : "off"); } return true;
}
void WeatherStep(int now, DWORD dice) { // once per simulation step, five times a second; dice: made of the places of all units
    if (!g_on || !g_live) return;
    LampStep(); LosStep(); if (g_from < 0 || now < g_from) { g_from = now; g_cloud = g_cloud_to = g_first_cloud; g_rain = g_rain_to = 0; }
    if (g_change && now % 1800 == 0 && now - g_from > 100) { // every six minutes
        dice ^= dice >> 15; dice *= 0x2c1b3c6d; dice ^= dice >> 12; const DWORD d = (dice >> 8) % 100; const bool wet = g_rains && !g_dry && d >= 72; g_cloud_to = d < 42 ? 0 : 1; g_rain_to = wet ? (d >= 90 ? 1 : 0.6f) : 0;
        static int said; if (++said <= 200) Log("weather: step %d, %s next (dice %d)\r\n", now, wet ? "rain" : g_cloud_to > 0 ? "clouds" : "clear sky", d);
    }
    if (!g_rains || g_dry) g_rain_to = 0;
    const float s = 1 / 350.0f; g_cloud = g_cloud < g_cloud_to ? (g_cloud + s > g_cloud_to ? g_cloud_to : g_cloud + s) : (g_cloud - s < g_cloud_to ? g_cloud_to : g_cloud - s); const float goal = g_cloud > 0.7f ? g_rain_to : 0; g_rain = g_rain < goal ? (g_rain + s > goal ? goal : g_rain + s) : (g_rain - s < goal ? goal : g_rain - s);
}
static void Window() { DWORD pid = 0; const HWND front = GetForegroundWindow(); GetWindowThreadProcessId(front, &pid); if (pid == GetCurrentProcessId()) g_window = front; } // for the size of the picture
static volatile DWORD g_overlay_thread; // draws the interface. Only it may take the old sky away, and only when the landscape is drawn by it too: any other one would do so in the middle of a picture
void WeatherDraw() { // before a picture of the battle
    g_fresh = true; WeatherOptions();
    if (!g_on || !g_live || g_from < 0 || !*(DWORD*)CLOCK) return; Window(); const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); if (now == g_last_draw || (g_last_draw >= 0 && now / 5 == g_last_draw / 5)) return; /* once a second is enough: every change makes the game work out its light cube again */ EnterCriticalSection(&g_lock);
    if (g_live) {
        g_last_draw = now; const float gone = (now - g_from) / 5.0f; static int since; static float base; static bool runs; // the switch in the options stops the clock or lets it go on from where it is, so the light never jumps
        if (g_restart || now < since) { g_restart = false; base = g_start; runs = g_cycle; since = g_from; } else if (runs != g_cycle) { runs = g_cycle; base = g_hour; since = now; Log("weather: day and night %s at %d o'clock\r\n", runs ? "go on" : "stand still", (int)g_hour); } g_hour = runs ? Later(base, (now - since) / 5.0f / g_day * WHOLE) : base;
        Look l; const int sky = Now(g_hour, g_cloud, g_rain, l); const float in = Soft(gone / 40); if (in < 1) { Look own = g_map; Mix(l, own, l, in); } // starts with the map's own look
        static int said, was = -1; if ((int)g_hour != was && ++said <= 300) { was = (int)g_hour; Log("weather: %d o'clock, step %d, clouds %d, rain %d\r\n", was, now, (int)(g_cloud * 100), (int)(g_rain * 100)); }
        Ground(true); Write(l); if (in >= 1 || g_shown < 0) { if (in < 1) g_shown = sky; else g_want = sky; }
    }
    LeaveCriticalSection(&g_lock);
}
void WeatherPump() { // while the game reads its keyboard and mouse, between two pictures: its own command that loads a map's look anew runs there too
    if (!g_on || !g_live || g_want < 0 || g_want == g_shown) return; { const DWORD me = GetCurrentThreadId(), ui = g_overlay_thread, land = LandThread(); static int said; if (me != ui || me != land) { if (ui && land && ++said <= 5) Log("weather: the sky stays: drawn by %d and %d, asked by %d\r\n", ui, land, me); return; } } EnterCriticalSection(&g_lock); if (g_live && g_want >= 0) Sky(g_want); LeaveCriticalSection(&g_lock);
}
// Where in a picture? The interface collects its parts in a manager of layers and asks it for a layer for every part. When it has collected nothing yet (number of parts, +0x44, set to 0 for every picture), this is the first
// part of a new picture: what is drawn then lies over the landscape and below everything else. There are several managers; the one with the most parts is the interface of the battle.
static const DWORD LAYER_SLOT = 0x19ea9c4u + 0x28, LAYER_FN = 0x10e2c60u; static struct { DWORD self; int now, last; DWORD seen; } g_layer[8]; static DWORD g_overlay_at; static bool g_overlay_busy;
static bool Ready() { return g_drops && g_live && g_from >= 0 && *(DWORD*)WORLD && *(DWORD*)CLOCK; }
// Parachutes: the simulation writes a line for each jump, the interface draws what is in the air. Nothing goes back.
static ChuteRow g_chute[CHUTES]; static volatile LONG g_chutes; static DWORD g_chute_world;
static void Canopies(DWORD to) {
    const LONG count = g_chutes; if (!count || g_chute_world != *(DWORD*)WORLD) return; const int step = *(int*)(*(DWORD*)CLOCK + 0xd0); static int was, said; static DWORD since; static float each = 200; const DWORD now = GetTickCount();
    if (step != was) { if (step == was + 1 && now - since < 1000) each += ((now - since) - each) * 0.2f; was = step; since = now; } float part = (now - since) / (each < 20 ? 20 : each); if (part > 1) part = 1; // between two steps of the battle; stands still in a pause
    bool any = false; ChuteRow row[CHUTES]; memcpy(row, g_chute, sizeof row); const int rows = count < CHUTES ? count : CHUTES; for (int i = 0; i < rows; ++i) any = any || (step >= row[i].step && step - row[i].step <= CHUTE_FALL + row[i].dive + 8); if (!any) return;
    RECT r; if (!g_window || !GetClientRect(g_window, &r) || r.right < 300 || r.bottom < 200) return; LampView v; v.width = (float)r.right; v.height = (float)r.bottom; float eye[3]; const DWORD tool = Tool(); if (!tool || !Seen(v, eye)) { if (++said <= 3) Log("parachutes: no camera fits\r\n"); return; }
    const float day = g_hour < 5 || g_hour > 21 ? 0 : g_hour < 7 ? (g_hour - 5) / 2 : g_hour > 19 ? (21 - g_hour) / 2 : 1; static RainPoint point[CHUTE_POINTS]; static unsigned number[CHUTE_POINTS * 3]; int numbers; static LARGE_INTEGER every, a, b; if (!every.QuadPart) QueryPerformanceFrequency(&every); QueryPerformanceCounter(&a);
    const int points = ChuteBuild(row, rows, v, step + part - 1, (0.3f + 0.7f * day) * (1 - 0.2f * g_cloud), point, number, numbers); Triangles(to, tool, v.width, v.height, point, points, number, numbers); QueryPerformanceCounter(&b);
    static DWORD told; if (points && now - told > 4000 && ++said <= 40) { told = now; Log("parachutes: %d triangles, %d us\r\n", numbers / 3, (int)((b.QuadPart - a.QuadPart) * 1000000 / every.QuadPart)); }
}
static void Overlay(DWORD to) { g_overlay_busy = true; g_overlay_thread = GetCurrentThreadId(); if (g_lights) Lamps(to); Canopies(to); Sight(to); if (g_rain > 0.02f) Rain(to); SoundDraw(to); g_overlay_busy = false; }
static DWORD __fastcall Layer(DWORD self, void* edx, DWORD to, const float* rect, DWORD flag) {
    if (!g_overlay_busy && Ready() && to) {
        int k = -1, old = 0; for (int i = 0; i < 8; ++i) { if (g_layer[i].self == self) k = i; if (g_layer[i].seen < g_layer[old].seen) old = i; } if (k < 0) { k = old; g_layer[k] = {self, 0, 0, 0}; }
        const DWORD now = GetTickCount(); g_layer[k].seen = now;
        if (!*(DWORD*)(self + 0x44)) {
            g_layer[k].last = g_layer[k].now; g_layer[k].now = 0; bool most = g_layer[k].last > 0; for (int i = 0; i < 8; ++i) if (i != k && g_layer[i].self && now - g_layer[i].seen < 500 && g_layer[i].last > g_layer[k].last) most = false;
            if (most) { g_overlay_at = now; Overlay(to); static int said; static DWORD told; if (now - told > 30000 && ++said <= 20) { told = now; for (auto& l : g_layer) if (l.self && now - l.seen < 500) Log("overlay: layers %08x with %d parts%s\r\n", l.self, l.last, l.self == self ? ", used" : ""); } }
        }
        ++g_layer[k].now;
    }
    return ((DWORD (__fastcall*)(DWORD, void*, DWORD, const float*, DWORD))LAYER_FN)(self, edx, to, rect, flag);
}
void RainDraw(DWORD to) { // the older way, with the name labels: only if the one above does not draw
    if (!Ready() || !to || !g_fresh || GetTickCount() - g_overlay_at < 1000) return; static int said; if (++said == 1) Log("overlay: with the name labels\r\n"); g_fresh = false; Overlay(to);
}
void Chute(const float* from, const float* to, float hx, float hy, int what, int dive) { // simulation thread
    if (g_chute_world != *(DWORD*)WORLD) { g_chutes = 0; g_chute_world = *(DWORD*)WORLD; } const LONG n = g_chutes; ChuteRow& c = g_chute[n % CHUTES]; c.step = 0x7fffffff; memcpy(c.from, from, 12); memcpy(c.to, to, 12); c.hx = hx; c.hy = hy; c.big = (unsigned char)what; c.dive = dive; c.seed = (unsigned char)(n * 7 + 3); MemoryBarrier(); c.step = *(int*)(*(DWORD*)CLOCK + 0xd0); InterlockedIncrement(&g_chutes);
}
DWORD FindObject(const char* path) { return Find(path); }
// The two switches in the game's own options menu, "Rain" and "Day and night". The mod's NDF data holds the menu entries and their values ($/GameOptionsInterface/WeatherRain and
// WeatherCycle, 0 or 1). The game would keep them only in the player's profile, which must stay readable without the mod, so they are kept in wgrd_data\\options.txt.
// Called with every picture of the main menu and of a battle, looks four times a second. Without the entries weather.txt decides alone.
// The keys of the mod's tools stand the same way in the game's list of keys. While the player has not chosen one himself, a tool takes the first key of its own that the game does not use.
static const int OWN_KEYS[KEYS][3] = {{VK_TAB, VK_OEM_3, VK_OEM_5}, {VK_MENU, 0, 0}, {VK_CAPITAL, 0, 0}, {0, 0, 0}}; static int g_key[KEYS] = {-1, VK_MENU, VK_CAPITAL, 0}; static int g_wish[KEYS]; // 0: not chosen
int KeyOf(int tool) { const int k = g_key[tool]; return k > 0 && k < 256 ? k : tool == KEY_NEXT && k == -1 ? VK_TAB : 0; }
static void PotatoLook();
void WeatherOptions() {
    static const char* const NAME[2 + KEYS] = {"$/GameOptionsInterface/WeatherRain", "$/GameOptionsInterface/WeatherCycle", "$/GameOptionsInterface/KeyNext", "$/GameOptionsInterface/KeySight", "$/GameOptionsInterface/KeyCareful", "$/GameOptionsInterface/KeyPace"}; static const char* const WORD_[2 + KEYS] = {"rain", "daynight", "keynext", "keysight", "keycareful", "keypace"};
    static DWORD last, seen[2 + KEYS]; static bool read; int have[2 + KEYS] = {g_rains, g_cycle, g_key[0], g_key[1], g_key[2], g_key[3]};
    if (!g_on || GetTickCount() - last < 250) return; last = GetTickCount(); PotatoLook(); if (g_day < 60) return; bool changed = false;
    if (!read) { read = true; static char text[512]; char *at = text, *w[2]; int v; if (ReadData(L"wgrd_data\\options.txt", text, sizeof text)) while (NextLine(at, w, 2) == 2) if (Number(w[1], v)) { if (!strcmp(w[0], "sightinside")) g_inside = v != 0; if (!strcmp(w[0], "sightruler")) g_ruler = v != 0; for (int i = 0; i < 2 + KEYS; ++i) if (!strcmp(w[0], WORD_[i])) { if (i < 2) have[i] = v != 0; else if (v > 0 && v < 256) g_wish[i - 2] = v; } } }
    for (int i = 0; i < 2 + KEYS; ++i) {
        const DWORD o = Find(NAME[i]); DWORD vt = 0; const bool there = o && Rd(o, &vt, 4) && vt == 0x193f2e4u; if (!there) seen[i] = 0; const int t = i - 2;
        if (t >= 0) { // a key
            if (there && seen[i] == o) { const int v = *(int*)(o + 0xc); if (v != have[i]) { g_wish[t] = v > 0 ? v : 0; have[i] = v; changed = true; Log("options: %s now %d\r\n", NAME[i], v); } }
            { int k = g_wish[t] && !KeyTaken(g_wish[t]) ? g_wish[t] : -1; if (k < 0) for (int f : OWN_KEYS[t]) if (k < 0 && f && !KeyTaken(f)) { k = f; for (int o_ = 0; o_ < KEYS; ++o_) if (o_ != t && have[2 + o_] == f) k = -1; } if (k != have[i]) Log("options: %s takes key %d\r\n", NAME[i], k); have[i] = k; }
            if (there) { seen[i] = o; *(int*)(o + 0xc) = have[i]; } continue;
        }
        if (!there) continue; int& v = *(int*)(o + 0xc); if (seen[i] != o) { seen[i] = o; v = have[i]; static int said; if (++said <= 6) Log("options: %s found, %d\r\n", NAME[i], v); } else if (v != have[i]) { have[i] = v; changed = true; Log("options: %s now %d\r\n", NAME[i], v); }
    }
    g_rains = have[0] != 0; g_cycle = have[1] != 0; for (int i = 0; i < KEYS; ++i) g_key[i] = have[2 + i];
    if (!changed && !g_inside_new) return; g_inside_new = false; wchar_t p[MAX_PATH]; char b[256]; int c = wsprintfA(b, "sightinside %d\r\nsightruler %d\r\n", (int)g_inside, (int)g_ruler); DWORD n; for (int i = 0; i < 2 + KEYS; ++i) if (i < 2 || g_wish[i - 2]) c += wsprintfA(b + c, "%s %d\r\n", WORD_[i], i < 2 ? have[i] : g_wish[i - 2]);
    if (!Beside(L"wgrd_data\\options.txt", p)) return; const HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return; WriteFile(f, b, c, &n, nullptr); CloseHandle(f);
}
int FirePoints() { return g_fire; }
bool LightsOn() { return Lit(); }
// weather.txt:  lod <percent: distance up to which houses and trees have their better models>   day <minutes, 0: the hour stays>   change <1: clouds come and go>   rain <0 or 1>   sky <0 or 1>   lights <1: towns are lit at night>   fire <percent of strength below which vehicles burn, 0: never>   ground <percent>
static bool Picture(const char* word, int v, int least) { // the words of weather.txt that only change the picture; least: smallest "lod"
    if (!strcmp(word, "day")) { g_cycle = v > 0; g_day = 60.0f * (v < 5 ? 5 : v); } else if (!strcmp(word, "change")) g_change = v != 0; else if (!strcmp(word, "rain")) g_rains = v != 0; else if (!strcmp(word, "sky")) g_sky = v != 0; else if (!strcmp(word, "lights")) g_lights = v != 0;
    else if (!strcmp(word, "ground")) g_ground = v < 5 ? 5 : v > 100 ? 100 : v; else if (!strcmp(word, "lod")) g_lod = v < least ? least : v > 300 ? 300 : v; else if (!strcmp(word, "fire")) g_fire = v > 90 ? 90 : v; else return false; return true;
}
// Potato mode: as little picture as possible, for one computer alone. It is on while the graphics preset number 9 is chosen (the mod puts it into the game's own list of presets), or while there is a file
// potato.txt with the same words as weather.txt ("lod" down to 1). Nothing but the picture changes, so players with and without it can play together, and it is not part of the multiplayer code.
struct PictureSet { bool change, sky, lights; int fire, ground, lod; }; static PictureSet g_set[2]; static bool g_potato_file; static const int POTATO = 9;
static PictureSet Taken() { return {g_change, g_sky, g_lights, g_fire, g_ground, g_lod}; }
static void Potato(bool on) {
    if (on == g_dry) return; g_dry = on; const PictureSet& p = g_set[on]; g_change = p.change; g_sky = p.sky; g_lights = p.lights; g_fire = p.fire; g_ground = p.ground; g_lod = p.lod; Scenery(false); // the distances of the scenery are set anew
    static int said; if (++said <= 20) Log("potato: %s, ground %d, lod %d\r\n", on ? "on" : "off", g_ground, g_lod);
}
static void PotatoStart() { // after weather.txt
    const PictureSet own = Taken(); g_change = g_sky = g_lights = false; g_fire = 0; g_ground = 5; g_lod = 1; const bool rains = g_rains, cycle = g_cycle; const float day = g_day;
    static char text[1024]; g_potato_file = ReadData(L"wgrd_data\\potato.txt", text, sizeof text) != 0; char *at = text, *w[2]; int n, v;
    if (g_potato_file) while ((n = NextLine(at, w, 2)) >= 0) if (n != 2 || !Number(w[1], v) || v < 0 || !Picture(w[0], v, 1)) Log("potato: line not understood\r\n");
    g_set[1] = Taken(); g_set[0] = own; g_rains = rains; g_cycle = cycle; g_day = day; g_dry = true; Potato(false); Potato(g_potato_file);
}
static void PotatoLook() { const DWORD o = Find("$/GraphicOption/GraphicPreset/Value"); DWORD vt = 0; Potato(g_potato_file || (o && Rd(o, &vt, 4) && vt == 0x193f2e4u && *(int*)(o + 0xc) == POTATO)); }
bool WeatherStart() {
    static char text[2048]; if (!ReadData(L"wgrd_data\\weather.txt", text, sizeof text)) { g_fire = 0; Log("weather: no data file\r\n"); return false; }
    char *at = text, *w[2]; int n, v; while ((n = NextLine(at, w, 2)) >= 0) {
        if (n != 2 || !Number(w[1], v) || v < 0) { Log("weather: bad data line\r\n"); g_fire = 0; return false; }
        if (!strcmp(w[0], "missile")) MissileFuel(v < 1000 ? 1000 : v > 90000 ? 90000 : v); else if (!Picture(w[0], v, 100)) { Log("weather: unknown word %s\r\n", w[0]); g_fire = 0; return false; }
    }
    PotatoStart(); InitializeCriticalSection(&g_lock); Watched(&g_lock, "weather"); DWORD a = 0; if (!Rd(GONE_SLOT, &a, 4) || a != GONE_FN) { Log("weather off: unexpected game version\r\n"); return false; }
    g_on = Swap(APPLY_SLOT, APPLY_FN, (void*)&Apply, "weather") && Swap(GONE_SLOT, GONE_FN, (void*)&Gone, "weather, end of a map"); if (g_on) g_drops = Swap(CAMERA_VT + 48, CAMERA_FN[0], (void*)&Camera<0>, "rain") && Swap(CAMERA_VT + 52, CAMERA_FN[1], (void*)&Camera<1>, "rain, camera"); if (g_drops) Swap(LAYER_SLOT, LAYER_FN, (void*)&Layer, "rain and lights in every picture"); return g_on;
}
void SightGone(float x, float y, float half, bool wall) { weather::Gone_(x, y, half, wall); }

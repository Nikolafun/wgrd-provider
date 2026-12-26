#include "common.h"
#include "rain.h"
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
static Look P[LOOKS], g_map; static bool g_ready, g_on, g_live, g_sky = true, g_change = true, g_rains = true, g_cycle = true; static float g_day = 2400; static int g_fire = 35;
static DWORD g_apply, g_light, g_color[2], g_mesh; static float g_hour, g_cloud, g_rain, g_cloud_to, g_rain_to, g_first_cloud; static int g_from = -1, g_shown = -1, g_last_draw = -1; static CRITICAL_SECTION g_lock;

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
static void Ground(bool on) {
    if (!g_mid) { const DWORD o = Find(GROUND); float v = 0; if (!o || *(DWORD*)o != 0x193f1ccu || (v = *(float*)(o + 0xc)) < 20000 || v > 1e6f) return; g_mid = o; g_mid_was = v; Log("ground: detail up to %d\r\n", (int)v); }
    const float want = g_mid_was * (on ? g_ground / 100.0f : 1); if (*(float*)(g_mid + 0xc) != want) *(float*)(g_mid + 0xc) = want;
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
static int g_want = -1; static float g_start, g_push; static bool g_fast; static bool g_key[4];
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
        g_apply = self; g_light = light; g_color[0] = near_; g_color[1] = far_ && *(DWORD*)far_ == 0x19d7900u ? far_ : 0; g_mesh = *(DWORD*)(self + 0x34); g_live = true; g_from = -1; g_shown = -1; g_want = -1; g_last_draw = -1;
        g_start = strstr(name, "unset") ? 18.6f : strstr(name, "night") ? 21.6f : strstr(name, "orning") ? 7.0f : 11.0f; g_first_cloud = strstr(name, "loud") ? 1.0f : 0.0f; g_hour = g_start; g_push = 0; g_fast = false;
        static int said; if (++said <= 40) Log("weather: map light %s, starts at %d o'clock\r\n", strrchr(name, '/') ? strrchr(name, '/') + 1 : name, (int)g_start);
    }
    LeaveCriticalSection(&g_lock);
}
typedef DWORD (__fastcall *GoneFn)(DWORD self, void*, DWORD flags);
static DWORD __fastcall Gone(DWORD self, void* edx, DWORD flags) { EnterCriticalSection(&g_lock); if (self == g_apply) { g_live = false; g_apply = 0; Ground(false); } LeaveCriticalSection(&g_lock); return ((GoneFn)GONE_FN)(self, edx, flags); }

// The rain. The drops are worked out in rain.h and drawn with the game's own tool for soft rectangles, before everything else of the battle's interface: so they
// lie over the landscape and below the buttons. The camera hands out its matrix whenever it has changed.
static const DWORD CAMERA_VT = 0x195a6f0u, CAMERA_FN[2] = {0x5a3d50u, 0x5a3d00u}; static float g_view[16], g_time; static bool g_seen, g_fresh, g_drops; static DWORD g_clock, g_moved; static int g_step = -1; static HWND g_window;
template <int N> static void __fastcall Camera(DWORD self, void* edx) { ((void (__fastcall*)(DWORD, void*))CAMERA_FN[N])(self, edx); memcpy(g_view, (void*)(self + 0x10), 64); g_seen = true; }
static float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static bool View(RainView& v) { // rows of the matrix from the world to the window: right, up, depth, distance. The distance row must have the length one
    float m[4][3]; for (int turned = 0; turned < 2; ++turned) {
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 3; ++c) m[r][c] = turned ? g_view[c * 4 + r] : g_view[r * 4 + c];
        const float n = Dot(m[3], m[3]), a = Dot(m[0], m[0]), b = Dot(m[1], m[1]), x = Dot(m[0], m[3]), y = Dot(m[1], m[3]);
        if (n > 0.98f && n < 1.02f && a > 0.05f && a < 400 && b > 0.05f && b < 400 && x * x < 0.0025f * a && y * y < 0.0025f * b) { memcpy(v.right, m[0], 12); memcpy(v.up, m[1], 12); memcpy(v.ahead, m[3], 12); return true; }
    }
    return false;
}
static void Rain(DWORD to) {
    static RainPoint point[RAIN_SHOWN * 5]; static unsigned number[RAIN_SHOWN * 12]; static DWORD tool; static float share = 1; static int said; static LARGE_INTEGER every;
    RainView v; RECT r; if (!g_seen || !g_window || !GetClientRect(g_window, &r) || r.right < 300 || r.bottom < 200) return;
    if (!View(v)) { if (++said == 1) Log("rain: the camera is not as expected\r\n"); return; } v.width = (float)r.right; v.height = (float)r.bottom;
    if (!tool) { tool = Find("$/UserInterface/UIUniformAntiAliasedDrawer"); if (!tool || *(DWORD*)tool != 0x19eae7cu) { tool = 0; if (++said == 1) Log("rain: no drawing tool\r\n"); return; } }
    const DWORD now = GetTickCount(), past = now - g_clock; g_clock = now; const int step = *(int*)(*(DWORD*)CLOCK + 0xd0); if (step != g_step) { g_step = step; g_moved = now; }
    if (now - g_moved < 700) g_time += (past > 100 ? 100 : past) * 0.001f; if (g_time > 3000) g_time = 0; // the rain stands still while the game is paused
    const float day = g_hour < 5 || g_hour > 21 ? 0 : g_hour < 7 ? (g_hour - 5) / 2 : g_hour > 19 ? (21 - g_hour) / 2 : 1; const RainSky sky = {g_time, g_rain, {2.0f, 0.9f, 0}, 0.55f + 0.42f * day};
    LARGE_INTEGER a, b; if (!every.QuadPart) QueryPerformanceFrequency(&every); QueryPerformanceCounter(&a); const int n = RainBuild(v, sky, share, point, number); QueryPerformanceCounter(&b); const float ms = (float)(b.QuadPart - a.QuadPart) * 1000 / (float)every.QuadPart;
    if (ms > 2.5f && share > 0.35f) share *= 0.97f; else if (ms < 1.6f && share < 1) share *= 1.005f; if (share > 1) share = 1; // a slow computer gets fewer drops instead of fewer pictures
    if (n) { // as the tool itself does it (10df630): a layer below all that follows, the bag of triangles for this layer, room in it
        const DWORD stack = *(DWORD*)(to + 0x40); const float all[4] = {0, 0, v.width, v.height}; const DWORD layer = ((DWORD (__fastcall*)(DWORD, void*, DWORD, const float*, int))*(DWORD*)(*(DWORD*)stack + 0x28))(stack, nullptr, to, all, 1);
        const DWORD bags = ((DWORD (__fastcall*)(DWORD))0x10e2f90u)(stack), bag = *(DWORD*)((DWORD (__fastcall*)(DWORD, void*, DWORD, DWORD, int))0x10e3370u)(bags, nullptr, *(DWORD*)0x200e2a0u, *(DWORD*)(tool + 0xc), 4); if (!bag) return;
        struct { RainPoint* point; void* number; DWORD small_, base, id; } room = {}; ((void (__fastcall*)(DWORD, void*, void*, int, int, int, DWORD))**(DWORD**)bag)(bag, nullptr, &room, n * 5, n * 12, 2, layer); if (!room.point || !room.number) return;
        memcpy(room.point, point, n * 5 * sizeof(RainPoint)); if (room.small_) for (int i = 0; i < n * 12; ++i) ((WORD*)room.number)[i] = (WORD)(room.base + number[i]); else for (int i = 0; i < n * 12; ++i) ((DWORD*)room.number)[i] = room.base + number[i];
    }
    static DWORD last; if (n && now - last > 20000) { last = now; Log("rain: %d drops, %d us, share %d%%, power %d%%, window %d x %d\r\n", n, (int)(ms * 1000), (int)(share * 100), (int)(g_rain * 100), r.right, r.bottom); }
}
}
using namespace weather;
void WeatherStep(int now, DWORD dice) { // once per simulation step, five times a second; dice: made of the places of all units
    if (!g_on || !g_live) return;
    if (g_from < 0 || now < g_from) { g_from = now; g_cloud = g_cloud_to = g_first_cloud; g_rain = g_rain_to = 0; }
    if (g_change && now % 900 == 0 && now - g_from > 100) { // every three minutes
        dice ^= dice >> 15; dice *= 0x2c1b3c6d; dice ^= dice >> 12; const DWORD d = (dice >> 8) % 100; const bool wet = g_rains && d >= 72; g_fast = false; g_cloud_to = d < 42 ? 0 : 1; g_rain_to = wet ? (d >= 90 ? 1 : 0.6f) : 0;
        static int said; if (++said <= 200) Log("weather: step %d, %s next (dice %d)\r\n", now, wet ? "rain" : g_cloud_to > 0 ? "clouds" : "clear sky", d);
    }
    const float s = g_fast ? 1 / 15.0f : 1 / 175.0f; g_cloud = g_cloud < g_cloud_to ? (g_cloud + s > g_cloud_to ? g_cloud_to : g_cloud + s) : (g_cloud - s < g_cloud_to ? g_cloud_to : g_cloud - s); const float goal = g_cloud > 0.7f ? g_rain_to : 0; g_rain = g_rain < goal ? (g_rain + s > goal ? goal : g_rain + s) : (g_rain - s < goal ? goal : g_rain - s);
}
// Keys to try things out: Ctrl + Alt + W: clear sky, clouds, rain, and so on. Ctrl + Alt + H: two hours later. Ctrl + Alt + F: burning units on or off. Ctrl + Alt + G: how far the ground is drawn in detail (45, 15, 100 percent). They change only this player's picture.
static bool Down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }
static void Keys() {
    DWORD pid = 0; const HWND front = GetForegroundWindow(); GetWindowThreadProcessId(front, &pid); if (pid == GetCurrentProcessId()) g_window = front; const bool both = pid == GetCurrentProcessId() && Down(VK_CONTROL) && Down(VK_MENU), now[4] = {both && Down('W'), both && Down('H'), both && Down('F'), both && Down('G')};
    if (now[0] && !g_key[0]) { g_fast = true; if (g_cloud_to < 0.5f) { g_cloud_to = 1; g_rain_to = 0; } else if (g_rain_to < 0.5f && g_rains) g_rain_to = 1; else g_cloud_to = g_rain_to = 0; Log("weather: key, %s\r\n", g_rain_to > 0 ? "rain" : g_cloud_to > 0 ? "clouds" : "clear sky"); }
    if (now[1] && !g_key[1]) { g_push += g_hour >= RISE && g_hour < SET ? 2 : 1; if (g_push > WHOLE) g_push -= WHOLE; g_last_draw = -1; Log("weather: key, two hours later\r\n"); }
    if (now[2] && !g_key[2]) { g_fire = g_fire ? 0 : 35; Log("weather: key, burning units %s\r\n", g_fire ? "on" : "off"); }
    if (now[3] && !g_key[3]) { g_ground = g_ground == 100 ? 45 : g_ground > 20 ? 15 : 100; g_last_draw = -1; Log("ground: key, detail %d%%\r\n", g_ground); }
    for (int i = 0; i < 4; ++i) g_key[i] = now[i];
}
static DWORD g_painter; // the thread that draws. Only it may take the old sky away: any other one would do so in the middle of a picture
void WeatherDraw() { // before a picture of the battle
    g_painter = GetCurrentThreadId(); g_fresh = true;
    if (!g_on || !g_live || g_from < 0 || !*(DWORD*)CLOCK) return; Keys(); const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); if (now == g_last_draw || (!g_fast && g_last_draw >= 0 && now / 5 == g_last_draw / 5)) return; /* once a second is enough: every change makes the game work out its light cube again */ EnterCriticalSection(&g_lock);
    if (g_live) {
        g_last_draw = now; const float gone = (now - g_from) / 5.0f; g_hour = Later(g_start, (g_cycle ? gone / g_day * WHOLE : 0) + g_push);
        Look l; const int sky = Now(g_hour, g_cloud, g_rain, l); const float in = g_push > 0 || g_fast ? 1 : Soft(gone / 40); if (in < 1) { Look own = g_map; Mix(l, own, l, in); } // starts with the map's own look
        static int said, was = -1; if ((int)g_hour != was && ++said <= 300) { was = (int)g_hour; Log("weather: %d o'clock, step %d, clouds %d, rain %d\r\n", was, now, (int)(g_cloud * 100), (int)(g_rain * 100)); }
        Ground(true); Write(l); if (in >= 1 || g_shown < 0) { if (in < 1) g_shown = sky; else g_want = sky; }
    }
    LeaveCriticalSection(&g_lock);
}
void WeatherPump() { // while the game reads its keyboard and mouse, between two pictures: its own command that loads a map's look anew runs there too
    if (!g_on || !g_live || g_want < 0 || g_want == g_shown || GetCurrentThreadId() != g_painter) return; EnterCriticalSection(&g_lock); if (g_live && g_want >= 0) Sky(g_want); LeaveCriticalSection(&g_lock);
}
void RainDraw(DWORD to) { // for every part of the interface that is drawn; the first one of a picture draws the rain
    if (!g_fresh || !g_drops || !g_live || g_from < 0 || !*(DWORD*)WORLD || !*(DWORD*)CLOCK || GetCurrentThreadId() != g_painter || !to || *(DWORD*)(to + 0x30)) return; g_fresh = false; if (g_rain > 0.02f) Rain(to);
}
DWORD FindObject(const char* path) { return Find(path); }
int FirePercent() { return g_fire; }
// weather.txt:  day <minutes, 0: the hour stays>   change <1: clouds come and go>   rain <0 or 1>   sky <0 or 1>   fire <percent of strength below which vehicles burn, 0: never>   ground <percent>
bool WeatherStart() {
    static char text[2048]; if (!ReadData(L"wgrd_data\\weather.txt", text, sizeof text)) { g_fire = 0; Log("weather: no data file\r\n"); return false; }
    char *at = text, *w[2]; int n, v; while ((n = NextLine(at, w, 2)) >= 0) {
        if (n != 2 || !Number(w[1], v) || v < 0) { Log("weather: bad data line\r\n"); g_fire = 0; return false; }
        if (!strcmp(w[0], "day")) { g_cycle = v > 0; g_day = 60.0f * (v < 5 ? 5 : v); } else if (!strcmp(w[0], "change")) g_change = v != 0; else if (!strcmp(w[0], "rain")) g_rains = v != 0; else if (!strcmp(w[0], "sky")) g_sky = v != 0; else if (!strcmp(w[0], "ground")) g_ground = v < 5 ? 5 : v > 100 ? 100 : v; else if (!strcmp(w[0], "fire")) g_fire = v > 90 ? 90 : v; else { Log("weather: unknown word %s\r\n", w[0]); g_fire = 0; return false; }
    }
    InitializeCriticalSection(&g_lock); DWORD a = 0; if (!Rd(GONE_SLOT, &a, 4) || a != GONE_FN) { Log("weather off: unexpected game version\r\n"); return false; }
    g_on = Swap(APPLY_SLOT, APPLY_FN, (void*)&Apply, "weather") && Swap(GONE_SLOT, GONE_FN, (void*)&Gone, "weather, end of a map"); if (g_on) g_drops = Swap(CAMERA_VT + 48, CAMERA_FN[0], (void*)&Camera<0>, "rain") && Swap(CAMERA_VT + 52, CAMERA_FN[1], (void*)&Camera<1>, "rain, camera"); return g_on;
}
